/*
  HamFilter - amateur-radio receive-audio filter for the
  nootropic design Audio Hacker shield + DJ Shield (Arduino Uno / ATmega328P).

  CREDITS
    Hardware: the Audio Hacker shield and DJ Shield are designed and sold by
    nootropic design, LLC (Michael Krumpus) - https://nootropicdesign.com/
    Software: this sketch is a modified version of the "Filter" example from
    the nootropic design Audio Hacker library, and it uses that library
    (AudioHacker.h) for all ADC, DAC and SRAM access.
      Filter example:  Copyright (C) 2015 nootropic design, LLC
      Audio Hacker library:  Copyright (C) 2013 nootropic design, LLC
      https://github.com/nootropicdesign/audio-hacker
      https://nootropicdesign.com/projectlab/2015/09/22/audio-hacker-filter/
    Kept from the Filter example: the timer-driven audio interrupt with its
    writeDAC-then-readADC sequence, the 22050 Hz raw pass-through rate, the
    LPF/HPF/BPF modes, the FREQ/resonance pots on A0/A1, the D4 (filter
    select) and D5 (on/off) buttons and the LEDs on A4/A5.
    Changed (2026): the musicdsp.org resonant filter was replaced by fixed-point
    biquad filters (HamDsp.h) at 8000 Hz, with SSB/CW/AM/NOTCH ham presets,
    volume pot, extra buttons, overload LED, serial status and test modes.
    This project is not affiliated with or endorsed by nootropic design.

  MODES (cycle with the NEXT / PREV buttons; red LED blinks the mode number)
    1  SSB    voice band-pass, default 300-2700 Hz, 24 dB/oct skirts
              FREQ pot = passband centre (shift), WIDTH pot = passband width
    2  CW     narrow band-pass, 4 cascaded stages (8th order)
              FREQ pot = centre 400-1000 Hz, WIDTH pot = 100/150/200/250/300/400/500 Hz
    3  AM     wide band-pass, default ~200-3600 Hz (upper edge limited by the 8 kHz sample rate)
              FREQ pot = centre, WIDTH pot = width
    4  NOTCH  voice band-pass 300-2800 Hz + tunable notch for heterodynes/whistles
              FREQ pot = notch frequency 200-3000 Hz, WIDTH pot = notch width 20-250 Hz
    5  LPF    resonant low-pass  (hiss cut)   FREQ = cutoff, WIDTH = resonance (Q)
    6  HPF    resonant high-pass (rumble/hum) FREQ = cutoff, WIDTH = resonance (Q)
    7  BPF    resonant band-pass (peaking)    FREQ = centre, WIDTH = resonance (Q)

  CONTROLS (DJ Shield)
    A0 pot   FREQ  - centre / cutoff / notch frequency
    A1 pot   WIDTH - bandwidth / resonance (Q) / notch width
    A2 pot   VOLUME - output gain x0 .. x4 (unity at about 1/4 rotation)
    D4       NEXT mode            (same button as the original example)
    D5       FILTER IN / BYPASS   (same button as the original on/off)
    D3       PREVIOUS mode
    D2       HOME - jump straight to SSB
    D6       SHOW - re-blink the current mode number and print status
    A4 red   mode / status: blinks mode number after a change, then
             solid = filtering, slow blink = bypass
    A5 blue  OVERLOAD: flashes when the input or output clips.
             Reduce the receiver's volume (or the gain pot) until it
             only flickers on the loudest peaks.

  Serial monitor (9600 baud, see SERIAL_BAUD) prints the exact filter edges, the
  measured CPU load of the audio interrupt and the input level.

  DIAGNOSTIC PASS-THROUGH (hold a button during the 1 s LED self-test after
  RESET, or type t / r / f / s / n + Enter in the Serial Monitor):
    hold D5  ->  RAW pass-through at 22050 Hz - same sample rate and ADC/DAC
                 sequence as nootropic design's original "Filter" example.
    hold D6  ->  RAW pass-through at  8000 Hz - same rate as HamFilter, but
                 with no DSP, DC removal, fade or gain at all.
  Red and blue LEDs alternate (22050 Hz: fast, 8000 Hz: slow); the blue LED
  stays lit while the input clips. The serial monitor prints the input level
  once a second. Press RESET to return to normal operation.
    hold D4  ->  TEST TONE: 500 Hz / 1000 Hz beeps generated in software
                 (no input used). Tests the DAC, output stage and cable.
    hold D3  ->  RECORD: raw pass-through at 8000 Hz; press D3 again to record
                 3 s of input into the Audio Hacker SRAM. The recording is
                 printed on the serial monitor as text (copy it for analysis)
                 and then played back in a loop through the output.

  Copyright (C) 2015 nootropic design, LLC (original Filter example)
  Copyright (C) 2026 Tristan Clark (HamFilter modifications)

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

#include <AudioHacker.h>
#include "HamDsp.h"

/* ======================================================================
   USER CONFIGURATION
   ====================================================================== */

// Sample rate. 8 kHz (the classic telephony / comms-DSP rate) gives a 4 kHz
// Nyquist limit - plenty for 2.7 kHz SSB and CW, AM up to ~3.6 kHz - and
// measured (simulator) ISR load is ~65-70 % with 4 biquad stages.
// 10000 also works (AM to 4.5 kHz) but loads the CPU to ~85 %; see README
// "CPU budget". F_CPU / SAMPLE_RATE should be an integer.
#define SAMPLE_RATE      8000UL

#define USE_GAIN_POT     1      // 1 = A2 pot sets output volume, 0 = fixed unity gain
#define SERIAL_STATUS    1      // 1 = print settings / CPU load on the serial monitor
#define SERIAL_BAUD      9600   // must match the Serial Monitor's baud setting
                                // (9600 = Arduino IDE default; mismatch shows ??????)
#define START_MODE       MODE_SSB

// DJ Shield pins
#define BTN_HOME         2
#define BTN_PREV         3
#define BTN_NEXT         4
#define BTN_BYPASS       5
#define BTN_SHOW         6
#define LED_STATUS       A4     // red
#define LED_CLIP         A5     // blue
#define POT_FREQ         A0
#define POT_WIDTH        A1
#define POT_GAIN         A2

// Tuning ranges (Hz) for each mode: { pot fully CCW, pot fully CW }
static const DesignLimits LIMITS = {
  (float)SAMPLE_RATE,
  /* SSB centre, width  */ 1000.0f, 2000.0f,  1500.0f, 3300.0f,   // pots centred = 300-2700 Hz
  /* AM  centre, width  */ 1400.0f, 2400.0f,  2800.0f, 4000.0f,   // pots centred = 200-3600 Hz @ 8 kHz
  /* CW  centre         */  400.0f, 1000.0f,
  /* NOTCH voice band   */  300.0f, 2800.0f,
  /* NOTCH freq, width  */  200.0f, 3000.0f,    20.0f,  250.0f,
  /* LPF/HPF/BPF f, Q   */  150.0f, 4000.0f,     0.6f,   12.0f,
  /* lowest edge        */   80.0f,
  /* highest edge, x fs */    0.45f
};

#define ADC_CLIP_LOW     16     // raw ADC codes treated as input clipping
#define ADC_CLIP_HIGH    4079
#define DC_SHIFT         8      // DC-tracking time constant = 2^8 samples (~5 Hz corner @ 8 kHz)
#define FADE_MAX         128    // fade length in samples (16 ms at 8 kHz) - anti-click
#define UNITY_GAIN       64     // gain is Q2.6: 64 = x1.0, 255 = x4.0
#define POT_UPDATE_MS    20     // how often pots are read
#define POT_HYSTERESIS   3      // pot counts of change needed before a redesign
#define DEBOUNCE_MS      30
#define CLIP_LED_MS      150

/* ======================================================================
   SHARED STATE (ISR <-> loop)
   ====================================================================== */

static FilterBank      banks[2];            // double-buffered coefficients
static volatile uint8_t activeBank = 0;     // bank the ISR uses
static BiquadState     states[DSP_MAX_SECTIONS];

static volatile uint8_t fade = 0;           // 0..FADE_MAX, ramped in the ISR
static volatile uint8_t fadeTarget = 0;
static volatile uint8_t gainQ6 = UNITY_GAIN;
static volatile bool    bypass = false;

#define CLIP_INPUT  0x01
#define CLIP_OUTPUT 0x02
static volatile uint8_t  clipFlags = 0;
static volatile uint16_t isrMaxCycles = 0;
static volatile uint16_t overruns = 0;

static uint16_t dacOut = 2048;              // ISR-only
static int32_t  dcAcc = 0;                  // ISR-only

// Input level meter: min/max raw ADC code since the last report.
static volatile uint16_t adcMin = 4095, adcMax = 0;

// Diagnostic raw pass-through (0 = normal operation).
#define DIAG_RATE_FAST   22050UL            // original Filter example rate
#define DIAG_RATE_SLOW   8000UL
static uint8_t diagMode = 0;                // 0 off, 1 = 22050 Hz, 2 = 8000 Hz, 3 tone, 4 record
#define DIAG_TONE   3
#define DIAG_RECORD 4

// Test tone: 32-entry sine table (+/-1000 DAC counts), 8-bit phase accumulator.
static const int16_t SINE32[32] = {
     0,  195,  383,  556,  707,  831,  924,  981, 1000,  981,  924,  831,  707,  556,  383,  195,
     0, -195, -383, -556, -707, -831, -924, -981,-1000, -981, -924, -831, -707, -556, -383, -195 };
static volatile uint8_t tonePhase = 0, toneStep = 16;   // step 16 = 500 Hz, 32 = 1000 Hz at 8 kHz

// Recorder: 16-bit samples in SRAM chip 0.
#define REC_SAMPLES 24000UL                 // 3 s at 8000 Hz
enum { REC_IDLE, REC_RUN, REC_DONE, REC_PLAY };
static volatile uint8_t  recState = REC_IDLE;
static volatile uint32_t recAddr = 0;
static unsigned long recArmAt = 0;          // millis() at which recording auto-starts (0 = off)

/* ======================================================================
   LOOP-ONLY STATE
   ====================================================================== */

static uint8_t mode = START_MODE;
static DesignInfo info;

// Pending mode / bypass change, applied while the output is faded out.
static bool    changePending = false;
static uint8_t pendingMode = START_MODE;
static bool    pendingBypass = false;

static int  potSmooth[2];                   // 4x oversampled smoothed pot values
static int  potUsed[2] = { -100, -100 };    // values used for the current design
static unsigned long lastPotMs = 0;

static const uint8_t buttonPins[5] = { BTN_HOME, BTN_PREV, BTN_NEXT, BTN_BYPASS, BTN_SHOW };
static uint8_t       buttonStable[5];
static uint8_t       buttonLast[5];
static unsigned long buttonChangeMs[5];

static uint8_t       blinkToggles = 0;      // remaining LED toggles of the mode code
static unsigned long blinkNextMs = 0;
static unsigned long clipLedUntil = 0;

static bool          statusDirty = true;
static unsigned long lastStatusMs = 0;
static unsigned long lastLoadMs = 0;

/* ======================================================================
   BOOT DIAGNOSTICS
   Breadcrumbs kept in .noinit RAM survive a crash / brown-out / RESET (not a
   full power-off), so after an unexpected restart the next boot can report
   how far the previous run got. If audio start-up keeps restarting the board,
   the sketch stops trying and falls back to SAFE MODE (no audio).
   ====================================================================== */

#define BOOT_MAGIC        0xB00Fu
#define STAGE_SETUP       1   // setup() entered
#define STAGE_CONTROLS    2   // serial + DJ Shield check printed
#define STAGE_DESIGN      3   // filter designed
#define STAGE_AH_BEGIN    4   // AudioHacker.begin() returned
#define STAGE_AUDIO_ON    5   // audio interrupt running
#define STAGE_LOOP        6   // loop() running
#define STAGE_STABLE      7   // ran 3 s without restarting
#define MAX_FAILED_BOOTS  3   // consecutive unstable boots before SAFE MODE

// volatile: every breadcrumb store must really happen, in order (an interrupt
// can end the run at any instruction).
static volatile uint16_t bootMagic   __attribute__((section(".noinit")));
static volatile uint16_t bootCount   __attribute__((section(".noinit")));
static volatile uint8_t  bootStage   __attribute__((section(".noinit")));
static volatile uint8_t  failedBoots __attribute__((section(".noinit")));
static volatile uint8_t  softRestart __attribute__((section(".noinit")));
static volatile uint8_t  badIsr      __attribute__((section(".noinit")));   // 0xA5 = caught
static volatile uint8_t  badTimsk[3] __attribute__((section(".noinit")));
static volatile uint8_t  badSpcr     __attribute__((section(".noinit")));
static volatile uint8_t  badUcsr     __attribute__((section(".noinit")));
static bool     safeMode = false;

// Runs before main()/init(). A hardware reset clears every peripheral register,
// but a crash that jumps to address 0 does not - a still-armed interrupt would
// then fire straight away and restart the sketch again and again. Disarm all
// of it here, and remember whether it happened (Timer1 interrupt still armed =
// the previous run was not ended by a real reset).
void earlyInit() __attribute__((naked, used, section(".init3")));
void earlyInit() {
  softRestart = (TIMSK1 != 0);
  MCUSR = 0;
  WDTCSR = _BV(WDCE) | _BV(WDE);   // watchdog off (timed sequence)
  WDTCSR = 0;
  TIMSK0 = 0; TIMSK1 = 0; TIMSK2 = 0;
  TCCR1A = 0; TCCR1B = 0;
  SPCR = 0;
  UCSR0B = 0;
  ADCSRA = 0;
  PCICR = 0; EIMSK = 0;
  TWCR = 0;
}

// AudioHacker.begin() enables the Timer1 OVERFLOW interrupt. HamFilter uses
// compare-match instead, but keep a do-nothing handler so a stray overflow
// can never reach the default "jump to address 0" vector.
EMPTY_INTERRUPT(TIMER1_OVF_vect);

// Any other interrupt without a handler lands here: record which interrupt
// sources were enabled, then restart cleanly. The next boot reports it.
ISR(BADISR_vect) {
  badIsr = 0xA5;
  badTimsk[0] = TIMSK0; badTimsk[1] = TIMSK1; badTimsk[2] = TIMSK2;
  badSpcr = SPCR; badUcsr = UCSR0B;
  asm volatile("jmp 0");
}

static void stage(uint8_t s) { bootStage = s; }

static const char* stageName(uint8_t s) {
  switch (s) {
    case STAGE_SETUP:    return "start of setup";
    case STAGE_CONTROLS: return "DJ Shield check";
    case STAGE_DESIGN:   return "filter design";
    case STAGE_AH_BEGIN: return "Audio Hacker begin";
    case STAGE_AUDIO_ON: return "audio interrupt started";
    case STAGE_LOOP:     return "main loop";
    case STAGE_STABLE:   return "running normally";
    default:             return "unknown";
  }
}

/* ======================================================================
   SETUP
   ====================================================================== */

void setup() {
  // Previous-run breadcrumbs (RAM is random after a full power-off).
  bool havePrev = (bootMagic == BOOT_MAGIC);
  uint8_t prevStage = havePrev ? bootStage : 0;
  if (!havePrev) { bootMagic = BOOT_MAGIC; bootCount = 0; failedBoots = 0; }
  bootCount++;
  // Only a restart during audio start-up (DJ Shield check .. first loop) counts
  // towards SAFE MODE. A restart in the 1 s self-test or in the first seconds of
  // the main loop is far more likely the RESET button / USB / power than a crash.
  if (havePrev && prevStage >= STAGE_CONTROLS && prevStage < STAGE_LOOP) failedBoots++;
  else failedBoots = 0;
  stage(STAGE_SETUP);

  // Power-up self-test: both DJ Shield LEDs on for 1 s. If they do not light,
  // the sketch is not running or the DJ Shield is not seated on the headers.
  pinMode(LED_STATUS, OUTPUT);
  pinMode(LED_CLIP, OUTPUT);
  digitalWrite(LED_STATUS, HIGH);
  digitalWrite(LED_CLIP, HIGH);

  for (uint8_t i = 0; i < 5; i++) {
    pinMode(buttonPins[i], INPUT_PULLUP);
    buttonStable[i] = buttonLast[i] = HIGH;
  }

#if SERIAL_STATUS
  Serial.begin(SERIAL_BAUD);
  Serial.println();
  Serial.println(F("HamFilter for Audio Hacker - amateur radio receive filter"));
  Serial.print(F("Boot #"));
  Serial.print(bootCount);
  if (!havePrev) {
    Serial.println(F(" (power-up)"));
  } else {
    Serial.print(F(" - previous run reached: "));
    Serial.print(stageName(prevStage));
    if (softRestart) Serial.print(F("  <-- SOFTWARE CRASH"));
    else if (prevStage < STAGE_STABLE) Serial.print(F(" (restarted early: RESET button, USB or power)"));
    Serial.println();
  }
  if (havePrev && badIsr == 0xA5) {
    Serial.print(F("  previous run hit an UNHANDLED INTERRUPT - TIMSK0/1/2="));
    for (uint8_t i = 0; i < 3; i++) { Serial.print(F(" 0x")); Serial.print(badTimsk[i], HEX); }
    Serial.print(F(" SPCR=0x")); Serial.print(badSpcr, HEX);
    Serial.print(F(" UCSR0B=0x")); Serial.println(badUcsr, HEX);
  }
  badIsr = 0;
  Serial.flush();
#endif
  // LED self-test time. Buttons are watched for the whole second, so a test-mode
  // button only has to be held for a moment at any time during the self-test.
  uint8_t heldAtBoot = 0, cand = 0, lowMs = 0;
  unsigned long t0 = millis(), last = t0;
  while (millis() - t0 < 1000) {
    if (heldAtBoot || millis() == last) continue;
    last = millis();
    uint8_t pin = 0;
    for (uint8_t i = 0; i < 5; i++) if (digitalRead(buttonPins[i]) == LOW) { pin = buttonPins[i]; break; }
    if (pin && pin == cand) { if (++lowMs >= 20) heldAtBoot = pin; }   // 20 ms debounce
    else { cand = pin; lowMs = pin ? 1 : 0; }
  }
#if SERIAL_STATUS
  printControls();
  printBootButton(heldAtBoot);
  Serial.flush();
#endif
  stage(STAGE_CONTROLS);

  // SAFE MODE: D2 held at reset, or audio start-up keeps restarting the board.
  if (heldAtBoot == BTN_HOME || failedBoots >= MAX_FAILED_BOOTS) {
    safeMode = true;
#if SERIAL_STATUS
    if (failedBoots >= MAX_FAILED_BOOTS)
      Serial.println(F("The board restarted several times during start-up - audio NOT started."));
    Serial.println(F("SAFE MODE: Audio Hacker off. Buttons/knobs are printed every second,"));
    Serial.println(F("red LED = any button pressed, blue LED blinks. Press RESET to retry."));
    Serial.flush();
#endif
    failedBoots = 0;                        // RESET after safe mode = fresh try
    stage(STAGE_STABLE);
    return;
  }
  digitalWrite(LED_STATUS, LOW);
  digitalWrite(LED_CLIP, LOW);

  // Diagnostic pass-through: D5 or D6 held at power-up / reset.
  if (heldAtBoot == BTN_BYPASS)    diagMode = 1;
  else if (heldAtBoot == BTN_SHOW) diagMode = 2;
  else if (heldAtBoot == BTN_NEXT) diagMode = DIAG_TONE;
  else if (heldAtBoot == BTN_PREV) diagMode = DIAG_RECORD;
  if (diagMode) {
    startDiag();
    return;
  }

  // Prime the pot smoothing filters with the real positions.
  potSmooth[0] = analogRead(POT_FREQ) << 2;
  potSmooth[1] = analogRead(POT_WIDTH) << 2;
#if USE_GAIN_POT
  gainQ6 = analogRead(POT_GAIN) >> 2;
#endif

  // Initial filter, designed before audio starts.
  designInto(activeBank, mode, potSmooth[0] >> 2, potSmooth[1] >> 2);
  potUsed[0] = potSmooth[0] >> 2;
  potUsed[1] = potSmooth[1] >> 2;
  startBlink();
  stage(STAGE_DESIGN);

  // AudioHacker.begin() enables the Timer1 overflow interrupt while the
  // overflow flag is already pending (Arduino's init() runs Timer1 for PWM).
  // Keep interrupts off until startAudioTimer() has replaced that setup.
  cli();
  AudioHacker.begin();   // SPI + pin setup (its Timer1 setup is replaced below)
  stage(STAGE_AH_BEGIN);
  startAudioTimer(SAMPLE_RATE);
  stage(STAGE_AUDIO_ON);

  fadeTarget = FADE_MAX;                    // fade in
}

// Mark the boot stable after 3 s in loop(); before that a restart counts as failed.
static void trackStability(unsigned long now) {
  if (bootStage < STAGE_LOOP) stage(STAGE_LOOP);
  if (bootStage < STAGE_STABLE && now > 4000) {
    stage(STAGE_STABLE);
    failedBoots = 0;
  }
}

// SAFE MODE loop: no audio; exercise and report the DJ Shield only.
void safeLoop(unsigned long now) {
  bool any = false;
  for (uint8_t i = 0; i < 5; i++) if (digitalRead(buttonPins[i]) == LOW) any = true;
  digitalWrite(LED_STATUS, any ? HIGH : LOW);
  digitalWrite(LED_CLIP, ((now >> 9) & 1) ? HIGH : LOW);
#if SERIAL_STATUS
  if (now - lastLoadMs >= 1000) {
    lastLoadMs = now;
    printControls();
  }
#endif
}

// Replace the library's Timer1 overflow mode with CTC mode: the timer resets
// itself in hardware on every compare match, so the sample rate is exact and
// jitter-free (the original example reloaded TCNT1 in software).
void startAudioTimer(unsigned long rate) {
  cli();
  TIMSK1 = 0;
  TCCR1A = 0;
  TCCR1B = _BV(WGM12) | _BV(CS10);          // CTC, prescaler 1
  OCR1A  = (uint16_t)(F_CPU / rate - 1);
  TCNT1  = 0;
  TIFR1  = _BV(ICF1) | _BV(OCF1B) | _BV(OCF1A) | _BV(TOV1);   // clear all pending
  TIMSK1 = _BV(OCIE1A);
  sei();
}

/* ======================================================================
   DIAGNOSTIC RAW PASS-THROUGH
   ADC -> DAC with nothing in between, to separate hardware / level / wiring
   problems from anything the HamFilter DSP does.
   ====================================================================== */

static unsigned long diagRate() { return (diagMode == 1) ? DIAG_RATE_FAST : DIAG_RATE_SLOW; }

static void printDiagBanner() {
  if (diagMode == DIAG_RECORD) recArmAt = millis() + 2000;
#if SERIAL_STATUS
  const unsigned long rate = diagRate();
  if (diagMode == DIAG_TONE) {
    Serial.println(F("DIAGNOSTIC: TEST TONE - 500 Hz and 1000 Hz beeps, 1 s each, generated in"));
    Serial.println(F("software (input and VOLUME knob not used). Should sound clean and steady."));
    Serial.println(F("Press RESET (or type n + Enter) to return to normal operation."));
  } else if (diagMode == DIAG_RECORD) {
    Serial.println(F("DIAGNOSTIC: RECORD - raw pass-through at 8000 Hz. Have the speech playing."));
    Serial.println(F("Recording of 3 seconds starts automatically in 2 seconds ..."));
  } else {
    Serial.print(F("DIAGNOSTIC: raw pass-through at "));
    Serial.print(rate);
    Serial.println(F(" Hz (no filtering, VOLUME knob not used). RESET or n = exit."));
  }
#endif
}

void startDiag() {
  const unsigned long rate = diagRate();
  printDiagBanner();
  // Wait (max 5 s) for the button to be released. A button that reads LOW for
  // longer is stuck or shorted - continue anyway rather than hang.
  unsigned long t0 = millis();
  while ((digitalRead(BTN_BYPASS) == LOW || digitalRead(BTN_SHOW) == LOW ||
          digitalRead(BTN_NEXT) == LOW || digitalRead(BTN_PREV) == LOW) &&
         millis() - t0 < 5000) {}
#if SERIAL_STATUS
  if (millis() - t0 >= 5000) Serial.println(F("WARNING: a button still reads pressed - stuck button or short?"));
#endif
  delay(50);                                // release debounce
  stage(STAGE_DESIGN);
  cli();                                    // see setup(): begin() + pending TOV1
  AudioHacker.begin();
  stage(STAGE_AH_BEGIN);
  startAudioTimer(rate);
  stage(STAGE_AUDIO_ON);
}

// Base64 alphabet: each 12-bit sample is sent as two 6-bit characters.
static char b64(uint8_t v) {
  v &= 63;
  if (v < 26) return 'A' + v;
  if (v < 52) return 'a' + v - 26;
  if (v < 62) return '0' + v - 52;
  return v == 62 ? '+' : '/';
}

// Audio stopped: print the recording from SRAM, then loop it through the DAC.
static uint16_t recSample(uint32_t i) {
  uint8_t hi = AudioHacker.readSRAM(0, (long)(i * 2));
  uint8_t lo = AudioHacker.readSRAM(0, (long)(i * 2 + 1));
  return ((uint16_t)hi << 8 | lo) & 0x0FFF;
}

// Quick verdict on the recording, printed before the long dump.
static void analyseRecording() {
#if SERIAL_STATUS
  uint16_t mn = 4095, mx = 0, prev = 2048, ones[12] = {0};
  uint32_t big = 0;
  for (uint32_t i = 0; i < REC_SAMPLES; i++) {
    uint16_t v = recSample(i);
    if (v < mn) mn = v;
    if (v > mx) mx = v;
    for (uint8_t b = 0; b < 12; b++) if (v & (1 << b)) ones[b]++;
    if (i && (v > prev ? v - prev : prev - v) > 1500) big++;
    prev = v;
  }
  // Flat-topping: real speech has only a handful of samples right at its peak;
  // a signal clipped before the ADC piles up many samples there.
  const uint16_t band = (mx - mn) / 50 + 2;           // 2% of the swing
  uint32_t nearMax = 0, nearMin = 0;
  for (uint32_t i = 0; i < REC_SAMPLES; i++) {
    uint16_t v = recSample(i);
    if (v + band >= mx) nearMax++;
    if (v <= mn + band) nearMin++;
  }
  Serial.println(F("--- Recording analysis ---"));
  Serial.print(F("ADC min ")); Serial.print(mn); Serial.print(F(" max ")); Serial.print(mx);
  Serial.print(F(" (peak-to-peak ")); Serial.print((uint32_t)(mx - mn) * 100 / 4095); Serial.println(F("%)"));
  Serial.print(F("samples within 2% of the top: ")); Serial.print(nearMax);
  Serial.print(F(", of the bottom: ")); Serial.println(nearMin);
  uint8_t stuck = 0;
  Serial.print(F("bit ones per 1000 (bit 11..0):"));
  for (int8_t b = 11; b >= 0; b--) {
    uint16_t pm = (uint32_t)ones[b] * 1000 / REC_SAMPLES;
    Serial.print(' '); Serial.print(pm);
    if (b < 8 && (pm < 50 || pm > 950)) stuck++;
  }
  Serial.println();
  Serial.print(F("glitches (jumps > 1500): ")); Serial.println(big);
  bool problem = false;
  if (mx - mn < 200) { Serial.println(F("VERDICT: almost no signal recorded - check source/cable.")); problem = true; }
  if (nearMax > 120 || nearMin > 120) {
    Serial.println(F("VERDICT: FLAT-TOPPED / CLIPPED waveform before the ADC. Turn the Audio Hacker"));
    Serial.println(F("  INPUT GAIN knob fully down (line level needs no gain), and set the source"));
    Serial.println(F("  volume to about half. Then record again."));
    problem = true;
  }
  if (stuck) { Serial.println(F("VERDICT: one or more low ADC bits never change - ADC/solder fault?")); problem = true; }
  if (big > 20) { Serial.println(F("VERDICT: many sample glitches - bad connection, noise or ADC fault.")); problem = true; }
  if (!problem) Serial.println(F("VERDICT: no clipping, stuck bits or glitches found on the board."));
  Serial.println(F("--------------------------"));
#endif
}

static void dumpRecording() {
  TIMSK1 = 0;                               // audio interrupt off during the dump
  digitalWrite(LED_STATUS, LOW);
  analyseRecording();
#if SERIAL_STATUS
  Serial.println(F("Recording done. Printing it now (~55 s at 9600 baud) - please wait."));
  Serial.println(F("Copy EVERYTHING from the START line to the END line and send it."));
  Serial.print(F("=== HAMREC START rate=8000 samples="));
  Serial.println(REC_SAMPLES);
  uint16_t sum = 0;
  uint8_t col = 0;
  for (uint32_t i = 0; i < REC_SAMPLES; i++) {
    uint16_t v = recSample(i);
    sum += v;
    Serial.write(b64(v >> 6));
    Serial.write(b64(v));
    if (++col == 32) { Serial.println(); col = 0; digitalWrite(LED_CLIP, !digitalRead(LED_CLIP)); }
  }
  if (col) Serial.println();
  Serial.print(F("=== HAMREC END sum="));
  Serial.println(sum);
  Serial.println(F("Now playing the recording back in a loop. Does it sound like what you heard"));
  Serial.println(F("live? Press RESET to exit."));
  Serial.flush();
#endif
  digitalWrite(LED_CLIP, LOW);
  recAddr = 0;
  recState = REC_PLAY;
  startAudioTimer(DIAG_RATE_SLOW);
}

static void startRecording() {
  if (recState != REC_IDLE) return;
  recArmAt = 0;
  recAddr = 0;
  recState = REC_RUN;
#if SERIAL_STATUS
  Serial.println(F("RECORDING 3 s ... (red LED on)"));
#endif
  digitalWrite(LED_STATUS, HIGH);
}

void printHelp() {
#if SERIAL_STATUS
  Serial.println(F("Test modes - type a letter in the Serial Monitor box, then Enter/Send"));
  Serial.println(F("(or hold the button during the 1 s LED self-test after RESET):"));
  Serial.println(F("  t = test tone (D4)   r = record (D3)   f = raw 22050 Hz (D5)"));
  Serial.println(F("  s = raw 8000 Hz (D6)   n = normal HamFilter   ? = this help"));
#endif
}

void printBootButton(uint8_t pin) {
#if SERIAL_STATUS
  if (!pin) { Serial.println(F("No button held at start-up -> normal operation.")); printHelp(); return; }
  Serial.print(F("Button D")); Serial.print(pin); Serial.print(F(" held at start-up -> "));
  switch (pin) {
    case BTN_HOME:   Serial.println(F("SAFE MODE")); break;
    case BTN_PREV:   Serial.println(F("RECORD test")); break;
    case BTN_NEXT:   Serial.println(F("TEST TONE")); break;
    case BTN_BYPASS: Serial.println(F("raw pass-through 22050 Hz")); break;
    default:         Serial.println(F("raw pass-through 8000 Hz")); break;
  }
  Serial.println(F("You can release the button now."));
#endif
}

// Switch between normal operation and the test modes without a reset.
static void switchMode(uint8_t newDiag) {
  if (newDiag == diagMode) { if (newDiag == DIAG_RECORD) startRecording(); return; }
  cli();
  TIMSK1 = 0;
  sei();
  digitalWrite(LED_STATUS, LOW);
  digitalWrite(LED_CLIP, LOW);
  diagMode = newDiag;
  recState = REC_IDLE;
  recAddr = 0;
  if (newDiag) {
    printDiagBanner();
    startAudioTimer(diagRate());
  } else {
#if SERIAL_STATUS
    Serial.println(F("Back to normal HamFilter operation."));
#endif
    // A boot straight into a test mode never designed the filter: do it now.
    potSmooth[0] = analogRead(POT_FREQ) << 2;
    potSmooth[1] = analogRead(POT_WIDTH) << 2;
    potUsed[0] = potSmooth[0] >> 2;
    potUsed[1] = potSmooth[1] >> 2;
    designInto(activeBank, mode, potUsed[0], potUsed[1]);
    memset((void*)states, 0, sizeof(states));
    fade = 0;
    fadeTarget = FADE_MAX;
    startAudioTimer(SAMPLE_RATE);
    statusDirty = true;
  }
}

void handleSerial() {
#if SERIAL_STATUS
  while (Serial.available()) {
    char c = Serial.read() | 0x20;            // lower case; CR/LF ignored below
    switch (c) {
      case 't': switchMode(DIAG_TONE);   break;
      case 'r': switchMode(DIAG_RECORD); break;
      case 'f': switchMode(1);           break;
      case 's': switchMode(2);           break;
      case 'n': switchMode(0);           break;
      case '?': case 'h': printHelp();   break;
      default: break;
    }
  }
#endif
}

void diagLoop(unsigned long now) {
  if (diagMode == DIAG_TONE) {
    toneStep = ((now / 1000) & 1) ? 32 : 16;          // 1000 Hz / 500 Hz
    digitalWrite(LED_STATUS, toneStep == 32 ? HIGH : LOW);
    digitalWrite(LED_CLIP,   toneStep == 32 ? LOW : HIGH);
    return;
  }
  if (diagMode == DIAG_RECORD) {
    if (recState == REC_IDLE &&
        (digitalRead(BTN_PREV) == LOW || (recArmAt && (long)(now - recArmAt) >= 0))) startRecording();
    if (recState == REC_DONE) dumpRecording();
    if (recState == REC_RUN) return;
    if (recState == REC_PLAY) {
      digitalWrite(LED_STATUS, ((now >> 8) & 1) ? HIGH : LOW);
      return;
    }
  }
  // Red/blue alternate; blue held on while the input clips.
  const uint8_t shift = (diagMode == 1) ? 7 : 9;      // ~4 Hz or ~1 Hz
  const bool phase = (now >> shift) & 1;
  uint8_t c;
  cli(); c = clipFlags; clipFlags = 0; sei();
  if (c) clipLedUntil = now + CLIP_LED_MS;
  const bool clipping = (long)(clipLedUntil - now) > 0;
  digitalWrite(LED_STATUS, phase ? HIGH : LOW);
  digitalWrite(LED_CLIP, (clipping || !phase) ? HIGH : LOW);
#if SERIAL_STATUS
  if (now - lastLoadMs >= 1000) {
    lastLoadMs = now;
    printLevel();
  }
#endif
}

/* ======================================================================
   MAIN LOOP (everything that is not time-critical)
   ====================================================================== */

void loop() {
  unsigned long now = millis();

  if (safeMode) {
    safeLoop(now);
    return;
  }
  trackStability(now);
  handleSerial();

  if (diagMode) {
    diagLoop(now);
    return;
  }

  handleButtons(now);
  handlePendingChange();

  if (now - lastPotMs >= POT_UPDATE_MS) {
    lastPotMs = now;
    handlePots();
  }

  updateLeds(now);

#if SERIAL_STATUS
  if (statusDirty && now - lastStatusMs >= 250) {
    statusDirty = false;
    lastStatusMs = now;
    printStatus();
  }
  if (now - lastLoadMs >= 5000) {
    lastLoadMs = now;
    printLoad();
  }
#endif
}

/* ---------------------------------------------------------------------- */

// Design coefficients for a mode into bank b (b must not be in use by the ISR,
// or the ISR must be muted).
void designInto(uint8_t b, uint8_t m, int pf, int pw) {
  dsp_design(&banks[b], &info, m, pf, pw, &LIMITS);
  statusDirty = true;
}

// Live retune: design into the idle bank, then swap with one atomic byte
// write. Filter state is kept, and because the pots are smoothed each step
// is small, so tuning is click-free without muting.
void retune(int pf, int pw) {
  uint8_t idle = activeBank ^ 1;
  designInto(idle, mode, pf, pw);
  activeBank = idle;
}

void requestMode(uint8_t m) {
  pendingMode = m;
  pendingBypass = false;          // choosing a mode switches the filter in
  changePending = true;
  fadeTarget = 0;                 // ISR fades out; handlePendingChange finishes
}

void requestBypass(bool on) {
  pendingMode = mode;
  pendingBypass = on;
  changePending = true;
  fadeTarget = 0;
}

// Once the ISR has faded to silence, swap topology / bypass, clear the filter
// history (so no stale energy pops out) and fade back in.
void handlePendingChange() {
  if (!changePending || fade != 0) return;
  changePending = false;

  bool modeChanged = (pendingMode != mode);
  mode = pendingMode;
  uint8_t idle = activeBank ^ 1;
  designInto(idle, mode, potUsed[0], potUsed[1]);

  cli();
  activeBank = idle;
  memset(states, 0, sizeof(states));
  bypass = pendingBypass;
  sei();

  if (modeChanged) startBlink();
  statusDirty = true;
  fadeTarget = FADE_MAX;
}

void handlePots() {
  const uint8_t pins[2] = { POT_FREQ, POT_WIDTH };
  bool changed = false;
  for (uint8_t i = 0; i < 2; i++) {
    int raw = analogRead(pins[i]);
    potSmooth[i] += raw - (potSmooth[i] >> 2);   // 1-pole smoothing, ~4 updates
    int v = potSmooth[i] >> 2;
    int d = v - potUsed[i];
    if (d > POT_HYSTERESIS || d < -POT_HYSTERESIS ||
        ((v == 0 || v == 1023) && v != potUsed[i])) {
      potUsed[i] = v;
      changed = true;
    }
  }
  if (changed && !changePending) retune(potUsed[0], potUsed[1]);

#if USE_GAIN_POT
  gainQ6 = analogRead(POT_GAIN) >> 2;            // 0..255 = x0..x4, byte write is atomic
#endif
}

/* ---------------------------------------------------------------------- */

void handleButtons(unsigned long now) {
  for (uint8_t i = 0; i < 5; i++) {
    uint8_t r = digitalRead(buttonPins[i]);
    if (r != buttonLast[i]) {
      buttonLast[i] = r;
      buttonChangeMs[i] = now;
    }
    if (r != buttonStable[i] && now - buttonChangeMs[i] >= DEBOUNCE_MS) {
      buttonStable[i] = r;
      if (r == LOW) onButton(buttonPins[i]);      // act on press
    }
  }
}

void onButton(uint8_t pin) {
  switch (pin) {
    case BTN_NEXT:   requestMode((mode + 1) % MODE_COUNT); break;
    case BTN_PREV:   requestMode((mode + MODE_COUNT - 1) % MODE_COUNT); break;
    case BTN_HOME:   requestMode(MODE_SSB); break;
    case BTN_BYPASS: requestBypass(!bypass); break;
    case BTN_SHOW:   startBlink(); statusDirty = true; break;
  }
}

/* ---------------------------------------------------------------------- */

void startBlink() {
  blinkToggles = 2 * (mode + 1);                  // mode 1 = 1 blink ... mode 7 = 7 blinks
  blinkNextMs = millis() + 300;
  digitalWrite(LED_STATUS, LOW);
}

void updateLeds(unsigned long now) {
  // Status LED: mode blink code first, then solid (filter) / slow blink (bypass).
  if (blinkToggles) {
    if ((long)(now - blinkNextMs) >= 0) {
      blinkToggles--;
      digitalWrite(LED_STATUS, (blinkToggles & 1) ? HIGH : LOW);
      blinkNextMs = now + ((blinkToggles & 1) ? 180 : 250);
    }
  } else if (bypass) {
    digitalWrite(LED_STATUS, ((now >> 9) & 1) ? HIGH : LOW);
  } else {
    digitalWrite(LED_STATUS, HIGH);
  }

  // Overload LED: stretch short clip events so they are visible.
  uint8_t c;
  cli(); c = clipFlags; clipFlags = 0; sei();
  if (c) clipLedUntil = now + CLIP_LED_MS;
  digitalWrite(LED_CLIP, ((long)(clipLedUntil - now) > 0) ? HIGH : LOW);
}

/* ---------------------------------------------------------------------- */

#if SERIAL_STATUS
void printStatus() {
  Serial.print(F("Mode "));
  Serial.print(mode + 1);
  Serial.print(' ');
  Serial.print(MODE_NAMES[mode]);
  if (bypass) Serial.print(F(" [BYPASS]"));
  Serial.print(F(": "));
  switch (mode) {
    case MODE_SSB:
    case MODE_AM:
      Serial.print(info.f1, 0); Serial.print(F(" - ")); Serial.print(info.f2, 0); Serial.print(F(" Hz"));
      break;
    case MODE_CW:
      Serial.print(F("centre ")); Serial.print(info.f1, 0);
      Serial.print(F(" Hz, BW ")); Serial.print(info.f2, 0); Serial.print(F(" Hz"));
      break;
    case MODE_NOTCH:
      Serial.print(info.f1, 0); Serial.print(F(" - ")); Serial.print(info.f2, 0);
      Serial.print(F(" Hz, notch ")); Serial.print(info.f3, 0);
      Serial.print(F(" Hz / ")); Serial.print(info.f4, 0); Serial.print(F(" Hz wide"));
      break;
    case MODE_BPF:
      Serial.print(F("centre ")); Serial.print(info.f1, 0);
      Serial.print(F(" Hz, BW ~")); Serial.print(info.f2, 0);
      Serial.print(F(" Hz, Q ")); Serial.print(info.f3, 1);
      break;
    default:
      Serial.print(F("cutoff ")); Serial.print(info.f1, 0);
      Serial.print(F(" Hz, Q ")); Serial.print(info.f3, 2);
      break;
  }
  Serial.print(F(", gain x"));
  Serial.print(gainQ6 / (float)UNITY_GAIN, 2);
  if (gainQ6 == 0 && !bypass) Serial.print(F("  <-- VOLUME knob (A2) at zero: no sound"));
  Serial.println();
}

void printLoad() {
  uint16_t maxc, ovr;
  cli(); maxc = isrMaxCycles; ovr = overruns; isrMaxCycles = 0; sei();
  const uint16_t budget = (uint16_t)(F_CPU / SAMPLE_RATE);
  Serial.print(F("Audio ISR: max "));
  Serial.print(maxc);
  Serial.print(F(" of "));
  Serial.print(budget);
  Serial.print(F(" cycles ("));
  Serial.print(100UL * maxc / budget);
  Serial.print(F("% CPU), overruns "));
  Serial.println(ovr);
  printLevel();
}

// DJ Shield check: button states (1 = released, 0 = pressed) and pot values.
void printControls() {
  Serial.print(F("DJ Shield check - buttons D2..D6: "));
  for (uint8_t i = 0; i < 5; i++) Serial.print(digitalRead(buttonPins[i]));
  Serial.print(F(" (all 1 = none pressed)  pots A0="));
  Serial.print(analogRead(POT_FREQ));
  Serial.print(F(" A1="));
  Serial.print(analogRead(POT_WIDTH));
  Serial.print(F(" A2="));
  Serial.print(analogRead(POT_GAIN));
  Serial.println(F(" (0..1023)"));
}

// Input level since the last report, from the raw 12-bit ADC codes.
// Mid-scale is 2048; full scale is 0..4095.
void printLevel() {
  uint16_t lo, hi;
  cli(); lo = adcMin; hi = adcMax; adcMin = 4095; adcMax = 0; sei();
  if (hi < lo) return;                       // no samples yet
  const uint16_t pp = hi - lo;
  Serial.print(F("Input level: ADC min "));
  Serial.print(lo);
  Serial.print(F(" max "));
  Serial.print(hi);
  Serial.print(F(" (peak-to-peak "));
  Serial.print(100UL * pp / 4095);
  Serial.print(F("% of full scale) - "));
  if (lo <= ADC_CLIP_LOW || hi >= ADC_CLIP_HIGH) Serial.println(F("CLIPPING: turn the source down"));
  else if (pp < 200)                         Serial.println(F("very low: turn the source up"));
  else if (pp < 800)                         Serial.println(F("low"));
  else                                       Serial.println(F("OK"));
}
#endif

/* ======================================================================
   AUDIO INTERRUPT - runs SAMPLE_RATE times per second
   ====================================================================== */

ISR(TIMER1_COMPA_vect) {
  // Output last sample first so DAC timing is fixed (1 sample latency).
  AudioHacker.writeDAC(dacOut);
  uint16_t raw = AudioHacker.readADC();

  if (raw < ADC_CLIP_LOW || raw > ADC_CLIP_HIGH) clipFlags |= CLIP_INPUT;
  if (raw < adcMin) adcMin = raw;
  if (raw > adcMax) adcMax = raw;

  if (diagMode) {                                 // raw pass-through / tests
    if (diagMode == DIAG_TONE) {
      uint8_t ph = tonePhase + toneStep;
      tonePhase = ph;
      dacOut = (uint16_t)(2048 + SINE32[ph >> 3]);
      return;
    }
    if (diagMode == DIAG_RECORD) {
      if (recState == REC_RUN) {
        AudioHacker.writeSRAM(0, (long)recAddr, (unsigned int)raw);
        recAddr += 2;
        if (recAddr >= REC_SAMPLES * 2) recState = REC_DONE;
      } else if (recState == REC_PLAY) {
        uint8_t b[2];
        AudioHacker.readSRAM(0, (long)recAddr, b, 2);
        dacOut = ((uint16_t)b[0] << 8 | b[1]) & 0x0FFF;
        recAddr += 2;
        if (recAddr >= REC_SAMPLES * 2) recAddr = 0;
        return;
      } else if (recState == REC_DONE) {
        return;                                   // hold until loop() dumps
      }
    }
    dacOut = raw;
    return;
  }

  // Remove the ADC mid-scale offset and any residual DC with a slow tracker.
  int16_t x = (int16_t)raw - 2048;
  int16_t dc = (int16_t)(dcAcc >> DC_SHIFT);
  dcAcc += x - dc;
  x -= dc;
  x *= (1 << DSP_INPUT_SHIFT);                    // to internal +/-8192 scale

  int16_t y = bypass ? x : bank_run(&banks[activeBank], states, x);

  // Anti-click fade + volume: one 8x8 multiply for the combined multiplier.
  uint8_t f = fade;
  if (f < fadeTarget) f++;
  else if (f > fadeTarget) f--;
  fade = f;
  uint16_t mult = (uint16_t)(bypass ? UNITY_GAIN : gainQ6) * f;   // Q13 (8192 = x1)
  int32_t prod = 0;
  DSP_MAC(prod, y, mult);                         // |prod| < 2^29
  int16_t out = (int16_t)(((uint32_t)prod << 1) >> 16);           // >>15: back to 12-bit scale

  if (out > 2047)  { out = 2047;  clipFlags |= CLIP_OUTPUT; }
  if (out < -2048) { out = -2048; clipFlags |= CLIP_OUTPUT; }
  dacOut = (uint16_t)(out + 2048);

  // CPU-load measurement: TCNT1 restarted from 0 at the compare match, so its
  // value now = cycles spent since the interrupt fired (incl. entry latency).
  uint16_t used = TCNT1;
  if (TIFR1 & _BV(OCF1A)) overruns++;             // next sample already due
  else if (used > isrMaxCycles) isrMaxCycles = used;
}
