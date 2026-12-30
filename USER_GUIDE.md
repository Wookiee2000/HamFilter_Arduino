# HamFilter User Guide

**Amateur Radio Receive-Audio Filter for the Nootropic Design Audio Hacker + DJ Shield (Arduino Uno)**

HamFilter is a modified version of nootropic design's Audio Hacker *Filter* example, and it runs on
their Audio Hacker and DJ Shield hardware. Full credits and the GPL v3 licence are in `README.md` →
**Credits and licence**. HamFilter is not affiliated with or endorsed by nootropic design.

---

## 1. Overview

HamFilter turns your Arduino Uno, Audio Hacker shield, and DJ Shield into a dedicated receive-audio DSP filter for amateur radio. It sits between your radio's audio output and your headphones or speaker, letting you narrow the passband, notch out interfering carriers, cut hiss or hum, and compare filtered vs. unfiltered audio at the press of a button.

### What You Need
* **Arduino Uno** (ATmega328P, 16 MHz)
* **Nootropic Design Audio Hacker shield**
* **Nootropic Design DJ Shield** stacked on top
* **Arduino IDE** on your computer + USB cable
* **3.5 mm audio cables** (radio to Audio Hacker **IN**; Audio Hacker **OUT** to headphones or speaker)

---

## 2. Installation (Arduino IDE)

1. **Install the Audio Hacker library:**
   * Download the library ZIP from https://github.com/nootropicdesign/audio-hacker (click **Code → Download ZIP**).
   * In the Arduino IDE, go to **Sketch → Include Library → Add .ZIP Library…** and select the downloaded ZIP file.
2. **Open the HamFilter sketch:**
   * Unzip the downloaded `HamFilter_Arduino.zip` package.
   * Copy the **`HamFilter`** folder (which contains both `HamFilter.ino` and `HamDsp.h`) into your Arduino sketchbook folder.
   * Open `HamFilter/HamFilter.ino` in the Arduino IDE.
3. **Upload to the Arduino Uno:**
   * Select **Tools → Board → Arduino Uno** and choose your COM/serial port under **Tools → Port**.
   * Click **Upload**.

### First Power-Up Check
1. Open **Tools → Serial Monitor** and set the baud box at its bottom right to **9600**. Mostly `??????` means this setting doesn't match the sketch (`SERIAL_BAUD`).
2. Press the Arduino **RESET** button. For the first second, **both** DJ Shield LEDs (red and blue) should light. Then the red LED blinks once (Mode 1, SSB) and stays on.
3. The Serial Monitor should show:
   ```text
   HamFilter for Audio Hacker - amateur radio receive filter
   Boot #1 (power-up)
   DJ Shield check - buttons D2..D6: 11111 (all 1 = none pressed)  pots A0=512 A1=498 A2=260 (0..1023)
   Mode 1 SSB: 300 - 2700 Hz, gain x1.02
   ```
   After you press RESET, the `Boot #` line reports how far the previous run got, for example `Boot #2 - previous run reached: running normally`. `(restarted early: RESET button, USB or power)` is normal if you pressed RESET within a few seconds of the last start. If it says `SOFTWARE CRASH`, see **Board Keeps Restarting** below.
   Press RESET again while turning the knobs: the `A0`/`A1`/`A2` values should change. If you hold a button during reset, its digit shows `0`.
4. **If the LEDs don't light in step 2:**
   * The sketch isn't running. Check the IDE reported "Done uploading" for the **Arduino Uno** board.
   * Or the DJ Shield isn't making contact. Re-seat it so every header pin goes fully into the Audio Hacker's stacking sockets, with nothing offset by one pin.
   * As a hardware cross-check, upload Nootropic's original example (**File → Examples → AudioHacker → Filter**). Its red LED should light at power-up. If it doesn't, the problem is the shield stack, not HamFilter.

### Board Keeps Restarting (Garbage After the First Lines, LEDs Stay On)
**Symptom:** the first lines are readable, then the text turns into short `⸮⸮H⸮` bursts, and both LEDs never go out. That pattern means the Arduino is **restarting every few milliseconds**. Each restart switches both LEDs on and begins printing `HamFilter...` again.

> **Fixed in this version:** firmware before this fix restarted every time at audio start-up. `AudioHacker.begin()` enables the Timer1 *overflow* interrupt while that interrupt is already pending, and HamFilter had no handler for it, so the processor jumped to address 0 (a restart). Interrupts are now held off during `begin()`, and a do-nothing overflow handler is in place. If any other unhandled interrupt ever occurs, the next boot prints `previous run hit an UNHANDLED INTERRUPT` with the enabled interrupt registers.

**What the sketch does:**
* If the board restarts **3 times in a row while the audio is starting**, the sketch stops starting the audio. Restarts during the 1 s self-test or in the main loop don't count, because they are almost always RESET presses. It drops into **SAFE MODE** and prints:
  ```text
  Boot #4 - previous run reached: filter design  <-- SOFTWARE CRASH
  The board restarted several times during start-up - audio NOT started.
  SAFE MODE: Audio Hacker off. ...
  ```
* `previous run reached` names the last step that completed before the restart.
* `SOFTWARE CRASH` means the restart came from the program. `(restarted early: RESET button, USB or power)` means it was a real hardware reset. The Uno can't tell the RESET button apart from a power dip, so if you didn't press RESET, suspect power.
* You can enter SAFE MODE at any time by **holding D2 while pressing RESET**. In SAFE MODE the Audio Hacker is never started. The buttons and knobs are printed every second, the red LED lights while a button is pressed, and the blue LED blinks.

**What to try, in order:**
1. **Power.** Unplug the headphones or speaker from **OUT** and press RESET. If the problem goes away, the USB port can't supply the stack under load. Power the Uno from a 7–12 V adapter on the barrel jack, keeping USB connected for the Serial Monitor, or use powered speakers.
2. **SAFE MODE (D2 + RESET).** If SAFE MODE runs steadily but normal start-up keeps restarting, the restart happens when the Audio Hacker starts. Re-seat the Audio Hacker and check its solder joints for bridges, especially on pins D7–D13, 5 V and GND.
3. **Nootropic's original example** (File → Examples → AudioHacker → Filter). If that also misbehaves, the fault is in the hardware or power, not HamFilter.
4. Send the first `Boot #` lines from the Serial Monitor.

> **Note on compile warning:** You will see one compiler warning: `"UINT16_MAX" redefined`. This comes from the Audio Hacker library itself (it also appears in the original Nootropic Design examples) and is harmless.

---

## 3. Connecting to Your Radio & Setting Levels

### Wiring
* **Audio Input (IN jack):** Connect your receiver's audio output to the Audio Hacker **IN** jack with a standard 3.5 mm cable. Stereo inputs are automatically mixed to mono.
  * **Best choice:** A fixed-level **LINE / DATA / ACC** audio output, or the **headphone jack**.
  * **Speaker output (use with caution):** Keep the radio's volume low. For extra protection and a proper load, insert a simple resistor pad: **1 kΩ in series** with the signal lead and **100 Ω to ground** at the Audio Hacker input (~21 dB attenuation).
  * **Warning — Bridged (BTL) speaker outputs:** Some modern transceivers use bridged speaker amplifiers where *neither* speaker terminal is connected to ground. Grounding one side through the Audio Hacker's 3.5 mm jack can damage the radio's audio amplifier. If you are unsure, **use the headphone or ACC/DATA jack instead**.
* **Audio Output (OUT jack):** The Audio Hacker **OUT** jack is mono and can drive headphones (start with the volume knob turned down), a small 8 Ω speaker, or powered desktop speakers.

### Setting the Input & Output Gain
1. Turn the **on-board Audio Hacker input gain** knob to **minimum** (recommended for line/headphone levels; only turn it up if your source is unusually quiet).
2. Turn the DJ Shield **VOLUME pot (A2)** to about **¼ rotation** (unity gain, ×1.0).
3. Tune to a strong station or band noise and slowly raise your **radio's volume** until the **blue LED (A5)** flickers *only* on the loudest peaks, then back off slightly.
4. Use the DJ Shield **VOLUME pot (A2)** to set your comfortable listening level.

> **Blue LED rule of thumb:** Occasional brief flickers on loud static crashes are fine. A **steady or frequently lit blue LED** means clipping/distortion — turn down the radio's volume (if the input is overloading) or turn down **A2** (if the output is overloading).

### Preventing Hum & Aliasing
* **Hum or buzz:** Usually a ground loop between the radio, your PC's USB port, and powered speakers. Power the Arduino from a separate 5 V supply or battery pack instead of the PC USB port, or place an inexpensive 3.5 mm audio ground-loop isolator on the input.
* **High-frequency audio folding (aliasing):** HamFilter samples at **8 kHz**, meaning any audio above **4 kHz** can fold back into the passband. On SSB and CW, your radio's IF filter already cuts everything above ~3 kHz, so this is rarely an issue. For wide AM/FM receivers or hissy audio stages, you can add a simple external RC filter at the input: **1 kΩ in series** and **47 nF to ground** (−3 dB around 3.4 kHz).

---

## 4. Controls & Indicators (DJ Shield)

### Knobs (Potentiometers)

| Knob | Pin | Function |
|------|-----|----------|
| **FREQ** | `A0` | Adjusts centre frequency, cutoff frequency, or notch frequency (depends on mode) |
| **WIDTH** | `A1` | Adjusts passband width, CW bandwidth step, notch width, or resonance `Q` |
| **VOLUME** | `A2` | Output gain from **×0 (muted)** to **×4**. Unity gain (×1.0) is at roughly **¼ rotation**. *(Always ×1.0 in Bypass mode.)* |

### Buttons

| Button | Pin | Function |
|--------|-----|----------|
| **HOME** | `D2` | Jump straight to **Mode 1 (SSB)** and engage the filter |
| **PREV** | `D3` | Step to the **previous** mode (wraps 1 → 7) |
| **NEXT** | `D4` | Step to the **next** mode (wraps 7 → 1) — *same button as the original Audio Hacker filter project* |
| **BYPASS** | `D5` | Toggle **Filter IN / BYPASS** for instant A/B comparison — *same button as the original on/off* |
| **SHOW** | `D6` | Re-blink the current mode number on the red LED and print current settings to the Serial Monitor |

> Selecting any mode with **NEXT**, **PREV**, or **HOME** automatically switches the filter back **IN** if it was bypassed. Mode and bypass transitions fade out and back in smoothly over 16 ms so there are no loud pops or clicks.

### LEDs

| LED | Pin | Meaning |
|-----|-----|---------|
| **Red (Status)** | `A4` | Blinks **1 to 7 times** after a mode change (or when **SHOW** is pressed) to tell you which mode is active. Afterwards: **solid ON** = filter active; **slow blink** = bypass active. |
| **Blue (Overload)** | `A5` | Flashes whenever the input ADC or output DAC clips. |

---

## 5. Operating Modes & Tuning Guide

When you power up, HamFilter starts in **Mode 1 (SSB)** with the filter engaged.

| # | Mode | Red LED Blinks | FREQ (`A0`) | WIDTH (`A1`) | Best Used For |
|---|------|----------------|-------------|--------------|---------------|
| **1** | **SSB** | 1 | Passband centre (1000–2000 Hz) | Width (1500–3300 Hz) | Everyday SSB voice, cutting adjacent-channel QRM |
| **2** | **CW** | 2 | Pitch / centre (400–1000 Hz) | 7 steps: 100, 150, 200, 250, 300, 400, 500 Hz | Morse code copy in crowded bands |
| **3** | **AM** | 3 | Passband centre (1400–2400 Hz) | Width (2800–4000 Hz) | AM / shortwave broadcast listening |
| **4** | **NOTCH** | 4 | Notch freq (200–3000 Hz) | Notch width (20–250 Hz) | Removing steady heterodynes, tuning carriers, and whistles |
| **5** | **LPF** | 5 | Cutoff (150–3600 Hz) | Resonance Q (0.6–12) | Cutting high-frequency band hiss / harshness |
| **6** | **HPF** | 6 | Cutoff (150–3600 Hz) | Resonance Q (0.6–12) | Cutting AC hum, bass boom, or low-frequency rumble |
| **7** | **BPF** | 7 | Centre (150–3600 Hz) | Resonance Q (1.2–24) | Classic peaking filter / audio tone isolation |

### Mode-by-Mode Tips

#### Mode 1 — SSB (Voice Band-Pass)
* **Default (both pots centred):** **300 – 2700 Hz** with steep 24 dB/octave skirts on both sides.
* **Operating tip:** Think of **FREQ** as an audio **IF Shift** and **WIDTH** as a bandwidth control. If splatter is coming from an adjacent station on the high side, narrow **WIDTH** slightly and nudge **FREQ** down. For weak-signal DX voice, narrowing to ~1800–2100 Hz focused around 1200–1500 Hz improves intelligibility.

#### Mode 2 — CW (Narrow Band-Pass)
* **Response:** 8th-order Butterworth (4 stagger-tuned stages) with a flat passband top and steep skirts (>46 dB stopband rejection).
* **Setting your pitch:** Match **FREQ** to your transceiver's CW sidetone/BFO pitch (typically 600–800 Hz).
* **Choosing bandwidth:** Turn **WIDTH** to select one of seven calibrated steps: **100, 150, 200, 250, 300, 400, or 500 Hz**.
  * **200–300 Hz** is the sweet spot for comfortable copy with minimal ringing.
  * **100–150 Hz** gives maximum selectivity in contests or pile-ups, but expect some natural filter ringing (inherent to any steep, narrow filter).

#### Mode 3 — AM (Wide Band-Pass)
* **Default (both pots centred):** **200 – 3600 Hz** (the upper edge is capped at 3600 Hz at the default 8 kHz sample rate).
* **Operating tip:** Use **WIDTH** to trim high-frequency static on noisy medium-wave/shortwave stations, or raise `SAMPLE_RATE` to `10000` in `HamFilter.ino` if you want AM audio up to ~4.5 kHz (see Section 7).

#### Mode 4 — NOTCH (Voice Band-Pass + Tunable Notch)
* **Passband:** Fixed **300 – 2800 Hz** voice filter, combined with a deep tunable notch (~48 dB depth).
* **Operating tip:** Start with **WIDTH** near the middle (~100–120 Hz) so the notch is easy to hear as you sweep **FREQ** across the whistle. Once the heterodyne drops out, narrow **WIDTH** down so you remove as little of the voice audio as possible.

#### Modes 5, 6, 7 — Classic Resonant LPF / HPF / BPF
* These preserve the original Audio Hacker resonant filter behavior, upgraded to the fixed-point biquad engine.
* **Volume note for LPF/HPF:** As you turn **WIDTH (Q)** up, the firmware automatically scales down the passband gain so the resonant peak does not clip the output. Simply turn up **VOLUME (A2)** to compensate.

---

## 6. Using the Serial Monitor

Connect the Arduino Uno to your computer and open **Tools → Serial Monitor** at **9600 baud** (the Arduino IDE default; set by `SERIAL_BAUD` in the sketch). If you see `??????` instead of text, the baud setting in the Serial Monitor does not match.

* Whenever you switch modes, turn a knob, or press **SHOW (D6)**, HamFilter prints the exact frequency settings and gain:
  ```text
  Mode 1 SSB: 300 - 2700 Hz, gain x1.00
  Mode 2 CW: centre 700 Hz, BW 200 Hz, gain x1.00
  Mode 4 NOTCH: 300 - 2800 Hz, notch 1000 Hz / 80 Hz wide, gain x1.00
  ```
* Every 5 seconds, it prints the real-time CPU load of the audio interrupt:
  ```text
  Audio ISR: max 1396 of 2000 cycles (69% CPU), overruns 0
  ```
  As long as **overruns** stays `0`, the Arduino is keeping up with every audio sample cleanly.
* Straight after the CPU-load line, it prints the **input level** measured at the ADC over the last 5 seconds:
  ```text
  Input level: ADC min 860 max 3166 (peak-to-peak 56% of full scale) - OK
  ```
  The ADC reads 0–4095, and silence sits at about 2048. The verdict at the end is `CLIPPING`, `very low`, `low` or `OK`. Aim for **OK** on normal speech: roughly 20–80% peak-to-peak and never `CLIPPING`.

---

## 7. Customizing `HamFilter.ino`

All user-configurable options live at the top of `HamFilter/HamFilter.ino`:

| Setting | Default | What It Controls |
|---------|---------|------------------|
| `SAMPLE_RATE` | `8000UL` | Audio sample rate in Hz. `8000` uses ~69% CPU on 4-stage modes. `10000UL` extends AM to ~4.5 kHz but pushes CPU load to ~86% — watch the Serial Monitor for `overruns 0`. |
| `USE_GAIN_POT` | `1` | Set to `0` to disable pot `A2` and lock output gain at unity (×1.0). |
| `SERIAL_STATUS` | `1` | Set to `0` to disable Serial Monitor output. |
| `START_MODE` | `MODE_SSB` | Power-up mode (`MODE_SSB`, `MODE_CW`, `MODE_AM`, `MODE_NOTCH`, `MODE_LPF`, `MODE_HPF`, `MODE_BPF`). |
| `LIMITS` | See sketch | Min/max frequency and Q ranges for every mode. |
| `CW_BANDWIDTHS[]` | `100..500` | Located in `HamDsp.h` — edit the list of selectable CW bandwidths. |

---

## 8. Diagnosing Unclear or Unintelligible Audio

If speech is hard to understand, **even in Bypass**, use the two built-in **raw pass-through test modes**. They send the ADC straight to the DAC with **no filtering, DC removal, fade or volume processing**, so you can tell whether the problem comes from the hardware and levels or from the firmware.

### Entering a Test Mode
**Easiest way: type a letter in the Serial Monitor.** Type the letter in the box at the top or bottom of the Serial Monitor, then press **Enter** or **Send**. No reset is needed.

| Type | Test |
|------|------|
| `t` | Test tone (same as D4) |
| `r` | Record (same as D3). The 3 s recording starts **automatically 2 s later**, so have the speech playing. |
| `f` | Raw pass-through at 22,050 Hz (same as D5) |
| `s` | Raw pass-through at 8,000 Hz (same as D6) |
| `n` | Back to normal HamFilter |
| `?` | Print this list |

**With the buttons:** press RESET, then press and hold the button **while both LEDs are lit** (the 1 s self-test). A short press at any time during that second works. The Serial Monitor confirms it, for example `Button D4 held at start-up -> TEST TONE`. If it prints `No button held at start-up`, the press was too early or too late, so try again. On a real Uno the bootloader adds about 0.5–1 s after RESET before the LEDs come on.

| Hold at power-up | Test mode | LEDs |
|------------------|-----------|------|
| **D5** (BYPASS) | **Raw pass-through at 22,050 Hz**: the same sample rate and ADC/DAC sequence as Nootropic Design's original *Filter* example | Red/blue alternate **fast** (~4 Hz) |
| **D6** (SHOW) | **Raw pass-through at 8,000 Hz**: the same sample rate as HamFilter, with no DSP | Red/blue alternate **slowly** (~1 Hz) |
| **D4** (NEXT) | **Test tone**: 500 Hz and 1,000 Hz beeps, 1 s each, made in software (the input is not used). Tests the DAC, output stage, cable and headphones/speaker on their own. | Red = 1,000 Hz, blue = 500 Hz |
| **D3** (PREV) | **Record**: raw 8,000 Hz pass-through. Press **D3 again** to record 3 s of input into the Audio Hacker's SRAM. The recording is printed on the Serial Monitor as text, then played back in a loop. | Red on while recording; blue flickers while printing |

While a test mode is running, the blue LED **stays lit** whenever the input clips. The Serial Monitor (9600 baud) prints the `Input level` line **once a second**. Press **RESET** to go back to normal HamFilter operation. Buttons and knobs do nothing in test mode.

### Test Procedure
Use the same audio source, such as the same YouTube clip, for every step:
1. **Check the level first.** In either test mode, adjust the source volume until the Serial Monitor shows `OK` on speech and **never** `CLIPPING`. Set the Audio Hacker's **on-board INPUT GAIN knob (preamp) to minimum** for PC, phone or radio line/headphone sources. If that knob was turned up for a microphone, line-level audio will clip heavily and sound garbled.
2. **Listen in the 22,050 Hz test mode (hold D5).**
3. **Listen in the 8,000 Hz test mode (hold D6).**
4. **Listen in normal HamFilter operation:** SSB mode, then Bypass (D5).

### Tone and Recording Tests (Send the Recording for Analysis)
These two tests separate the **input side** (cable, level, ADC) from the **output side** (DAC, output jack, headphones/speaker).

1. **Test tone (hold D4 at reset).** You should hear two steady, clean pitches that alternate every second. A very faint high whistle is normal at 8 kHz.
   * If the tone is **rough, buzzy, crackly or broken up**, the problem is on the output side or the power supply: check the output cable, plug and headphones/speaker. The Audio Hacker output is line level; try powered speakers or a headphone amplifier instead of driving a speaker directly.
2. **Recording (hold D3 at reset).**
   1. Start the YouTube speech and set the level so the Serial Monitor shows `OK` (20–60%).
   2. Type `r` + Enter (or hold D3 at reset). Recording starts by itself 2 s later, and the red LED lights for 3 s.
   3. The board first prints a short `--- Recording analysis ---` block with a `VERDICT:` line. It reports a **flat-topped (clipped) waveform** before the ADC, stuck ADC bits, or glitches.
   4. The Serial Monitor then prints `=== HAMREC START ...`, then about 750 lines of letters, then `=== HAMREC END sum=...`. This takes about **55 seconds** at 9600 baud. Do not touch anything while it prints.
   5. Copy **everything from the START line to the END line** (timestamps may be on or off) and send it. It is decoded with `test/decode_hamrec.py` into a WAV file. The script checks the checksum, finds clipping, dead or stuck ADC bits and glitches, and shows the spectrum, so it shows exactly what the Arduino received.
   6. The recording then plays back in a loop through the output. Note whether it sounds the same as the live audio.

### What the Results Mean

| Result | Most likely cause | What to do |
|--------|-------------------|------------|
| **Unclear even in the 22,050 Hz test** | **Hardware, level or wiring**, not the HamFilter firmware: clipping in the Audio Hacker's input preamp (its **INPUT GAIN knob** gives up to 100× gain and must be **fully down** for PC/phone/radio audio), source volume too high, a mono/stereo plug mismatch, a poor connection, or a ground loop | Fix the level until it reads `OK`. Try a different cable and source, and run the Arduino from a battery or a separate supply instead of the PC's USB port. Then re-test. |
| **Clear at 22,050 Hz, unclear at 8,000 Hz** | **Aliasing.** Wide-band program audio such as YouTube music beds and sibilance above 4 kHz folds back into the voice band at 8 kHz, because the Audio Hacker has no anti-alias filter. | Add the **1 kΩ + 47 nF** RC low-pass at the Audio Hacker input (Section 3). Real receiver audio from SSB/CW is normally already limited to under 3 kHz by the rig's IF filter, so this matters much less on the air than with YouTube audio. Please report the result: a higher-rate version of the firmware may be needed. |
| **Clear in both test modes, unclear only in normal HamFilter** | A firmware problem | Please report your Serial Monitor output (mode line, `Audio ISR` line and `Input level` line). |
| **Test tone (D4) is rough or broken up** | Output side: DAC, output jack, cable, load or power | Check the output cable and plug, and use powered speakers or headphones. Try a different USB port or power supply. |
| **Level stuck around 20–30% however loud the speech, and garbled** | Preamp or source clipping before the ADC: the waveform is flattened, so the meter can't show the overload | Turn the Audio Hacker **INPUT GAIN knob fully counter-clockwise (down)** and the PC volume to about 50%, then re-test with `f`. The `r` verdict confirms it. |
| **Clean tone, garbled recording** | Input side: cable, plug type, level or ADC | Send the HAMREC text. The analysis shows whether it is clipping, a bad bit or connection, or aliasing. |

> **About the 8 kHz sample rate:** HamFilter processes audio at 8,000 samples per second, which is enough for voice up to about 3.6 kHz. Bench simulations of the firmware with speech in Bypass show it should stay clearly intelligible. However, strong audio above 4 kHz at the input, as in typical YouTube program audio, will add a harsh, hissy "aliasing" garble that a 22,050 Hz system does not have.

---

## 9. Troubleshooting

| Symptom | Likely Cause | Fix |
|---------|--------------|-----|
| **Blue LED stays lit / audio sounds distorted** | Input or output clipping | Turn down the radio's volume until the blue LED only flickers on peaks; keep Audio Hacker on-board gain at minimum; check **A2** volume pot. |
| **Loud 50/60 Hz hum or buzz** | Ground loop (rig ↔ USB ↔ speaker) | Run the Arduino from a separate 5 V supply/battery, or add a 3.5 mm ground-loop isolator on the input. |
| **Ringing sound in CW mode** | Very narrow bandwidth (100–150 Hz) | Normal for a steep 8th-order filter; widen **WIDTH** to 200–300 Hz for everyday copy. |
| **Audio gets quieter when turning up Q in LPF/HPF** | Automatic headroom scaling | Intended to prevent clipping at high resonance; raise **VOLUME (A2)** to compensate. |
| **Strange high-pitched aliases on wide AM/FM** | Audio above 4 kHz folding back | Add the optional 1 kΩ + 47 nF RC filter on the input, or try `SAMPLE_RATE 10000UL`. |
| **Serial Monitor shows `??????` / garbage** | Serial Monitor baud does not match the sketch | Set the Serial Monitor to **9600** baud (or change `SERIAL_BAUD`, then match it). |
| **Readable lines, then `⸮⸮H⸮` bursts; LEDs never go out** | Board restarting repeatedly (power or hardware during audio start) | See **Section 2 → Board Keeps Restarting**. Try D2 + RESET (SAFE MODE). |
| **No LEDs at all, not even the 1 s self-test at reset** | Sketch not running, or DJ Shield not making contact | See **Section 2 → First Power-Up Check**, step 4. |
| **Speech unintelligible, even in Bypass** | Input clipping or INPUT GAIN knob too high; or 8 kHz aliasing of wide-band (e.g. YouTube) audio | Follow the **Section 8** test procedure. It tells you which one it is. |
| **Status line ends `VOLUME knob (A2) at zero: no sound`** | The A2 pot is fully counter-clockwise (gain ×0) | Turn **A2** up. About a quarter turn gives ×1. The test modes ignore A2. |
| **Serial shows `CLIPPING` or `very low`** | Source level wrong for the Audio Hacker input | Turn the source down or up (with the on-board INPUT GAIN knob (preamp) at minimum) until it shows `OK`. |
| **No sound at all** | Volume at zero, wrong jack, or bypass/cables | Check **A2** isn't fully counter-clockwise; verify radio is in **IN** and headphones in **OUT**; press **D5** to test Bypass. |
| **Overruns > 0 in Serial Monitor** | Sample rate set too high | Lower `SAMPLE_RATE` back to `8000UL`. |

---

*Note: This firmware has been compiled for Arduino Uno and verified in PC unit tests and the cycle-accurate `simavr` AVR simulator, but has not yet been tested on physical Audio Hacker hardware. If you notice any unexpected behavior or ISR load numbers on your board, check the Serial Monitor at 9600 baud.*
