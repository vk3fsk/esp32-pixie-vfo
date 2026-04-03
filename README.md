# ESP32 VFO — Variable Frequency Oscillator

A simple HF VFO (1–30 MHz) built with an ESP32, SI5351A clock generator, SH1106 OLED display, and a rotary encoder.

## VFO Filtering is Not Included

As this VFO leverages a SI5351A to provide the frequency output for the transciever, some filtering is required to avoid spurious emissions on odd harmonics of the carrier.  This README does not cover the filtering.  Please see [SI5351 Output Filtering](si5351_output_filtering.md) for further details.  As this design is tested and the Pixie build is finalised this README will be updated with filter details.

---

## Features

| Feature | Detail |
|---|---|
| Band selection | Australian amateur HF bands (160m – 10m) |
| Frequency range | Clamped to the selected band's limits |
| Default frequency | CW calling frequency for the selected band |
| Step sizes | 10 Hz, 100 Hz, 1 kHz, 10 kHz |
| Step selection | Push encoder button to cycle through steps |
| Output | SI5351A CLK0 (single output) |
| Display | Frequency (large) + band, step size, and S-meter bar |
| S-meter | Bar graph + S-unit label (S0–S9, S9+) via ESP32 ADC |

---

## Hardware

| Component | Details |
|---|---|
| MCU | ESP32 development board (e.g., ESP32 DevKit V1) |
| Clock generator | SI5351A breakout board (e.g., Adafruit #2045 or clone) |
| Display | SH1106 1.3" 128×64 OLED (I2C) |
| Encoder | KY-040 or similar rotary encoder with push-button |
| S-meter interface | 100 kΩ + 47 kΩ resistor divider, 100 nF bypass cap |

---

## Wiring

### I2C Bus (shared by OLED and SI5351A)

```
ESP32 GPIO 21  →  SDA  (both OLED and SI5351A)
ESP32 GPIO 22  →  SCL  (both OLED and SI5351A)
ESP32 3.3V     →  VCC  (both OLED and SI5351A)
ESP32 GND      →  GND  (both OLED and SI5351A)
```

> **Note:** Both devices share the same I2C bus. The SI5351A default address is `0x60` and the SH1106 default address is `0x3C`. If your OLED uses `0x3D`, change the U8g2 constructor in `vfo.ino` to use `U8G2_SH1106_128X64_NONAME_F_HW_I2C` with the address override variant.

For further details of I2C in general, and how it provides support for multiple devices see [I2C How SDA SCL Works](i2c.md)

### Rotary Encoder

```
ESP32 GPIO 18  →  CLK (A)
ESP32 GPIO 19  →  DT  (B)
ESP32 GPIO  5  →  SW  (push-button)
ESP32 GND      →  GND
ESP32 3.3V     →  VCC  (if module has on-board pull-ups)
```

> **Note:** The sketch enables internal pull-ups on all three encoder pins. If your encoder module already has pull-up resistors on-board (most KY-040 modules do), this is fine — the internal pull-ups will simply be overridden.

### S-meter (Pixie AGC tap → ESP32 ADC)

```
ESP32 GPIO 34  ←  S-meter input  (ADC1 channel 6, input-only pin)
```

The S-meter reads the DC envelope on Q1's collector in the Pixie circuit.
A two-resistor voltage divider scales the 0–5 V Pixie signal down to a safe
0–1.6 V range for the ESP32 ADC.  See **[smeter.md](smeter.md)** for the full
interface circuit, Pixie tap-point instructions, and calibration procedure.

Quick-reference interface circuit:

```
Pixie Q1 collector
        │
       100 kΩ  (R1)
        │
        ├──────── GPIO 34 (ESP32)
        │
       100 nF  (C1, RF bypass)
        │
       47 kΩ   (R2)
        │
       GND  ── also connect to Pixie GND
```

### Wiring Diagram (ASCII)

```
                    ┌─────────────────────────────────────────┐
                    │              ESP32 DevKit               │
                    │                                         │
  SH1106 OLED       │  GPIO 21 (SDA) ──────────────────────── │──── SDA ──┐
  ┌──────────┐      │  GPIO 22 (SCL) ──────────────────────── │──── SCL ──┤
  │ SDA      │──────┘                                         │           │
  │ SCL      │                                                │           │
  │ VCC 3.3V │──── 3.3V                                       │           │
  │ GND      │──── GND                                        │           │
  └──────────┘                                                │           │
                                                              │           │
  SI5351A           │                                         │           │
  ┌──────────┐      │                                         │           │
  │ SDA      │──────┴─────────────────────────────────────────┘           │
  │ SCL      │──────────────────────────────────────────────────────────── ┘
  │ VCC 3.3V │──── 3.3V
  │ GND      │──── GND
  │ CLK0 OUT │──── RF Output (to Pixie VFO input)
  └──────────┘

  Rotary Encoder
  ┌──────────┐
  │ CLK      │──── GPIO 18
  │ DT       │──── GPIO 19
  │ SW       │──── GPIO  5
  │ GND      │──── GND
  │ VCC      │──── 3.3V
  └──────────┘

  S-meter interface
  Pixie Q1 collector
        │
       [100 kΩ]
        │
        ├────────────────────── GPIO 34
        │
       [100 nF]──── GND
        │
       [47 kΩ] ──── GND
```

---

## Required Libraries

Install both libraries via the **Arduino IDE Library Manager** (`Sketch → Include Library → Manage Libraries...`):

| Library | Author | Search term |
|---|---|---|
| **Etherkit SI5351** | Jason Milldrum | `si5351` |
| **U8g2** | oliver | `u8g2` |

---

## Arduino IDE Setup

1. Install the **ESP32 board package** if you haven't already:
   - Go to `File → Preferences → Additional Boards Manager URLs` and add:
     ```
     https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
     ```
   - Then go to `Tools → Board → Boards Manager`, search for `esp32`, and install **esp32 by Espressif Systems**.

2. Select your board: `Tools → Board → ESP32 Arduino → ESP32 Dev Module`

3. Select the correct COM/serial port: `Tools → Port`

4. Install the two libraries listed above.

5. Open `vfo.ino` and click **Upload**.

---

## Band Selection

The operating band is set at compile time by changing the `BAND` define near the top of `vfo.ino`:

```cpp
#define BAND  BAND_40M   // <-- change this to select your band
```

Available bands and their frequency limits:

| Define | Band | Frequency range | Default (CW calling) |
|---|---|---|---|
| `BAND_160M` | 160m | 1.800 – 1.875 MHz | 1.820 MHz |
| `BAND_80M`  | 80m  | 3.500 – 3.800 MHz | 3.500 MHz |
| `BAND_40M`  | 40m  | 7.000 – 7.300 MHz | 7.020 MHz |
| `BAND_20M`  | 20m  | 14.000 – 14.350 MHz | 14.025 MHz |
| `BAND_17M`  | 17m  | 18.068 – 18.168 MHz | 18.085 MHz |
| `BAND_15M`  | 15m  | 21.000 – 21.450 MHz | 21.025 MHz |
| `BAND_12M`  | 12m  | 24.890 – 24.990 MHz | 24.905 MHz |
| `BAND_10M`  | 10m  | 28.000 – 29.700 MHz | 28.025 MHz |

After changing `BAND`, re-compile and upload. The VFO will start at the CW calling frequency for the new band, the encoder will be clamped to that band's limits, and the selected band will be shown on the bottom-left of the display.

---

## Display Layout

```
┌────────────────────────────────┐
│ VFO                         Hz │   ← small labels
│                                │
│        7.020.000               │   ← large frequency display
│                                │
│────────────────────────────────│   ← separator line (y=48)
│ [████████░░░░░░░░░░░░]   S5    │   ← S-meter bar + S-unit label
│ Band: 40m          Step: 1 kHz │   ← band (left) + step size (right)
└────────────────────────────────┘
```

The S-meter bar is 100 pixels wide (full scale = S9+).  Each S-unit = 10 px.
The label cycles through `S0`, `S1` … `S9`, `S9+`.

---

## Operation

| Action | Result |
|---|---|
| Rotate encoder clockwise | Increase frequency by current step |
| Rotate encoder counter-clockwise | Decrease frequency by current step |
| Press encoder button | Cycle step size: 10 Hz → 100 Hz → 1 kHz → 10 kHz → 10 Hz … |

Frequency is clamped to the selected band's frequency limits.

---

## Tuning the Encoder Pulse-per-Detent Setting

Most common encoders (e.g., KY-040) produce **4 quadrature pulses per physical detent**. The sketch divides the raw pulse count by 4 so each click = one frequency step.

If your encoder produces **1 pulse per detent**, change this line in `loop()`:

```cpp
// Change this:
int32_t steps = delta / 4;

// To this:
int32_t steps = delta;
```

---

## SI5351_DISABLE — Bench / UI Test Mode

To test the encoder, display, and S-meter without the SI5351A board connected,
uncomment the `SI5351_DISABLE` define near the top of `vfo.ino`:

```cpp
#define SI5351_DISABLE
```

When defined:

- All SI5351A initialisation and `set_freq()` calls are **compiled out** — no
  I2C traffic is sent to the clock generator.
- The OLED, rotary encoder, step cycling, and S-meter bar all continue to work
  exactly as normal.
- A message is printed on the Serial Monitor at startup:
  ```
  SI5351_DISABLE defined — SI5351A skipped (bench/UI test mode).
  ```
- The SI5351A library is still `#include`d (so the build does not require
  removing the library), but no objects are instantiated or called at runtime.

Re-comment the line (or remove it) before connecting the SI5351A for normal
operation.

---

## SI5351A Crystal Load Capacitance

The sketch initialises the SI5351A with `SI5351_CRYSTAL_LOAD_8PF`. Most breakout boards use an 8 pF crystal. If your board uses a different value, change the `si5351.init()` call in `setup()`:

```cpp
// 8 pF (default for most breakout boards):
si5351.init(SI5351_CRYSTAL_LOAD_8PF, 0, 0);

// 6 pF:
si5351.init(SI5351_CRYSTAL_LOAD_6PF, 0, 0);

// 10 pF:
si5351.init(SI5351_CRYSTAL_LOAD_10PF, 0, 0);
```

---

## Serial Monitor

Connect at **115200 baud** to see frequency, step changes, and S-meter readings logged in real time:

```
ESP32 VFO starting...
VFO ready. Frequency: 7020000 Hz, Step: 1 kHz
Freq: 7021000 Hz
Freq: 7022000 Hz
Step: 10 kHz
Freq: 7032000 Hz
S-meter: ADC=342  S-unit=S3
S-meter: ADC=891  S-unit=S7
S-meter: ADC=1203 S-unit=S9+
```

---

## S-meter

See **[smeter.md](smeter.md)** for:

- Which point on the Pixie PCB to tap (Q1 collector)
- The interface circuit (voltage divider + RF bypass cap)
- ESP32 ADC pin selection rationale (GPIO 34 / ADC1)
- Calibration procedure (noise floor + S9 reference)
- Troubleshooting table
