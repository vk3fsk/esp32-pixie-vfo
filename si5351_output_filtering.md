# SI5351A Output Filtering — Reducing Harmonics for Transceiver Use

The SI5351A outputs a **square wave**, which by definition contains strong odd harmonics (3rd, 5th, 7th, …) at levels only 9–14 dB below the fundamental. In a receiver or transmitter this causes:

- Spurious responses at harmonic frequencies
- Interference to other services
- Potential regulatory non-compliance if used in a transmitter

The solution is a **low-pass or band-pass filter** between the SI5351A output and the rest of the circuit to suppress harmonics and produce a cleaner, more sine-like waveform.

---

## Why a Square Wave Has Harmonics

A square wave at frequency *f* is mathematically equivalent to:

```
V(t) = sin(2πft) + (1/3)sin(6πft) + (1/5)sin(10πft) + (1/7)sin(14πft) + …
```

The 3rd harmonic is only **−9.5 dB** below the fundamental — far too strong for clean VFO use. A good filter should push all harmonics down to at least **−40 dBc** (40 dB below the carrier).

---

## Option 1: Low-Pass Filter (LPF) — Simplest Approach

A **Chebyshev or Butterworth low-pass filter** with a cutoff just above the highest operating frequency will attenuate all harmonics.

### Single-Band Fixed LPF

For a VFO covering a narrow band (e.g., 40m only), a simple 5-element LC low-pass filter works well:

```
SI5351A CLK0                                        Output
    │                                                  │
   [L1]──[L2]──[L3]
    │      │      │
   [C1]  [C2]  [C3]
    │      │      │
   GND    GND   GND
```

**Example: 7 MHz (40m) 5-element Chebyshev LPF, 50Ω, −0.5 dB ripple**

| Component | Value |
|---|---|
| L1, L3 | 1.8 µH |
| L2 | 3.3 µH |
| C1, C3 | 100 pF |
| C2 | 180 pF |

This will give > 40 dB attenuation at 21 MHz (3rd harmonic of 7 MHz).

### Switched LPF Bank (for wide HF coverage)

For a VFO covering 1–30 MHz, a single LPF cannot cover the whole range while still rejecting harmonics. The standard solution is a **bank of switched LPFs**, one per band or band group:

| Filter | Covers | Cutoff |
|---|---|---|
| LPF-1 | 1–2 MHz | 2.5 MHz |
| LPF-2 | 3–5 MHz | 6 MHz |
| LPF-3 | 7–8 MHz | 10 MHz |
| LPF-4 | 10–15 MHz | 18 MHz |
| LPF-5 | 18–30 MHz | 35 MHz |

Switching can be done with **PIN diodes**, **relay switches**, or **CMOS analog switches** (e.g., 74HC4066, FST3253) controlled by the ESP32.

---

## Option 2: Band-Pass Filter (BPF) — Best Harmonic Rejection

A **band-pass filter** centred on the operating frequency gives the best harmonic suppression because it rejects both harmonics *above* and spurious signals *below* the fundamental.

### Simple Parallel-Tuned BPF

```
SI5351A CLK0 ──[C_coupling]──┬──[C_coupling]── Output
                              │
                             [L]
                              │
                             [C_tune]
                              │
                             GND
```

A double-tuned BPF (two coupled resonators) can achieve > 60 dBc harmonic rejection but requires tuning for each frequency — practical only for fixed-frequency or narrow-band use.

---

## Option 3: Diplexer Termination (Often Overlooked)

The SI5351A output impedance is low (~50Ω or less) but varies with frequency. Driving a reactive load (filter input) can cause reflections that degrade phase noise.

A **diplexer** presents a constant 50Ω impedance to the SI5351A at all frequencies:

```
SI5351A CLK0 ──┬── [LPF] ──── Output (passes fundamental)
               │
               └── [HPF] ──── 50Ω termination resistor (absorbs harmonics)
```

This is used in high-performance designs (e.g., QRP Labs QCX) and simultaneously:
1. Filters harmonics
2. Keeps the SI5351A properly terminated
3. Improves phase noise

---

## Option 4: Amplitude Limiting + RC Filter (Quick & Dirty)

For bench use or low-power receive-only applications, a very simple approach:

1. Pass the square wave through a **series resistor** (e.g., 100–470Ω) to limit drive
2. Add a **small capacitor to ground** (e.g., 100–470 pF) to form an RC low-pass

```
SI5351A CLK0 ──[100Ω]──┬── Output
                        │
                      [220pF]
                        │
                       GND
```

This rounds the square wave edges and reduces high-frequency harmonic energy. It is **not** suitable for transmitter use — harmonic rejection is only ~20 dBc — but it's adequate for a receive-only VFO driving a mixer.

---

## Option 5: Transformer + Tuned Circuit

Winding a **toroidal transformer** with a parallel-tuned secondary is a classic amateur radio technique:

```
SI5351A CLK0 ──[primary winding]──[secondary winding]──┬── Output
                                                        │
                                                       [C]
                                                        │
                                                       GND
```

The tuned secondary resonates at the desired frequency, presenting high impedance to harmonics and naturally producing a near-sine output. Common core materials:

| Core | Frequency Range |
|---|---|
| T50-2 (red) | 2–30 MHz |
| T50-6 (yellow) | 10–40 MHz |
| T50-10 (black) | 1–10 MHz |

---

## Recommended Approach for the VFO Project

For a **1–30 MHz HF VFO** used in a transceiver, the recommended approach is:

### Receive-only (mixer LO input)
→ **Option 4 (RC filter)** or a simple **3-element LPF** per band group. The mixer's port isolation provides additional harmonic rejection.

### Transmitter / QRP transceiver
→ **Switched LPF bank (Option 1)** with 5–7 filters covering the HF bands, controlled by the ESP32 via GPIO pins and a relay or analog switch IC. This is the approach used in virtually all commercial and kit QRP transceivers (e.g., uBITX, QCX, Elecraft KX2).

### High-performance / low phase noise
→ **Diplexer (Option 3)** followed by a switched LPF bank.

---

## Practical LPF Design Resources

- **W3NQN filter tables** — widely used 5/7-element Chebyshev LPF designs for HF bands
- **AADE Filter Design** (free Windows software) — designs LC filters from specifications
- **QRP Labs LPF kit** — ready-made switched LPF board designed for SI5351A-based rigs
- **Elsie** (free filter design software by Tonne Software)

---

## SI5351A Output Drive Level

Before filtering, note that the SI5351A output drive current is software-configurable:

| Setting | Current | Output Level |
|---|---|---|
| `SI5351_DRIVE_2MA` | 2 mA | ~3 dBm into 50Ω |
| `SI5351_DRIVE_4MA` | 4 mA | ~9 dBm into 50Ω |
| `SI5351_DRIVE_6MA` | 6 mA | ~12 dBm into 50Ω |
| `SI5351_DRIVE_8MA` | 8 mA | ~14 dBm into 50Ω |

Lower drive levels reduce harmonic content slightly and are easier to filter. In `vfo.ino`, add this after `si5351.init()`:

```cpp
si5351.drive_strength(SI5351_CLK0, SI5351_DRIVE_2MA);
```

Use the minimum drive level that gives adequate signal at your mixer or amplifier input.
