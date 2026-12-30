/*
  HamDsp.h - fixed-point biquad engine + filter designer for the
  Audio Hacker ham-radio receive-audio filter.

  This file is plain C/C++ with no Arduino dependencies so the exact same
  DSP code can be unit-tested on a PC (see ../test/test_dsp.c).

  Number formats
  --------------
  * Samples inside the filter chain are int16_t. The 12-bit ADC value
    (-2048..2047 after removing the mid-scale offset) is shifted left by
    DSP_INPUT_SHIFT (2) so full-scale input is +/-8192. Each stage saturates
    at +/-DSP_SAT (16383), giving 6 dB of headroom above ADC full scale for
    resonance peaks and filter overshoot.
  * Coefficients are Q2.14 (int16_t, range -2.0 .. +1.99994). The feedback
    coefficients are stored NEGATED (na1 = -a1, na2 = -a2) so the inner loop
    is a pure multiply-accumulate.
  * Accumulation is 32-bit. The fractional bits discarded when shifting the
    accumulator back down are fed into the next sample ("error feedback" /
    first-order noise shaping). This is cheap and removes most of the
    low-frequency noise and limit-cycle problems that plain truncation causes
    in narrow, low-frequency filters such as the CW band-pass.

  Part of HamFilter, a modified version of the nootropic design Audio Hacker
  "Filter" example (see HamFilter.ino for full credits). This file is new
  code. Filter formulas: R. Bristow-Johnson, "Audio EQ Cookbook"; multiply
  routine after Atmel application note AVR201.

  Copyright (C) 2026 Tristan Clark

  This program is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program (LICENSE file).  If not, see <https://www.gnu.org/licenses/>.
*/
#ifndef HAM_DSP_H
#define HAM_DSP_H

#include <stdint.h>
#include <math.h>

#define DSP_MAX_SECTIONS 4      // max cascaded biquads (CPU budget, see README)
#define DSP_COEF_SHIFT   14     // Q2.14 coefficients
#define DSP_INPUT_SHIFT  2      // 12-bit ADC -> +/-8192 internal scale
#define DSP_SAT          16383  // per-stage saturation (2x ADC full scale)

#ifndef DSP_PI
#define DSP_PI 3.14159265358979f
#endif

/* ---------------------------------------------------------------------- */
/*  Data types                                                            */
/* ---------------------------------------------------------------------- */

/* Section shapes. Exploiting coefficient symmetry saves 1-2 of the 5
   multiplies per section, which matters a lot on an 8-bit CPU:
     BQ_SHAPE_SYM  : b2 == b0          (low-pass, high-pass, notch) - 4 MACs
     BQ_SHAPE_ANTI : b1 == 0, b2 == -b0 (band-pass)                  - 3 MACs
     BQ_SHAPE_GEN  : anything else                                   - 5 MACs */
enum { BQ_SHAPE_GEN = 0, BQ_SHAPE_SYM, BQ_SHAPE_ANTI };

typedef struct {
  int16_t b0, b1, b2;   // feed-forward, Q2.14
  int16_t na1, na2;     // NEGATED feedback (-a1, -a2), Q2.14
  uint8_t shape;        // BQ_SHAPE_*
} BiquadQ14;

typedef struct {
  int16_t x1, x2;       // previous inputs
  int16_t y1, y2;       // previous outputs
  int16_t err;          // fractional remainder (error feedback)
} BiquadState;

typedef struct {
  uint8_t   n;                           // number of active sections (0..4)
  BiquadQ14 s[DSP_MAX_SECTIONS];
} FilterBank;

/* Mode list. Order = order of the "next mode" button. */
enum {
  MODE_SSB = 0,   // ham: SSB voice band-pass (4th-order HP + 4th-order LP)
  MODE_CW,        // ham: narrow CW band-pass (4 cascaded band-pass stages)
  MODE_AM,        // ham: wide AM / broadcast band-pass
  MODE_NOTCH,     // ham: voice band-pass + tunable notch for heterodynes
  MODE_LPF,       // classic resonant low-pass  (hiss cut)
  MODE_HPF,       // classic resonant high-pass (rumble / hum cut)
  MODE_BPF,       // classic resonant band-pass (peaking)
  MODE_COUNT
};

/* Human-readable result of a design, for the serial monitor / tests. */
typedef struct {
  float f1;   // SSB/AM/NOTCH: low edge;  CW/BPF: centre;  LPF/HPF: cutoff
  float f2;   // SSB/AM/NOTCH: high edge; CW/BPF/NOTCH-width: bandwidth
  float f3;   // NOTCH: notch frequency; LPF/HPF/BPF: Q
  float f4;   // NOTCH: notch width (Hz)
} DesignInfo;

/* Tunable ranges for each mode (pot fully CCW .. fully CW). */
typedef struct {
  float sampleRate;
  // SSB: passband centre / width
  float ssbCenterMin, ssbCenterMax, ssbWidthMin, ssbWidthMax;
  // AM
  float amCenterMin, amCenterMax, amWidthMin, amWidthMax;
  // CW
  float cwCenterMin, cwCenterMax;
  // NOTCH mode: fixed voice passband + tunable notch
  float notchBandLo, notchBandHi;
  float notchFreqMin, notchFreqMax, notchWidthMin, notchWidthMax;
  // Classic resonant modes
  float resFreqMin, resFreqMax, resQMin, resQMax;
  float lowestEdge;       // never put an edge below this (Hz)
  float highestEdgeFrac;  // never put an edge above this fraction of fs
} DesignLimits;

/* CW bandwidth steps selected by the bandwidth pot (Hz). */
static const float CW_BANDWIDTHS[] = { 100.0f, 150.0f, 200.0f, 250.0f, 300.0f, 400.0f, 500.0f };
#define CW_BW_STEPS ((int)(sizeof(CW_BANDWIDTHS) / sizeof(CW_BANDWIDTHS[0])))

static const char * const MODE_NAMES[MODE_COUNT] = {
  "SSB", "CW", "AM", "NOTCH", "LPF", "HPF", "BPF"
};

/* ---------------------------------------------------------------------- */
/*  Real-time processing (called from the sample ISR - keep it lean)      */
/* ---------------------------------------------------------------------- */

#ifdef DSP_OVERFLOW_CHECK
/* Host-test only: detect 32-bit accumulator overflow with a 64-bit shadow. */
extern long dsp_overflow_count;
#endif

/*
  DSP_MAC(acc, a, b):  acc += (int32_t)a * (int16_t)b
  On AVR this is the signed 16x16->32 multiply-accumulate from Atmel app note
  AVR201 using the hardware MUL/MULS/MULSU instructions (~21 cycles, inline).
  avr-gcc would otherwise call the __mulhisi3 library routine (~35 cycles incl.
  call overhead) - measured to be the single biggest cost in the ISR.
*/
#if defined(__AVR__)
#define DSP_MAC(acc, a, b) do {                                 \
    uint8_t _z;                                                 \
    asm volatile(                                               \
      "clr  %[z]            \n\t"                               \
      "muls %B[x], %B[y]    \n\t"  /* ah*bh (signed)   */        \
      "add  %C[r], r0       \n\t"                               \
      "adc  %D[r], r1       \n\t"                               \
      "mul  %A[x], %A[y]    \n\t"  /* al*bl (unsigned) */        \
      "add  %A[r], r0       \n\t"                               \
      "adc  %B[r], r1       \n\t"                               \
      "adc  %C[r], %[z]     \n\t"                               \
      "adc  %D[r], %[z]     \n\t"                               \
      "mulsu %B[x], %A[y]   \n\t"  /* ah*bl            */        \
      "sbc  %D[r], %[z]     \n\t"  /* sign-extend      */        \
      "add  %B[r], r0       \n\t"                               \
      "adc  %C[r], r1       \n\t"                               \
      "adc  %D[r], %[z]     \n\t"                               \
      "mulsu %B[y], %A[x]   \n\t"  /* bh*al            */        \
      "sbc  %D[r], %[z]     \n\t"                               \
      "add  %B[r], r0       \n\t"                               \
      "adc  %C[r], r1       \n\t"                               \
      "adc  %D[r], %[z]     \n\t"                               \
      "clr  r1              \n\t"  /* restore zero reg */        \
      : [r] "+r" (acc), [z] "=&r" (_z)                          \
      : [x] "a" ((int16_t)(a)), [y] "a" ((int16_t)(b))          \
      : "r0");                                                  \
  } while (0)
#else
#define DSP_MAC(acc, a, b) ((acc) += (int32_t)(int16_t)(a) * (int16_t)(b))
#endif

/* Upper limit of the accumulator that still fits the saturation range. */
#define DSP_ACC_MAX (((int32_t)DSP_SAT << DSP_COEF_SHIFT) | ((1L << DSP_COEF_SHIFT) - 1))
#define DSP_ACC_MIN (-((int32_t)DSP_SAT << DSP_COEF_SHIFT))

static inline int16_t biquad_run(const BiquadQ14 *c, BiquadState *st, int16_t x)
{
  int32_t acc = (int32_t)(uint16_t)st->err;          // 0..16383 remainder
  // |x|, |x2| <= DSP_SAT (16383), so x +/- x2 always fits in int16_t.
  if (c->shape == BQ_SHAPE_SYM) {
    DSP_MAC(acc, c->b0, (int16_t)(x + st->x2));
    DSP_MAC(acc, c->b1, st->x1);
  } else if (c->shape == BQ_SHAPE_ANTI) {
    DSP_MAC(acc, c->b0, (int16_t)(x - st->x2));
  } else {
    DSP_MAC(acc, c->b0, x);
    DSP_MAC(acc, c->b1, st->x1);
    DSP_MAC(acc, c->b2, st->x2);
  }
  DSP_MAC(acc, c->na1, st->y1);
  DSP_MAC(acc, c->na2, st->y2);
#ifdef DSP_OVERFLOW_CHECK
  {
    int64_t a = (int64_t)(uint16_t)st->err + (int64_t)c->b0 * x + (int64_t)c->b1 * st->x1 +
                (int64_t)c->b2 * st->x2 + (int64_t)c->na1 * st->y1 + (int64_t)c->na2 * st->y2;
    if (a != (int64_t)acc) dsp_overflow_count++;
  }
#endif
  int16_t y;
  if (acc > DSP_ACC_MAX)      { y =  DSP_SAT; st->err = 0; }
  else if (acc < DSP_ACC_MIN) { y = -DSP_SAT; st->err = 0; }
  else {
    st->err = (int16_t)((uint16_t)acc & ((1U << DSP_COEF_SHIFT) - 1));
    // acc >> 14 (floor) done as (acc << 2) >> 16: two 32-bit shifts plus a
    // free byte move, instead of a 14-step shift loop. Safe: |acc| < 2^28.
    y = (int16_t)(((uint32_t)acc << 2) >> 16);
  }
  st->x2 = st->x1;  st->x1 = x;
  st->y2 = st->y1;  st->y1 = y;
  return y;
}

/* Run a whole cascade. */
static inline int16_t bank_run(const FilterBank *b, BiquadState *st, int16_t x)
{
  uint8_t n = b->n;
  const BiquadQ14 *c = b->s;
  while (n--) {
    x = biquad_run(c++, st++, x);
  }
  return x;
}

/* ---------------------------------------------------------------------- */
/*  Coefficient design (float; runs in loop(), never in the ISR)          */
/*  Formulas: R. Bristow-Johnson, "Audio EQ Cookbook".                    */
/* ---------------------------------------------------------------------- */

enum { BQ_LPF = 0, BQ_HPF, BQ_BPF, BQ_NOTCH };

static inline int16_t dsp_q14(float v)
{
  float s = v * (float)(1L << DSP_COEF_SHIFT);
  s += (s >= 0.0f) ? 0.5f : -0.5f;
  if (s >  32767.0f) s =  32767.0f;
  if (s < -32768.0f) s = -32768.0f;
  return (int16_t)s;
}

/* Design one biquad. gain scales the numerator (linear). */
static inline void dsp_biquad(BiquadQ14 *out, uint8_t type, float f, float Q,
                              float fs, float gain)
{
  float w  = 2.0f * DSP_PI * f / fs;
  float cw = cos(w);
  float alpha = sin(w) / (2.0f * Q);
  float b0, b1, b2;
  float a0 = 1.0f + alpha, a1 = -2.0f * cw, a2 = 1.0f - alpha;
  switch (type) {
    case BQ_LPF:   b0 = (1.0f - cw) * 0.5f; b1 = 1.0f - cw;     b2 = b0;   break;
    case BQ_HPF:   b0 = (1.0f + cw) * 0.5f; b1 = -(1.0f + cw);  b2 = b0;   break;
    case BQ_BPF:   b0 = alpha;              b1 = 0.0f;          b2 = -alpha; break; // 0 dB peak
    default:       b0 = 1.0f;               b1 = -2.0f * cw;    b2 = 1.0f; break;   // notch
  }
  float k = gain / a0;
  out->b0  = dsp_q14(b0 * k);
  out->b1  = dsp_q14(b1 * k);
  out->b2  = dsp_q14(b2 * k);
  out->na1 = dsp_q14(-a1 / a0);
  out->na2 = dsp_q14(-a2 / a0);
  if (out->b2 == out->b0)                          out->shape = BQ_SHAPE_SYM;
  else if (out->b1 == 0 && out->b2 == -out->b0)    out->shape = BQ_SHAPE_ANTI;
  else                                             out->shape = BQ_SHAPE_GEN;
}

/* Magnitude of the digital RBJ band-pass (0 dB peak) centred at fc with
   quality q, evaluated at frequency f. Used to normalise the CW filter. */
static inline float dsp_bpf_gain(float fc, float q, float f, float fs)
{
  float w0 = 2.0f * DSP_PI * fc / fs, w = 2.0f * DSP_PI * f / fs;
  float alpha = sin(w0) / (2.0f * q);
  float a0 = 1.0f + alpha, a1 = -2.0f * cos(w0), a2 = 1.0f - alpha;
  float num = 2.0f * alpha * fabs(sin(w));                     // |alpha (1 - z^-2)|
  float dr = a0 + a1 * cos(w) + a2 * cos(2.0f * w);
  float di = a1 * sin(w) + a2 * sin(2.0f * w);
  return num / sqrt(dr * dr + di * di);
}

/* Butterworth section Qs: 2nd order = 0.7071; 4th order = 0.5412, 1.3066. */
#define BW2_Q  0.70711f
#define BW4_Q1 0.54120f
#define BW4_Q2 1.30656f

/* Pot (0..1023) -> value helpers. */
static inline float pot_lin(int p, float lo, float hi) { return lo + (hi - lo) * (float)p / 1023.0f; }
static inline float pot_log(int p, float lo, float hi) { return lo * pow(hi / lo, (float)p / 1023.0f); }

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* Clamp a passband to the legal range and keep at least 100 Hz width. */
static inline void dsp_clamp_band(const DesignLimits *L, float *lo, float *hi)
{
  float top = L->highestEdgeFrac * L->sampleRate;
  *lo = clampf(*lo, L->lowestEdge, top - 100.0f);
  *hi = clampf(*hi, *lo + 100.0f, top);
}

/* Build a 4th-order Butterworth HP at lo + 4th-order Butterworth LP at hi. */
static inline void dsp_bandpass4(FilterBank *b, float lo, float hi, float fs)
{
  dsp_biquad(&b->s[0], BQ_HPF, lo, BW4_Q1, fs, 1.0f);
  dsp_biquad(&b->s[1], BQ_HPF, lo, BW4_Q2, fs, 1.0f);
  dsp_biquad(&b->s[2], BQ_LPF, hi, BW4_Q1, fs, 1.0f);
  dsp_biquad(&b->s[3], BQ_LPF, hi, BW4_Q2, fs, 1.0f);
  b->n = 4;
}

/*
  Design the full filter for a mode.
    potF  : frequency pot (0..1023)  - centre / cutoff / notch frequency
    potW  : width pot     (0..1023)  - bandwidth / resonance (Q) / notch width
*/
static inline void dsp_design(FilterBank *b, DesignInfo *info, uint8_t mode,
                              int potF, int potW, const DesignLimits *L)
{
  const float fs = L->sampleRate;
  float lo, hi, c, w, q;
  info->f1 = info->f2 = info->f3 = info->f4 = 0.0f;

  switch (mode) {
    default:
    case MODE_SSB:
    case MODE_AM:
      if (mode == MODE_SSB) {
        c = pot_lin(potF, L->ssbCenterMin, L->ssbCenterMax);
        w = pot_lin(potW, L->ssbWidthMin,  L->ssbWidthMax);
      } else {
        c = pot_lin(potF, L->amCenterMin,  L->amCenterMax);
        w = pot_lin(potW, L->amWidthMin,   L->amWidthMax);
      }
      lo = c - 0.5f * w;
      hi = c + 0.5f * w;
      dsp_clamp_band(L, &lo, &hi);
      dsp_bandpass4(b, lo, hi, fs);
      info->f1 = lo; info->f2 = hi;
      break;

    case MODE_CW: {
      /* 8th-order Butterworth band-pass = 4 stagger-tuned resonators.
         Each pole p of the 4-pole Butterworth low-pass prototype
         (p = -sin(t) + j cos(t), t = 22.5 and 67.5 degrees) is mapped with the
         exact low-pass -> band-pass transform  s^2 - p*BW*s + f0^2 = 0,
         giving two resonators per prototype pole (frequency |s|,
         Q = |s| / (2 |Re s|)). Result: flat top, -3 dB at f0 +/- BW/2 and far
         steeper skirts than 4 identical stages (~ -50 dB vs ~ -27 dB at
         2.5 x BW from centre). The make-up gain that brings f0 back to 0 dB is
         measured on the digital sections and spread evenly over all four. */
      int step = (potW * CW_BW_STEPS) / 1024;
      if (step >= CW_BW_STEPS) step = CW_BW_STEPS - 1;
      float bw = CW_BANDWIDTHS[step];
      c = pot_lin(potF, L->cwCenterMin, L->cwCenterMax);
      float fk[4], qk[4], gTot = 1.0f;
      for (uint8_t k = 0; k < 2; k++) {
        float pr = (k == 0) ? -0.38268f : -0.92388f;      // Re p
        float pi = (k == 0) ?  0.92388f :  0.38268f;      // Im p
        float ar = 0.5f * bw * pr, ai = 0.5f * bw * pi;   // a = p*BW/2
        float zr = ar * ar - ai * ai - c * c, zi = 2.0f * ar * ai;  // a^2 - f0^2
        float r  = sqrt(zr * zr + zi * zi);
        float sr = sqrt(0.5f * (r + zr)), si = sqrt(0.5f * (r - zr));
        if (zi < 0.0f) si = -si;                          // principal sqrt
        float s1r = ar + sr, s1i = ai + si;               // upper root
        float s2r = ar - sr, s2i = -(ai - si);            // conj of lower root
        fk[2 * k]     = sqrt(s1r * s1r + s1i * s1i);
        qk[2 * k]     = fk[2 * k] / (2.0f * fabs(s1r));
        fk[2 * k + 1] = sqrt(s2r * s2r + s2i * s2i);
        qk[2 * k + 1] = fk[2 * k + 1] / (2.0f * fabs(s2r));
      }
      for (uint8_t i = 0; i < 4; i++) gTot *= dsp_bpf_gain(fk[i], qk[i], c, fs);
      float g = 1.0f / sqrt(sqrt(gTot));                  // per-section make-up gain
      for (uint8_t i = 0; i < 4; i++) dsp_biquad(&b->s[i], BQ_BPF, fk[i], qk[i], fs, g);
      b->n = 4;
      info->f1 = c; info->f2 = bw; info->f3 = 0.0f;
      break;
    }

    case MODE_NOTCH: {
      /* Fixed voice passband (2nd-order HP + 4th-order LP) + tunable notch. */
      lo = L->notchBandLo; hi = L->notchBandHi;
      dsp_clamp_band(L, &lo, &hi);
      float nf = pot_log(potF, L->notchFreqMin, L->notchFreqMax);
      float nw = pot_log(potW, L->notchWidthMin, L->notchWidthMax);
      dsp_biquad(&b->s[0], BQ_NOTCH, nf, nf / nw, fs, 1.0f);
      dsp_biquad(&b->s[1], BQ_HPF, lo, BW2_Q,  fs, 1.0f);
      dsp_biquad(&b->s[2], BQ_LPF, hi, BW4_Q1, fs, 1.0f);
      dsp_biquad(&b->s[3], BQ_LPF, hi, BW4_Q2, fs, 1.0f);
      b->n = 4;
      info->f1 = lo; info->f2 = hi; info->f3 = nf; info->f4 = nw;
      break;
    }

    case MODE_LPF:
    case MODE_HPF: {
      /* Resonant section (user Q) + Butterworth section at the same cutoff:
         24 dB/octave with a resonant peak. The resonant stage's gain is scaled
         by 1/sqrt(Q) so high resonance does not overload the output. */
      uint8_t t = (mode == MODE_LPF) ? BQ_LPF : BQ_HPF;
      float f = pot_log(potF, L->resFreqMin, L->resFreqMax);
      f = clampf(f, L->lowestEdge, L->highestEdgeFrac * fs);
      q = pot_log(potW, L->resQMin, L->resQMax);
      float g = (q > 1.0f) ? 1.0f / sqrt(q) : 1.0f;
      dsp_biquad(&b->s[0], t, f, q,     fs, g);
      dsp_biquad(&b->s[1], t, f, BW2_Q, fs, 1.0f);
      b->n = 2;
      info->f1 = f; info->f3 = q;
      break;
    }

    case MODE_BPF: {
      /* Two identical 0-dB-peak band-pass stages ("resonant" peaking BPF). */
      float f = pot_log(potF, L->resFreqMin, L->resFreqMax);
      f = clampf(f, L->lowestEdge, L->highestEdgeFrac * fs);
      q = pot_log(potW, L->resQMin, L->resQMax) * 2.0f;  // a bit sharper range
      dsp_biquad(&b->s[0], BQ_BPF, f, q, fs, 1.0f);
      dsp_biquad(&b->s[1], BQ_BPF, f, q, fs, 1.0f);
      b->n = 2;
      info->f1 = f; info->f2 = f / q * 0.6436f; info->f3 = q; // 2-stage -3 dB BW = sqrt(sqrt2-1)*f/Q
      break;
    }
  }
}

#endif /* HAM_DSP_H */
