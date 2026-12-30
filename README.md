# HamFilter – amateur radio audio filter for the Audio Hacker + DJ Shield

Arduino IDE firmware for the **nootropic design Audio Hacker** shield with the **DJ Shield**
on an Arduino Uno (ATmega328P). It cleans up the receive audio from a ham radio receiver.
It is a modified version of nootropic design's Audio Hacker
[Filter example](https://nootropicdesign.com/projectlab/2015/09/22/audio-hacker-filter/)
and keeps its LPF / HPF / BPF modes and button layout. The filter engine is new, and there are
four ham presets (see [Credits](#credits-and-licence)):

| # | Mode  | What it is | FREQ pot (A0) | WIDTH pot (A1) |
|---|-------|------------|---------------|----------------|
| 1 | **SSB**   | Voice band-pass. 4th-order Butterworth HP + 4th-order LP (24 dB/oct each side). Default 300–2700 Hz | Passband centre 1000–2000 Hz ("IF shift") | Passband width 1500–3300 Hz |
| 2 | **CW**    | 8th-order Butterworth band-pass (4 stagger-tuned stages): flat top, steep skirts | Centre (pitch) 400–1000 Hz | Steps of 100 / 150 / 200 / 250 / 300 / 400 / 500 Hz |
| 3 | **AM**    | Wide band-pass, default 200–3600 Hz | Centre 1400–2400 Hz | Width 2800–4000 Hz |
| 4 | **NOTCH** | Voice band-pass 300–2800 Hz + tunable notch for heterodynes / carriers / whistles | Notch frequency 200–3000 Hz | Notch width 20–250 Hz |
| 5 | **LPF**   | Resonant low-pass, 24 dB/oct (hiss cut) | Cutoff 150–4000 Hz (capped at 3600 Hz) | Resonance Q 0.6–12 |
| 6 | **HPF**   | Resonant high-pass, 24 dB/oct (rumble / hum cut) | Cutoff 150–3600 Hz | Resonance Q 0.6–12 |
| 7 | **BPF**   | Resonant peaking band-pass (2 stages) | Centre 150–3600 Hz | Resonance Q 1.2–24 |

With every pot centred, SSB gives exactly 300–2700 Hz and AM gives 200–3600 Hz.

![Measured response](docs/response.png)

*This response was measured by running the actual fixed-point filter code (see Testing).
The flat floor at about −55 dB is the fixed-point noise floor of the measurement. It is not leakage through the filter.*

---

## Controls (DJ Shield)

| Control | Function |
|---------|----------|
| Pot **A0** | FREQ: centre / cutoff / notch frequency |
| Pot **A1** | WIDTH: bandwidth / resonance (Q) / notch width |
| Pot **A2** | VOLUME: output gain ×0 … ×4. Unity gain is at about ¼ rotation. Set `USE_GAIN_POT 0` to fix it at unity |
| Button **D4** | NEXT mode (the filter-select button in the original project) |
| Button **D5** | FILTER IN / BYPASS. Switches between filtered and unfiltered audio for A/B comparison (the on/off button in the original). Bypass is always at unity gain |
| Button **D3** | PREVIOUS mode |
| Button **D2** | HOME: go straight to SSB |
| Button **D6** | SHOW: blink the current mode number again and print the status |
| **Red LED (A4)** | After a mode change it blinks the mode number (1–7). After that it is **solid** while filtering and **slowly blinking** in bypass |
| **Blue LED (A5)** | **OVERLOAD**: flashes when the ADC input is near full scale or the output clips |

Selecting a mode always switches the filter back in.

**Diagnostic raw pass-through:** hold **D5** while resetting for ADC→DAC at **22,050 Hz**, which matches the original
Filter example. Hold **D6** for **8,000 Hz**. Neither applies any processing. The LEDs alternate, and the serial monitor prints the input
level every second. See `USER_GUIDE.md` Section 8 for the test procedure for unclear audio.

**Start-up diagnostics:** a `Boot #` line reports unexpected restarts; holding **D2** at reset (or 3 failed start-ups in a row) enters SAFE MODE with the audio off. Other buttons held at reset: **D5** = raw pass-through at 22,050 Hz, **D6** = raw pass-through at 8,000 Hz, **D4** = test tone, **D3** = record 3 s of input and print it on the Serial Monitor (decode with `test/decode_hamrec.py`). You can also switch test modes by typing `t`, `r`, `f`, `s` or `n` in the Serial Monitor. See USER_GUIDE Section 8.

**Serial monitor (9600 baud, the Arduino IDE default; set by `SERIAL_BAUD`):** shows the exact filter edges, for example
`Mode 2 CW: centre 700 Hz, BW 200 Hz, gain x1.00`. Every 5 s it also prints the measured CPU load
of the audio interrupt, for example `Audio ISR: max 1396 of 2000 cycles (69% CPU), overruns 0`.

---

## Installing (Arduino IDE)

1. Install the Audio Hacker library. Download https://github.com/nootropicdesign/audio-hacker as a
   ZIP, then use **Sketch → Include Library → Add .ZIP Library…**.
2. Copy the `HamFilter` folder (it contains `HamFilter.ino` and `HamDsp.h`) into your sketchbook,
   then open `HamFilter.ino`.
3. Set **Tools → Board → Arduino Uno** and upload.

Compiling shows one warning, `"UINT16_MAX" redefined`. It comes from the Audio Hacker library
header and is harmless. The original example produces the same warning.

---

## Wiring and levels from the receiver

* **Input:** connect the receiver to the Audio Hacker **IN** jack with a 3.5 mm cable. The
  Audio Hacker mixes stereo input down to mono.
  * **Best:** a fixed-level line / "data" / ACC audio output, or the **headphone** jack.
  * **Speaker output:** keep the rig's volume low. A simple attenuator adds safety margin and gives
    the amplifier a load, e.g. 1 kΩ in series and 100 Ω to ground (about −21 dB).
    **Warning:** some radios use bridged (BTL) speaker amplifiers, where neither speaker
    terminal is ground. Grounding one side can damage the amplifier. If you are not sure, use the headphone jack.
* **Audio Hacker input gain:** set the on-board preamp gain to **minimum**. That is what
  nootropic design recommend for line-level sources. Only raise it if the source is very quiet.
* **Setting the level:** turn up the receiver's volume until the **blue LED** flickers only on
  the loudest peaks, then back off slightly. Set your listening level with the A2 pot. A steady blue LED means
  distortion: turn the rig down, or turn the A2 gain down if the output is clipping.
* **Output:** the Audio Hacker OUT jack is mono. It drives headphones (start at low volume), a small
  8 Ω speaker, or powered computer speakers.
* **Hum / buzz:** a ground loop between the rig, the PC USB port and the speaker is the usual cause. Try running the Arduino
  from a separate 5 V supply or a battery pack, or use an audio ground-loop isolator on the input.
* **Optional anti-alias RC:** the firmware samples at 8 kHz, so receiver audio above 4 kHz
  folds back into the passband. SSB and CW receive audio is normally already band-limited by the rig's IF
  filter. For wide AM/FM audio or very hissy audio stages, you can add 1 kΩ in series and 47 nF to
  ground at the input (a gentle first-order cut, −3 dB at about 3.4 kHz).

---

## Configuration (top of `HamFilter.ino`)

| Constant | Default | Notes |
|----------|---------|-------|
| `SAMPLE_RATE` | `8000` | See the CPU budget below. `10000` also runs (AM up to 4.5 kHz) but uses about 85 % of the CPU |
| `USE_GAIN_POT` | `1` | `0` fixes the output at unity gain |
| `SERIAL_STATUS` | `1` | `0` turns off the serial printout |
| `START_MODE` | `MODE_SSB` | Mode at power-up |
| `LIMITS` | – | Tuning range for every mode and pot (Hz, Q) |
| `CW_BANDWIDTHS[]` (in `HamDsp.h`) | 100…500 Hz | Selectable CW bandwidths |
| `FADE_MAX` | `128` | Mute/fade length when the mode changes (16 ms) |
| `POT_HYSTERESIS`, `POT_UPDATE_MS` | 3, 20 ms | Pot smoothing / redesign rate |
| `ADC_CLIP_LOW/HIGH` | 16 / 4079 | Input-overload threshold |
| Pin `#define`s | DJ Shield | Change these for other hardware |

If you change `SAMPLE_RATE` or `LIMITS`, also update the copy of `LIMITS` in `test/test_dsp.c`
so the tests stay meaningful.

---

## How it works

* **Sampling:** Timer1 runs in **CTC mode**, so the hardware restarts the timer and the sample clock is exact and
  jitter-free. The original example reloaded `TCNT1` in software. Each interrupt writes the previous output to
  the 12-bit DAC, reads the 12-bit ADC (with the AudioHacker library's `writeDAC()` / `readADC()`),
  processes the sample, and stores the result. The latency is one sample (125 µs).
* **DC offset:** a slow DC tracker (time constant 2⁸ samples, corner about 5 Hz) subtracts the ADC's
  mid-scale offset and any input DC before filtering.
* **Filters:** the filter is a cascade of up to 4 **fixed-point biquads**, designed with the RBJ Audio-EQ-Cookbook
  formulas. Coefficients are Q2.14, samples are 16-bit, and accumulation is 32-bit.
  * **Error feedback:** the bits dropped when the accumulator is rounded down are carried into
    the next sample. In testing this cut residual noise and limit cycles by up to about 5× compared with plain
    truncation, which matters most for narrow and low-frequency filters.
  * **Symmetry tricks:** LP, HP and notch sections share b0 = b2, and band-pass sections have b1 = 0 and b2 = −b0.
    These sections need 4 or 3 multiplies instead of 5.
  * **Fast multiply:** an inline AVR **hardware-multiply MAC** (Atmel AVR201 algorithm) replaces the
    `__mulhisi3` library calls. These changes cut the ISR from 2330 to 1372 cycles.
  * **Headroom:** each stage saturates at 2× ADC full scale, which leaves room for resonance peaks.
* **CW filter:** the 4-pole Butterworth prototype is mapped exactly from low-pass to band-pass, giving 4 stagger-tuned
  resonators. The make-up gain is measured on the digital sections, so the centre is at 0 dB and the
  −3 dB edges are where the bandwidth setting says. They are geometrically symmetric around the centre.
  Expect some ringing at 100–150 Hz bandwidth. That happens with any steep, narrow filter, so use 200–300 Hz for comfortable copy.
* **Resonant LPF/HPF:** a resonant section (your Q) plus a Butterworth section at the same cutoff. The resonant section's
  gain is scaled by 1/√Q so that high resonance does not overload the output. Overall audio therefore gets quieter as
  Q goes up. Use the volume pot to compensate.
* **No clicks:**
  * Turning a pot: the pot readings are smoothed and the new coefficients go into a second
    (double-buffered) bank, which is swapped in with a single atomic byte write. Each step is small and the filter
    history is kept, so tuning is smooth.
  * Mode change or bypass: the output fades out over 16 ms, the new filter is swapped in, its history is cleared,
    and the output fades back in.
* **Floating point** is used only in `loop()` to design coefficients. The interrupt never uses it.

---

## CPU budget (honest numbers)

The ATmega328P runs at 16 MHz with no FPU. At 8 kHz each sample has a budget of **2000 CPU cycles**.
The interrupt time was measured in the **simavr** cycle-accurate AVR simulator on the compiled firmware, with the ADC fed noise:

| Mode | Sections | ISR cycles | CPU used at 8 kHz | (at 10 kHz) |
|------|---------|-----------|------------------|-------------|
| SSB, AM, NOTCH | 4 | 1372–1380 | **≈69 %** | ≈86 % |
| CW | 4 (band-pass, 3 MACs each) | 1298–1303 | ≈65 % | ≈81 % |
| LPF / HPF | 2 | 942–947 | ≈47 % | ≈59 % |
| BPF | 2 | 906–911 | ≈45 % | ≈57 % |

About 450 of those cycles are fixed overhead, measured by profiling: bit-banging the MCP3201 ADC (the library clocks it at about 1.6 MHz),
writing the SPI DAC, saving and restoring registers, DC removal, and the gain/fade multiply. The firmware measures its own load at run time and prints it on the
serial monitor. That figure includes interrupt latency, e.g. 1396 cycles for SSB in the simulator, so check it on your hardware.

* **The 8 kHz default** is the classic rate for communications DSP. It comfortably covers 300–3000 Hz SSB and CW.
  AM is limited to about 3.6 kHz because band edges are capped at 0.45 × the sample rate.
* **Floating-point biquads** would cost several thousand cycles per sample on this CPU. That is why fixed point is used.
* **Adding more sections** (for example a notch inside the SSB filter, or steeper skirts) would push the 4-section modes past
  85 % at 8 kHz. Keep `DSP_MAX_SECTIONS` at 4 unless you lower the sample rate.
* **Remaining CPU time** (about 30 %) runs `loop()`: buttons, pots, LEDs, serial output, and coefficient redesign
  in float. That is enough for smooth tuning, but a redesign takes a few milliseconds of real time.

---

## Testing / verification status

What **has** been verified:

* **Compiles** with arduino-cli 1.6.0 and the Arduino AVR core 1.8.8 for **Arduino Uno** (13,494 bytes of flash (41 %), 500 bytes of RAM),
  using the current nootropic design `audio-hacker` library from GitHub. There are no warnings from the sketch itself.
* **Runs in the simavr simulator:** the timer, ISR, serial status output and mode buttons all work, there are no
  ISR overruns, and the cycle counts are in the table above.
* **DSP unit tests** (`test/test_dsp.c`) run the same `HamDsp.h` code on a PC. They check the response of every mode:
  * SSB edges −3.0 dB at 300 / 2700 Hz, 100 Hz attenuated 38 dB
  * CW 0 dB centre and −3 dB ±0.5 dB at the edges for every bandwidth step, with more than 46 dB rejection at 2.5 × BW
  * notch depth 48 dB
  * no 32-bit accumulator overflow under full-scale stress at all pot extremes
  * stability: the worst limit cycle is 37 internal LSB ≈ 9 DAC LSB (≈ −47 dBFS), only at extreme pot settings. With
    realistic 1-LSB ADC noise it drops to 19 internal LSB (≈ 5 DAC LSB)
* **AVR and PC results match bit for bit:** the AVR inline-assembly MAC and filter cascade (run in simavr) produce
  output identical to the PC reference. The coefficients designed on the AVR, with its 32-bit float, are identical to the PC's.

What has **not** been verified:

* The firmware **has not been run on a real Audio Hacker + DJ Shield.** The simulator cannot
  reproduce the real analog front end, the ADC's noise, or the actual ADC/DAC chips' behaviour.
* Listening tests have not been done. Please report the serial "Audio ISR" load figure and any
  clicks or distortion you hear.

Running the tests yourself (PC with gcc; the plot needs Python 3 + matplotlib):

```bash
cd test
gcc -O2 -DDSP_OVERFLOW_CHECK -o test_dsp test_dsp.c -lm && ./test_dsp
python3 plot_response.py      # regenerates docs/response.png from response.csv
```

---

## Files

```
HamFilter/HamFilter.ino   sketch: setup, controls, LEDs, serial, audio ISR
HamFilter/HamDsp.h        fixed-point biquad engine + filter designer (portable C)
test/test_dsp.c           PC unit tests for HamDsp.h
test/plot_response.py     response plot
test/decode_hamrec.py     decodes a RECORD serial dump to WAV + analysis
docs/response.png         measured response of the main presets
LICENSE                   GNU General Public License v3
```

---

## Credits and licence

**Hardware.** The [Audio Hacker](https://nootropicdesign.com/audiohacker/) shield and the [DJ Shield](https://nootropicdesign.com/dj-shield/)
are designed and sold by **nootropic design, LLC** (Michael Krumpus). HamFilter is only firmware;
it needs their hardware to run.

**Software this project started from.** HamFilter began as nootropic design's Audio Hacker
**Filter** example ([project write-up](https://nootropicdesign.com/projectlab/2015/09/22/audio-hacker-filter/)),
Copyright © 2015 nootropic design, LLC, released under the GNU GPL v3 or later. It also depends on
their [Audio Hacker Arduino library](https://github.com/nootropicdesign/audio-hacker)
(Copyright © 2013 nootropic design, LLC, GPL v3 or later) for all ADC, DAC and SRAM access. The
library is **not** included here. Install it from nootropic design's repository.

Kept from the Filter example:

* the timer-driven audio interrupt and its `writeDAC` then `readADC` sequence;
* the 22,050 Hz raw pass-through rate (diagnostic `f` / D5 mode);
* the LPF / HPF / BPF modes and their frequency and resonance controls on A0 / A1;
* the D4 (filter select) and D5 (on/off) buttons, and the LEDs on A4 / A5.

Changed in 2026 by Tristan Clark:

* the original musicdsp.org resonant filter was replaced with fixed-point biquads (`HamDsp.h`) at 8 kHz;
* added the SSB / CW / AM / NOTCH presets, the volume pot, the D2 / D3 / D6 buttons and the overload LED;
* added serial status output and the test-tone / record diagnostics, plus the PC tests in `test/`.

**Other references.** The filter formulas come from R. Bristow-Johnson's *Audio EQ Cookbook*. The
fast multiply follows Atmel application note AVR201.

**Licence.** Because HamFilter is a modified version of GPL-licensed code, it is also released
under the **GNU General Public License v3 or later**. The full text is in [`LICENSE`](LICENSE).
HamFilter comes with no warranty.

Audio Hacker, DJ Shield and nootropic design are names of nootropic design, LLC. HamFilter is an
independent project and is not affiliated with or endorsed by nootropic design.
