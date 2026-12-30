// Part of HamFilter. Copyright (C) 2026 Tristan Clark. GPL v3 or later (see LICENSE).
/*
  Host-side test of HamDsp.h - runs the SAME fixed-point filter code as the
  sketch (portable C path of DSP_MAC) and checks:
    1. frequency response of every mode at key frequencies
    2. no 32-bit accumulator overflow for full-scale input at pot extremes
    3. stability: output decays to (near) zero after the input stops
  Also writes response.csv (for plot_response.py).

  Build/run:  gcc -O2 -DDSP_OVERFLOW_CHECK -o test_dsp test_dsp.c -lm && ./test_dsp
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../HamFilter/HamDsp.h"

long dsp_overflow_count = 0;

#define FS 8000.0f
static const DesignLimits L = {   /* must match HamFilter.ino */
  FS,
  1000.0f, 2000.0f,  1500.0f, 3300.0f,
  1400.0f, 2400.0f,  2800.0f, 4000.0f,
   400.0f, 1000.0f,
   300.0f, 2800.0f,
   200.0f, 3000.0f,    20.0f,  250.0f,
   150.0f, 4000.0f,     0.6f,   12.0f,
    80.0f,
     0.45f
};

static int failures = 0;
static void check(int ok, const char *what, double val) {
  printf("  [%s] %-58s %8.2f\n", ok ? " OK " : "FAIL", what, val);
  if (!ok) failures++;
}

/* Gain (dB) of the fixed-point cascade for a sine at f, amplitude amp (internal units). */
static double gain_db(const FilterBank *b, double f, double amp) {
  BiquadState st[DSP_MAX_SECTIONS]; memset(st, 0, sizeof st);
  int settle = (int)(FS * 0.6), meas = (int)(FS * 0.5);
  double peak = 0;
  for (int n = 0; n < settle + meas; n++) {
    int16_t x = (int16_t)lrint(amp * sin(2 * M_PI * f * n / FS));
    int16_t y = bank_run(b, st, x);
    if (n >= settle && abs(y) > peak) peak = abs(y);
  }
  return 20 * log10((peak + 1e-9) / amp);
}

static void design(FilterBank *b, DesignInfo *i, int mode, int pf, int pw) {
  memset(b, 0, sizeof *b);
  dsp_design(b, i, (uint8_t)mode, pf, pw, &L);
}

int main(void) {
  FilterBank b; DesignInfo info;
  const double A = 4096;   /* -6 dBFS input (full scale = 8192 internal) */

  printf("SSB, pots centred:\n");
  design(&b, &info, MODE_SSB, 512, 512);
  printf("  edges %.0f - %.0f Hz\n", info.f1, info.f2);
  check(fabs(info.f1 - 300) < 15 && fabs(info.f2 - 2700) < 15, "edges ~300 / ~2700 Hz", info.f1);
  check(fabs(gain_db(&b, 1000, A)) < 0.5, "1000 Hz passband ~0 dB", gain_db(&b, 1000, A));
  check(fabs(gain_db(&b, info.f1, A) + 3) < 1.0, "-3 dB at low edge", gain_db(&b, info.f1, A));
  check(fabs(gain_db(&b, info.f2, A) + 3) < 1.0, "-3 dB at high edge", gain_db(&b, info.f2, A));
  check(gain_db(&b, 100, A) < -35, "100 Hz hum region attenuated > 35 dB", gain_db(&b, 100, A));
  check(gain_db(&b, 3800, A) < -18, "3800 Hz attenuated > 18 dB", gain_db(&b, 3800, A));

  printf("CW, centre pot mid (700 Hz), each bandwidth step:\n");
  for (int s = 0; s < CW_BW_STEPS; s++) {
    int pw = s * 1024 / CW_BW_STEPS + 10;
    design(&b, &info, MODE_CW, 512, pw);
    char msg[96];
    double g0 = gain_db(&b, info.f1, A);
    /* band-pass edges are geometrically symmetric: flo*fhi = f0^2, fhi-flo = BW */
    double fhi = info.f2 / 2 + sqrt(info.f1 * info.f1 + info.f2 * info.f2 / 4), flo = fhi - info.f2;
    double ge = gain_db(&b, fhi, A), gl = gain_db(&b, flo, A);
    double gfar = gain_db(&b, info.f1 + 2.5 * info.f2, A);
    snprintf(msg, sizeof msg, "BW %3.0f Hz: centre gain ~0 dB", info.f2);       check(fabs(g0) < 0.7, msg, g0);
    snprintf(msg, sizeof msg, "BW %3.0f Hz: -3 dB (+/-0.5) at upper edge %.0f Hz", info.f2, fhi); check(fabs(ge + 3) < 0.5, msg, ge);
    snprintf(msg, sizeof msg, "BW %3.0f Hz: -3 dB (+/-0.5) at lower edge %.0f Hz", info.f2, flo); check(fabs(gl + 3) < 0.5, msg, gl);
    snprintf(msg, sizeof msg, "BW %3.0f Hz: > 30 dB down at centre+2.5*BW", info.f2); check(gfar < -30, msg, gfar);
  }

  printf("AM, pots centred:\n");
  design(&b, &info, MODE_AM, 512, 512);
  printf("  edges %.0f - %.0f Hz\n", info.f1, info.f2);
  check(fabs(info.f1 - 200) < 15 && fabs(info.f2 - 3600) < 15, "edges ~200 / 3600 Hz (0.45 fs limit)", info.f2);
  check(fabs(gain_db(&b, 1500, A)) < 0.5, "1500 Hz passband ~0 dB", gain_db(&b, 1500, A));

  printf("NOTCH, notch tuned to 1 kHz, narrowest width:\n");
  { int pf = (int)lrint(1023 * log(1000.0 / 200.0) / log(3000.0 / 200.0));
    design(&b, &info, MODE_NOTCH, pf, 0);
    printf("  notch %.1f Hz, width %.1f Hz\n", info.f3, info.f4);
    check(gain_db(&b, info.f3, A) < -30, "depth at notch frequency > 30 dB", gain_db(&b, info.f3, A));
    check(fabs(gain_db(&b, info.f3 * 1.3, A)) < 1.0, "1.3x notch freq ~0 dB (narrow)", gain_db(&b, info.f3 * 1.3, A)); }

  printf("LPF / HPF / BPF classic modes:\n");
  design(&b, &info, MODE_LPF, 512, 0);
  check(fabs(gain_db(&b, info.f1, A) + 6) < 1.5, "LPF Q=0.6 (+Butterworth stage): ~-7.4 dB at cutoff", gain_db(&b, info.f1, A));
  check(gain_db(&b, info.f1 * 3, A) < -30, "LPF: 3x cutoff > 30 dB down", gain_db(&b, info.f1 * 3, A));
  design(&b, &info, MODE_HPF, 300, 1023);
  printf("  HPF cutoff %.0f Hz Q %.1f\n", info.f1, info.f3);
  check(gain_db(&b, info.f1, A) > 3, "HPF Q=12: resonant peak at cutoff", gain_db(&b, info.f1, A));
  design(&b, &info, MODE_BPF, 600, 700);
  check(fabs(gain_db(&b, info.f1, A)) < 0.7, "BPF: 0 dB at centre", gain_db(&b, info.f1, A));

  /* Overflow / stability stress: full-scale noise + sweep at pot extremes. */
  printf("Stress (full-scale noise, pot extremes, all modes):\n");
  {
    const int pots[] = { 0, 300, 512, 800, 1023 };
    long worstResidual = 0, worstDithered = 0;
    srand(1);
    for (int m = 0; m < MODE_COUNT; m++)
      for (int i = 0; i < 5; i++)
        for (int j = 0; j < 5; j++) {
          design(&b, &info, m, pots[i], pots[j]);
          BiquadState st[DSP_MAX_SECTIONS]; memset(st, 0, sizeof st);
          for (int n = 0; n < 8000; n++) {               /* 1 s of loud noise + square wave */
            int16_t x = (int16_t)((rand() % 16383) - 8191);
            if (n & 64) x = (n & 128) ? 16383 : -16383;  /* worst-case steps (2x full scale) */
            bank_run(&b, st, x);
          }
          long resid = 0;
          for (int n = 0; n < 16000; n++) {              /* 2 s silence */
            int16_t y = bank_run(&b, st, 0);
            if (n > 14000 && abs(y) > resid) resid = abs(y);
          }
          if (resid > worstResidual) worstResidual = resid;
          /* Realistic case: the ADC always has ~1 LSB of noise (= +/-4 internal). */
          long dres = 0;
          for (int n = 0; n < 16000; n++) {
            int16_t y = bank_run(&b, st, (int16_t)((rand() % 9) - 4));
            if (n > 14000 && abs(y) > dres) dres = abs(y);
          }
          if (dres > worstDithered) worstDithered = dres;
        }
    check(dsp_overflow_count == 0, "32-bit accumulator overflows", (double)dsp_overflow_count);
    /* Fixed-point limit cycles with digital-zero input. 4 internal LSB = 1 DAC LSB.
       40 internal LSB = 10 DAC LSB = -46 dBFS, only at extreme pot settings. */
    check(worstResidual <= 40, "worst limit cycle, digital-zero input (internal LSBs)", (double)worstResidual);
    check(worstDithered <= 40, "worst output for 1-LSB ADC noise input (internal LSBs)", (double)worstDithered);
  }

  /* Response curves for the README plot. */
  FILE *csv = fopen("response.csv", "w");
  if (csv) {
    FilterBank bs[6]; DesignInfo d;
    design(&bs[0], &d, MODE_SSB, 512, 512);
    design(&bs[1], &d, MODE_CW, 512, 2 * 1024 / CW_BW_STEPS + 10);    /* 200 Hz */
    design(&bs[2], &d, MODE_CW, 512, 0);                              /* 100 Hz */
    design(&bs[3], &d, MODE_AM, 512, 512);
    design(&bs[4], &d, MODE_NOTCH, (int)lrint(1023 * log(5.0) / log(15.0)), 200);
    design(&bs[5], &d, MODE_LPF, 600, 900);
    fprintf(csv, "f,SSB,CW200,CW100,AM,NOTCH,LPF_res\n");
    for (double f = 50; f < 3950; f *= 1.03) {
      fprintf(csv, "%.1f", f);
      for (int k = 0; k < 6; k++) fprintf(csv, ",%.2f", gain_db(&bs[k], f, A));
      fprintf(csv, "\n");
    }
    fclose(csv);
  }

  printf("\n%s (%d failure%s)\n", failures ? "TESTS FAILED" : "ALL TESTS PASSED", failures, failures == 1 ? "" : "s");
  return failures ? 1 : 0;
}
