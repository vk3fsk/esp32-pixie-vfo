# S-meter for the Pixie CW Transceiver

This document explains where to tap the Pixie circuit for an S-meter signal,
the interface circuit needed to protect the ESP32 ADC, and how the firmware
converts the ADC reading into an S-unit bar graph on the OLED.

---

## How the Pixie receiver works (signal path summary)

```
Antenna
  │
  ▼
Band-pass filter (L1/C1/C2)
  │
  ▼
Q1 — NPN transistor used as both mixer and audio amplifier
  │   (collector load = L2 / RFC)
  │
  ├──► Audio output → headphones / speaker
  │
  └──► Detector / envelope — the RF envelope on Q1's collector
       is the signal we tap for the S-meter
```

The Pixie uses a single transistor (Q1, typically a 2N3904 or equivalent) as
a direct-conversion mixer.  The RF signal from the antenna mixes with the VFO
injection on Q1's base.  The resulting audio difference frequency appears at
Q1's collector, along with a rectified DC component whose amplitude tracks the
strength of the received RF signal.  This DC component is the S-meter tap.

---

## Where to connect on the Pixie PCB

### Best tap point — Q1 collector (RF detector output)

```
Pixie schematic fragment:

  +5 V
    │
   RFC / L2  (RF choke, ~100 µH)
    │
    ├──────────────────────────────── Audio out (via C_audio)
    │
    │   ← TAP HERE (Q1 collector)
    │
   [Q1 collector]
    │
   [Q1] (2N3904 or similar)
    │
   GND (emitter, via R_emitter if fitted)
```

**On the PCB**, Q1's collector is the junction of:
- the RF choke (L2) going up to +5 V
- the audio coupling capacitor going to the headphone jack
- (sometimes) a bypass capacitor to GND

Solder a short wire to the **collector leg of Q1** (or to the pad where L2
meets the audio capacitor).  This is the single best point for the S-meter.

> **Why this point?**
> The rectified DC level here rises with received signal strength because Q1
> acts as an envelope detector as well as a mixer.  No additional detector
> diode is needed.

### Alternative tap — audio output line

If you cannot easily reach Q1's collector, you can tap the audio line
**before** the volume control (if fitted) or directly at the headphone jack
tip.  The AC audio amplitude also tracks signal strength, but you will need a
simple peak-detector circuit (one diode + RC) to convert it to a DC level
before feeding the ESP32 ADC.

---

## Interface circuit (Q1 collector → ESP32 GPIO 34)

The Pixie runs on 5 V and Q1's collector can swing from near 0 V up to ~4 V.
The ESP32 ADC input must not exceed **3.3 V**.  A simple resistor divider plus
RF bypass capacitor is all that is needed.

### Recommended circuit

```
Q1 collector (Pixie)
        │
       [R1]  100 kΩ          ← current-limiting / ESD protection
        │
        ├──────────────────── GPIO 34  (ESP32 ADC1_CH6)
        │
       [C1]  100 nF          ← RF bypass (removes HF noise / VFO leakage)
        │
       [R2]  47 kΩ           ← lower leg of voltage divider
        │
       GND (shared with ESP32 GND)
```

**Voltage divider ratio:**  R2 / (R1 + R2) = 47k / 147k ≈ 0.32

| Pixie collector voltage | Voltage at GPIO 34 |
|---|---|
| 0 V  (no signal) | 0.0 V |
| 1 V  | 0.32 V |
| 2 V  | 0.64 V |
| 3 V  | 0.96 V |
| 4 V  | 1.28 V |
| 5 V  | 1.60 V  ← worst case, well within 3.3 V limit |

The maximum voltage at GPIO 34 is ≈ 1.6 V even if the Pixie rail is at 5 V,
giving a comfortable margin below the 3.3 V ADC limit.

> **Important:** Connect the ESP32 GND to the Pixie GND.  A floating ground
> reference will give noisy, meaningless ADC readings.

### Why GPIO 34?

- GPIO 34 is **input-only** on the ESP32 — it has no output driver that could
  accidentally inject current into the Pixie circuit.
- It is on **ADC1**, which works correctly whether or not Wi-Fi is active.
  (ADC2 is shared with the Wi-Fi radio and gives unreliable readings when
  Wi-Fi is enabled.)
- It has no internal pull-up or pull-down resistor, so it will not disturb the
  DC bias on Q1's collector.

Other suitable ADC1 pins: GPIO 32, 33, 35, 36, 39.  Avoid GPIO 36 and 39 if
you notice noise — they are the "sensor VP/VN" inputs and can pick up internal
chip noise on some boards.

---

## ESP32 ADC configuration (in firmware)

```cpp
#define SMETER_PIN  34

analogReadResolution(12);          // 12-bit: 0–4095
analogSetAttenuation(ADC_11db);    // full 0–3.3 V input range
```

With `ADC_11db` attenuation the full-scale input is 3.3 V (ADC count = 4095).
The voltage divider limits the actual input to ≈ 1.6 V max, so the effective
ADC range used is 0–1985 counts.

---

## Calibration

Two constants in `vfo.ino` control the S-meter scaling:

```cpp
#define SMETER_ADC_NOISE_FLOOR   80    // ADC count = S0 (no signal)
#define SMETER_ADC_S9          1100    // ADC count = S9
```

### How to calibrate

1. **Noise floor** — disconnect the antenna and note the ADC value printed on
   the Serial Monitor (`S-meter: ADC=xxx`).  Set `SMETER_ADC_NOISE_FLOOR` to
   that value (typically 50–150).

2. **S9 reference** — connect a signal generator or a known strong local
   station and adjust `SMETER_ADC_S9` until the bar reads S9 at that signal
   level.  Alternatively, use a second receiver with a calibrated S-meter as a
   reference.

3. Re-compile and upload after changing either constant.

---

## Display layout with S-meter

The S-meter occupies the strip between the separator line (y = 48) and the
bottom of the 64-pixel height OLED.  The band and step labels are pushed to the very
bottom row (y = 62), and the S-meter bar sits just above them.

```
┌────────────────────────────────┐
│ VFO                         Hz │
│                                │
│        7.020.000               │
│                                │
│────────────────────────────────│  ← separator (y=48)
│ [████████░░░░░░░░░░░░]   S5    │  ← S-meter bar + label (y=50–56)
│ Band: 40m          Step: 1 kHz │  ← band / step (y=62)
└────────────────────────────────┘
```

The bar is 100 pixels wide (full scale = S9+).  Each S-unit = 10 pixels.
The S-unit label (`S0`–`S9`, `S9+`) appears to the right of the bar.

---

## S-unit mapping

| S-unit | Meaning | Typical signal (HF) |
|---|---|---|
| S0 | No signal / noise floor | — |
| S1–S3 | Very weak | Barely audible |
| S4–S5 | Weak | Readable with difficulty |
| S6–S7 | Good | Comfortable copy |
| S8 | Strong | — |
| S9 | Very strong | Reference level |
| S9+ | Over S9 | Local / very strong station |

The IARU standard defines S9 as −73 dBm at the antenna terminal on HF.
Each S-unit below S9 is 6 dB weaker.  The Pixie's sensitivity is modest
(typically −100 to −110 dBm MDS), so the S-meter is best treated as a
relative signal-strength indicator rather than a calibrated instrument.

---

## Noise and interference tips

| Problem | Likely cause | Fix |
|---|---|---|
| ADC reads high with no antenna | VFO leakage into ADC pin | Increase C1 to 470 nF; add ferrite bead in series with R1 |
| Erratic readings | Shared GND impedance | Use a short, direct GND wire between Pixie GND and ESP32 GND |
| Bar never moves | Wrong tap point or open circuit | Check continuity from Q1 collector to GPIO 34 |
| Bar pegged at S9+ always | Voltage too high | Reduce R2 (e.g., 22 kΩ) to lower the divider output |
| Bar too sluggish | RC time constant too long | Reduce C1 to 10 nF |

---

## Bill of materials (S-meter interface only)

| Ref | Value | Package | Notes |
|---|---|---|---|
| R1 | 100 kΩ | 0805 or through-hole | Series protection |
| R2 | 47 kΩ  | 0805 or through-hole | Divider lower leg |
| C1 | 100 nF | 0805 or through-hole | RF bypass; ceramic |

Total cost: < $0.10 AUD in parts.
