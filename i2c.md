# I²C — How SDA/SCL Works

**I²C** (Inter-Integrated Circuit, pronounced "I-squared-C") is a two-wire serial communication protocol invented by Philips. The two wires are:

| Signal | Full Name | Purpose |
|---|---|---|
| **SDA** | Serial Data | Carries the actual data bits |
| **SCL** | Serial Clock | Synchronises when each bit is read |

---

## The Core Concept: Master & Slave

I²C is a **master/slave** bus:
- The **master** (your ESP32) initiates all communication and drives the clock (SCL)
- The **slaves** (SI5351A, SH1106 OLED) only respond when addressed
- Multiple slaves can share the exact same two wires simultaneously — each slave has a unique **7-bit address** (e.g., SI5351A = `0x60`, SH1106 = `0x3C`)

---

## How a Transaction Works

Every I²C message follows this sequence:

```
Master sends:  START → [7-bit address] + [R/W bit] → data bytes → STOP
```

1. **START condition** — Master pulls SDA low while SCL is high (a special signal)
2. **Address** — Master sends the 7-bit address of the target slave + 1 bit indicating Read or Write
3. **ACK** — The addressed slave pulls SDA low to acknowledge ("I'm here")
4. **Data** — Bytes are transferred, each followed by an ACK from the receiver
5. **STOP condition** — Master releases SDA high while SCL is high

All other slaves on the bus see the address but ignore the transaction because it's not their address.

---

## The Open-Drain Bus & Pull-Up Resistors

This is the most important wiring concept. Both SDA and SCL are **open-drain** lines:

- Any device can pull a line **LOW** (to GND) by activating a transistor
- **No device actively drives the line HIGH** — instead, **pull-up resistors** connected to VCC passively pull the line high when nobody is pulling it low

```
VCC (3.3V)
  │
 [4.7kΩ]  ← pull-up resistor (one per line)
  │
──┴──────────────────────────── SDA bus
  │         │         │
[ESP32]  [SI5351A]  [SH1106]
(master)  (slave)   (slave)
```

**Why this matters for wiring:**
- You **must** have pull-up resistors on both SDA and SCL — without them, the lines can never go high and communication fails
- Typical values: **4.7 kΩ** for 100 kHz (standard mode), **2.2 kΩ** for 400 kHz (fast mode)
- Many breakout boards (including most SI5351A and OLED modules) **include on-board pull-ups**, so you often don't need to add your own — but having two sets in parallel is fine (it just lowers the effective resistance slightly)

---

## Wiring Multiple Devices (as in the VFO project)

Because I²C is a **shared bus**, all devices connect to the **same two wires**:

```
ESP32                SI5351A              SH1106 OLED
─────                ───────              ───────────
GPIO 21 (SDA) ───────── SDA ─────────────── SDA
GPIO 22 (SCL) ───────── SCL ─────────────── SCL
3.3V ─────────────────── VCC ─────────────── VCC
GND ──────────────────── GND ─────────────── GND
```

There is no chip-select line like SPI — the address in each message handles device selection automatically.

---

## I²C vs SPI — Quick Comparison

| | I²C (SDA/SCL) | SPI (MOSI/MISO/SCK/CS) |
|---|---|---|
| Wires | 2 (shared) | 4+ (1 CS per device) |
| Speed | 100 kHz – 1 MHz | 1 MHz – 50+ MHz |
| Devices on bus | Many (limited by addresses) | Many (one CS pin each) |
| Complexity | Address-based, simpler wiring | Faster, but more pins |

---

## Common Gotchas

1. **Address conflicts** — If two devices share the same address, they'll both respond and corrupt each other's data. Check datasheets carefully. Some modules have solder jumpers to change the address.
2. **Missing pull-ups** — The most common reason I²C "doesn't work". Check if your breakout boards include them.
3. **Bus capacitance** — Long wires or many devices increase capacitance, which slows rise times. Keep I²C wires short (< 30 cm is ideal).
4. **Voltage levels** — I²C devices must operate at the same voltage. The ESP32 is 3.3 V; most modern OLED and SI5351A breakouts are 3.3 V compatible. Mixing 5 V devices with a 3.3 V ESP32 requires a level shifter.

---

## In the VFO Project

The ESP32 is the single master, and both the SI5351A and SH1106 are slaves on the same SDA/SCL bus — a textbook I²C multi-device setup. Both devices are addressed independently within the same two-wire connection:

| Device | I²C Address |
|---|---|
| SI5351A clock generator | `0x60` |
| SH1106 OLED display | `0x3C` (most common) or `0x3D` |
