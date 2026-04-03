/*
 * vfo.ino
 *
 * Simple VFO (Variable Frequency Oscillator) using an ESP32, SI5351A clock
 * generator, SH1106 1.3" OLED display, and a rotary encoder with push-button.
 *
 * Features:
 *   - Band selection   : Australian amateur HF bands (set BAND define below)
 *   - Default frequency: CW calling frequency for the selected band
 *   - Step sizes       : 10 Hz, 100 Hz, 1 kHz, 10 kHz (cycle with button)
 *   - Single output    : SI5351A CLK0
 *   - Display          : Frequency (large) + step size label on SH1106 OLED
 *   - S-meter          : Reads AGC/detector voltage from Pixie via ESP32 ADC
 *                        Displayed as a bar graph + S-unit label (S1–S9, S9+)
 *
 * Hardware connections:
 *   I2C (shared by OLED and SI5351A):
 *     SDA  → GPIO 21
 *     SCL  → GPIO 22
 *
 *   Rotary Encoder:
 *     CLK  → GPIO 18
 *     DT   → GPIO 19
 *     SW   → GPIO  5
 *     GND  → GND
 *     VCC  → 3.3 V
 *
 *   S-meter (Pixie AGC/detector tap):
 *     Pixie detector tap → 100 kΩ series resistor → GPIO 34
 *     GPIO 34            → 100 nF capacitor        → GND  (RF bypass)
 *     GPIO 34 is input-only; no internal pull-up available.
 *     See smeter.md for full circuit details.
 *
 * Required Libraries (Arduino IDE Library Manager):
 *   - Etherkit SI5351  by Jason Milldrum  (search "si5351")
 *   - U8g2             by oliver          (search "u8g2")
 *
 * SI5351A I2C address : 0x60 (default)
 * SH1106  I2C address : 0x3C (most common) — change U8G2 constructor if 0x3D
 */

#include <Arduino.h>
#include <Wire.h>
#include <si5351.h>       // Etherkit SI5351 library
#include <U8g2lib.h>      // U8g2 OLED library

// ---------------------------------------------------------------------------
// Pin definitions
// ---------------------------------------------------------------------------
#define ENC_CLK   18
#define ENC_DT    19
#define ENC_SW     5

// S-meter ADC input — GPIO 34 is input-only (no pull-up), ideal for ADC use.
// ADC1 channel 6.  Do NOT use GPIO 36/39 if Wi-Fi is active (ADC2 conflict).
#define SMETER_PIN  34

// ---------------------------------------------------------------------------
// SI5351_DISABLE
//   Uncomment the line below to build without the SI5351A connected.
//   All SI5351 calls are compiled out; the VFO controls, display, and S-meter
//   continue to work normally so the UI can be tested on the bench without
//   the clock generator board present.
// ---------------------------------------------------------------------------
// #define SI5351_DISABLE

// ---------------------------------------------------------------------------
// Australian Amateur Band Selection
//   Set BAND to one of the band defines below to select the operating band.
//   FREQ_MIN, FREQ_MAX, and FREQ_DEFAULT (CW calling frequency) are set
//   automatically based on the selected band.
// ---------------------------------------------------------------------------
#define BAND  BAND_40M   // <-- change this to select your band

// Convert BAND integer to a display string, e.g. BAND=40 → "Band: 40m"
#define STRINGIFY(x) #x
#define TOSTRING(x)  STRINGIFY(x)
#define BAND_LABEL   "Band: " TOSTRING(BAND) "m"

#define BAND_160M  160
#define BAND_80M    80
#define BAND_40M    40
#define BAND_20M    20
#define BAND_17M    17
#define BAND_15M    15
#define BAND_12M    12
#define BAND_10M    10

#if   BAND == BAND_160M
  #define FREQ_MIN      1800000ULL   //  1.800 MHz
  #define FREQ_MAX      1875000ULL   //  1.875 MHz
  #define FREQ_DEFAULT  1820000ULL   //  1.820 MHz (CW calling)
#elif BAND == BAND_80M
  #define FREQ_MIN      3500000ULL   //  3.500 MHz
  #define FREQ_MAX      3800000ULL   //  3.800 MHz
  #define FREQ_DEFAULT  3500000ULL   //  3.500 MHz (CW calling)
#elif BAND == BAND_40M
  #define FREQ_MIN      7000000ULL   //  7.000 MHz
  #define FREQ_MAX      7300000ULL   //  7.300 MHz
  #define FREQ_DEFAULT  7020000ULL   //  7.020 MHz (CW calling)
#elif BAND == BAND_20M
  #define FREQ_MIN     14000000ULL   // 14.000 MHz
  #define FREQ_MAX     14350000ULL   // 14.350 MHz
  #define FREQ_DEFAULT 14025000ULL   // 14.025 MHz (CW calling)
#elif BAND == BAND_17M
  #define FREQ_MIN     18068000ULL   // 18.068 MHz
  #define FREQ_MAX     18168000ULL   // 18.168 MHz
  #define FREQ_DEFAULT 18085000ULL   // 18.085 MHz (CW calling)
#elif BAND == BAND_15M
  #define FREQ_MIN     21000000ULL   // 21.000 MHz
  #define FREQ_MAX     21450000ULL   // 21.450 MHz
  #define FREQ_DEFAULT 21025000ULL   // 21.025 MHz (CW calling)
#elif BAND == BAND_12M
  #define FREQ_MIN     24890000ULL   // 24.890 MHz
  #define FREQ_MAX     24990000ULL   // 24.990 MHz
  #define FREQ_DEFAULT 24905000ULL   // 24.905 MHz (CW calling)
#elif BAND == BAND_10M
  #define FREQ_MIN     28000000ULL   // 28.000 MHz
  #define FREQ_MAX     29700000ULL   // 29.700 MHz
  #define FREQ_DEFAULT 28025000ULL   // 28.025 MHz (CW calling)
#else
  #error "Unknown BAND — please set BAND to one of: BAND_160M, BAND_80M, BAND_40M, BAND_20M, BAND_17M, BAND_15M, BAND_12M, BAND_10M"
#endif

// ---------------------------------------------------------------------------
// Step sizes (Hz) and labels
// ---------------------------------------------------------------------------
const uint32_t STEP_VALUES[] = { 10, 100, 1000, 10000 };
const char*    STEP_LABELS[] = { "10 Hz", "100 Hz", "1 kHz", "10 kHz" };
#define NUM_STEPS  4

// ---------------------------------------------------------------------------
// S-meter configuration
// ---------------------------------------------------------------------------

// How often to sample the ADC (milliseconds).
// 100 ms gives a smooth update without hammering the ADC.
#define SMETER_INTERVAL_MS   100

// Number of ADC samples averaged per reading (oversampling reduces noise).
#define SMETER_OVERSAMPLE    16

// ADC calibration — adjust these two values to match your Pixie's output range.
//
//   SMETER_ADC_NOISE_FLOOR : raw ADC count (0–4095) that corresponds to S0
//                            (no signal / noise floor).  Measure with antenna
//                            disconnected.  Typical: 50–150.
//
//   SMETER_ADC_S9          : raw ADC count that corresponds to S9 (strong
//                            signal).  Measure with a known S9 signal or
//                            adjust empirically.  Typical: 2000–3000.
//
// The ESP32 ADC is 12-bit (0–4095) with a 3.3 V reference.
// With the recommended voltage divider the Pixie detector output is scaled
// to 0–1.0 V, which maps to roughly ADC counts 0–1241.
// Adjust SMETER_ADC_S9 downward if your signal peaks below 1 V.
#define SMETER_ADC_NOISE_FLOOR   80
#define SMETER_ADC_S9          1100

// S-meter bar graph geometry on the OLED (pixels)
#define SMETER_BAR_X       0    // left edge of bar
#define SMETER_BAR_Y      50    // top edge of bar (below separator line at y=48)
#define SMETER_BAR_W     100    // maximum bar width (pixels) = full scale
#define SMETER_BAR_H       6    // bar height (pixels)

// S-unit label position (right of bar)
#define SMETER_LABEL_X   104
#define SMETER_LABEL_Y    57

// ---------------------------------------------------------------------------
// S-meter state
// ---------------------------------------------------------------------------
uint32_t lastSmeterTime  = 0;
int      lastSmeterBars  = -1;   // -1 forces first draw
int      lastSmeterSunit = -1;

// ---------------------------------------------------------------------------
// SI5351A — Etherkit library
//   Frequencies are passed in units of 1/100 Hz (i.e., multiply Hz by 100)
// ---------------------------------------------------------------------------
Si5351 si5351;

// ---------------------------------------------------------------------------
// SH1106 OLED — U8g2
//   U8G2_SH1106_128X64_NONAME_F_HW_I2C uses full-frame buffer (F = full).
//   The last argument is the I2C address rotation; U8X8_PIN_NONE = default.
//   Change _F_ to _1_ or _2_ if RAM is tight (page-buffer modes).
// ---------------------------------------------------------------------------
U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, /* reset= */ U8X8_PIN_NONE);

// ---------------------------------------------------------------------------
// Encoder state — modified by ISR, read in loop()
// ---------------------------------------------------------------------------
volatile int32_t encoderDelta = 0;   // accumulated steps since last read
volatile uint8_t lastEncState = 0;   // previous CLK/DT state

// Button debounce
volatile bool    btnPressed   = false;
uint32_t         lastBtnTime  = 0;
#define BTN_DEBOUNCE_MS  50

// ---------------------------------------------------------------------------
// VFO state
// ---------------------------------------------------------------------------
uint64_t vfoFreq    = FREQ_DEFAULT;
uint8_t  stepIndex  = 2;             // default step = 1 kHz (index 2)

// Track last displayed values to avoid unnecessary redraws
uint64_t lastDisplayFreq  = 0;
uint8_t  lastDisplayStep  = 255;

// ---------------------------------------------------------------------------
// ISR — rotary encoder quadrature decoding
//   Called on any change of CLK or DT.
//   Standard Gray-code table lookup for reliable direction detection.
// ---------------------------------------------------------------------------
void IRAM_ATTR encoderISR() {
  static const int8_t encTable[16] = {
    0, -1,  1,  0,
    1,  0,  0, -1,
   -1,  0,  0,  1,
    0,  1, -1,  0
  };

  uint8_t clk = digitalRead(ENC_CLK);
  uint8_t dt  = digitalRead(ENC_DT);
  uint8_t newState = (clk << 1) | dt;
  uint8_t idx = (lastEncState << 2) | newState;
  encoderDelta += encTable[idx & 0x0F];
  lastEncState = newState;
}

// ---------------------------------------------------------------------------
// formatFrequency()
//   Formats a frequency in Hz as a dot-separated string, e.g.:
//     7100000  →  "7.100.000"
//   Buffer must be at least 14 chars.
// ---------------------------------------------------------------------------
void formatFrequency(uint64_t freq, char* buf) {
  uint32_t mhz  = (uint32_t)(freq / 1000000ULL);
  uint32_t khz  = (uint32_t)((freq % 1000000ULL) / 1000ULL);
  uint32_t hz   = (uint32_t)(freq % 1000ULL);

  if (mhz > 0) {
    sprintf(buf, "%lu.%03lu.%03lu", (unsigned long)mhz,
                                    (unsigned long)khz,
                                    (unsigned long)hz);
  } else {
    sprintf(buf, "%lu.%03lu", (unsigned long)khz, (unsigned long)hz);
  }
}

// ---------------------------------------------------------------------------
// readSmeter()
//   Oversamples the ADC on SMETER_PIN and returns the averaged 12-bit count.
// ---------------------------------------------------------------------------
int readSmeter() {
  uint32_t sum = 0;
  for (int i = 0; i < SMETER_OVERSAMPLE; i++) {
    sum += analogRead(SMETER_PIN);
  }
  return (int)(sum / SMETER_OVERSAMPLE);
}

// ---------------------------------------------------------------------------
// adcToSunit()
//   Maps a raw ADC count to an S-unit (0–10, where 10 = S9+20 dB).
//   The mapping is linear between SMETER_ADC_NOISE_FLOOR (S0) and
//   SMETER_ADC_S9 (S9), then continues above S9 up to S9+20 dB (index 10).
//
//   S-units 1–9 are spaced 6 dB apart; S9+10 dB and S9+20 dB are the two
//   extra steps above S9.  For a simple linear ADC mapping we treat each
//   S-unit as an equal fraction of the ADC range.
// ---------------------------------------------------------------------------
int adcToSunit(int adcVal) {
  if (adcVal <= SMETER_ADC_NOISE_FLOOR) return 0;

  // Scale 0–9 within the noise-floor → S9 range
  int range = SMETER_ADC_S9 - SMETER_ADC_NOISE_FLOOR;
  int above = adcVal - SMETER_ADC_NOISE_FLOOR;

  // Each S-unit = range/9 counts; allow two extra steps above S9
  int sunit = (above * 11) / range;   // 0–11 (11 = beyond S9+20)
  if (sunit > 10) sunit = 10;
  return sunit;
}

// ---------------------------------------------------------------------------
// sunitLabel()
//   Returns a short display string for the given S-unit index.
// ---------------------------------------------------------------------------
const char* sunitLabel(int sunit) {
  static const char* labels[] = {
    "S0", "S1", "S2", "S3", "S4",
    "S5", "S6", "S7", "S8", "S9", "S9+"
  };
  if (sunit < 0)  sunit = 0;
  if (sunit > 10) sunit = 10;
  return labels[sunit];
}

// ---------------------------------------------------------------------------
// updateDisplay()
//   Redraws the OLED only when frequency or step has changed.
//   The S-meter region is NOT redrawn here — updateSmeterDisplay() handles it
//   independently so the bar can update at its own rate.
// ---------------------------------------------------------------------------
void updateDisplay() {
  if (vfoFreq == lastDisplayFreq && stepIndex == lastDisplayStep) return;

  char freqBuf[16];
  formatFrequency(vfoFreq, freqBuf);

  u8g2.clearBuffer();

  // --- "VFO" label — top left, small font ---
  u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.drawStr(0, 10, "VFO");

  // --- Frequency — large font, centred vertically ---
  u8g2.setFont(u8g2_font_logisoso20_tf);   // ~20px tall, clean digits
  int16_t fw = u8g2.getStrWidth(freqBuf);
  int16_t fx = (128 - fw) / 2;
  if (fx < 0) fx = 0;
  u8g2.drawStr(fx, 42, freqBuf);

  // --- "Hz" unit label — right-aligned on same row as VFO label ---
  u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.drawStr(128 - u8g2.getStrWidth("Hz"), 10, "Hz");

  // --- Separator line ---
  u8g2.drawHLine(0, 48, 128);

  // --- Band label — bottom left ---
  u8g2.drawStr(0, 62, BAND_LABEL);

  // --- Step size label — bottom right ---
  char stepBuf[20];
  snprintf(stepBuf, sizeof(stepBuf), "Step: %s", STEP_LABELS[stepIndex]);
  u8g2.drawStr(128 - u8g2.getStrWidth(stepBuf), 62, stepBuf);

  // --- S-meter bar (redrawn with current cached value) ---
  // Draw the bar outline and fill using the last known S-unit value.
  // This keeps the S-meter visible after a frequency/step change triggers
  // a full buffer clear.
  if (lastSmeterSunit >= 0) {
    int bars = (lastSmeterSunit * SMETER_BAR_W) / 10;
    u8g2.drawFrame(SMETER_BAR_X, SMETER_BAR_Y, SMETER_BAR_W, SMETER_BAR_H);
    if (bars > 0) {
      u8g2.drawBox(SMETER_BAR_X, SMETER_BAR_Y, bars, SMETER_BAR_H);
    }
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.drawStr(SMETER_LABEL_X, SMETER_LABEL_Y, sunitLabel(lastSmeterSunit));
  }

  u8g2.sendBuffer();

  lastDisplayFreq = vfoFreq;
  lastDisplayStep = stepIndex;

  // Force S-meter to redraw on next tick (buffer was cleared)
  lastSmeterBars  = -1;
  lastSmeterSunit = -1;
}

// ---------------------------------------------------------------------------
// updateSmeterDisplay()
//   Called periodically from loop().  Reads the ADC, converts to S-units,
//   and updates only the S-meter region of the OLED buffer.
//   Uses u8g2's partial-update capability: we modify the buffer directly and
//   call sendBuffer() — the SH1106 driver always sends the full buffer, but
//   this is fast enough at 100 ms intervals.
// ---------------------------------------------------------------------------
void updateSmeterDisplay() {
  uint32_t now = millis();
  if (now - lastSmeterTime < SMETER_INTERVAL_MS) return;
  lastSmeterTime = now;

  int adcVal = readSmeter();
  int sunit  = adcToSunit(adcVal);
  int bars   = (sunit * SMETER_BAR_W) / 10;

  // Only redraw if the value has changed
  if (bars == lastSmeterBars && sunit == lastSmeterSunit) return;

  // Erase the S-meter region in the buffer (fill with background colour = 0)
  u8g2.setDrawColor(0);
  u8g2.drawBox(SMETER_BAR_X, SMETER_BAR_Y,
               128, 64 - SMETER_BAR_Y);   // clear from bar to bottom-right
  u8g2.setDrawColor(1);

  // Redraw band label and step label (they share the bottom strip)
  u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.drawStr(0, 62, BAND_LABEL);
  char stepBuf[20];
  snprintf(stepBuf, sizeof(stepBuf), "Step: %s", STEP_LABELS[stepIndex]);
  u8g2.drawStr(128 - u8g2.getStrWidth(stepBuf), 62, stepBuf);

  // Draw bar outline
  u8g2.drawFrame(SMETER_BAR_X, SMETER_BAR_Y, SMETER_BAR_W, SMETER_BAR_H);

  // Fill bar proportional to S-unit
  if (bars > 0) {
    u8g2.drawBox(SMETER_BAR_X, SMETER_BAR_Y, bars, SMETER_BAR_H);
  }

  // S-unit text label to the right of the bar
  u8g2.drawStr(SMETER_LABEL_X, SMETER_LABEL_Y, sunitLabel(sunit));

  u8g2.sendBuffer();

  lastSmeterBars  = bars;
  lastSmeterSunit = sunit;

  Serial.printf("S-meter: ADC=%d  S-unit=%s\n", adcVal, sunitLabel(sunit));
}

// ---------------------------------------------------------------------------
// updateSI5351()
//   Sends the current frequency to the SI5351A CLK0 output.
//   The Etherkit library expects frequency in units of 1/100 Hz.
//   Compiled out entirely when SI5351_DISABLE is defined.
// ---------------------------------------------------------------------------
void updateSI5351() {
#ifndef SI5351_DISABLE
  si5351.set_freq(vfoFreq * 100ULL, SI5351_CLK0);
#endif
}

// ---------------------------------------------------------------------------
// setup()
// ---------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  Serial.println("ESP32 VFO starting...");

  // --- Encoder pins — input with internal pull-up ---
  pinMode(ENC_CLK, INPUT_PULLUP);
  pinMode(ENC_DT,  INPUT_PULLUP);
  pinMode(ENC_SW,  INPUT_PULLUP);

  // --- S-meter ADC pin — input only, no pull-up ---
  pinMode(SMETER_PIN, INPUT);
  // Configure ADC: 12-bit resolution, 11 dB attenuation (0–3.3 V range)
  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);   // full 3.3 V range

  // Seed initial encoder state
  lastEncState = (digitalRead(ENC_CLK) << 1) | digitalRead(ENC_DT);

  // Attach encoder interrupts (trigger on any edge)
  attachInterrupt(digitalPinToInterrupt(ENC_CLK), encoderISR, CHANGE);
  attachInterrupt(digitalPinToInterrupt(ENC_DT),  encoderISR, CHANGE);

  // --- I2C ---
  Wire.begin(21, 22);   // SDA=21, SCL=22

  // --- OLED ---
  u8g2.begin();
  u8g2.setContrast(200);

  // Splash screen
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_logisoso20_tf);
  #ifndef SI5351_DISABLE
    // We want the splash to show we are in test mode
    int16_t sw = u8g2.getStrWidth("VFO (TEST)");
    u8g2.drawStr((128 - sw) / 2, 38, "VFO (TEST)");
  #else
    int16_t sw = u8g2.getStrWidth("VFO");
    u8g2.drawStr((128 - sw) / 2, 38, "VFO");
  #endif

  u8g2.setFont(u8g2_font_6x10_tf);
  sw = u8g2.getStrWidth("ESP32 + SI5351A");
  u8g2.drawStr((128 - sw) / 2, 56, "ESP32 + SI5351A");
  u8g2.sendBuffer();
  delay(1500);

  // --- SI5351A ---
#ifdef SI5351_DISABLE
  Serial.println("SI5351_DISABLE defined — SI5351A skipped (bench/UI test mode).");
#else
  bool si_ok = si5351.init(SI5351_CRYSTAL_LOAD_8PF, 0, 0);
  if (!si_ok) {
    Serial.println("SI5351 init failed — check wiring!");
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.drawStr(0, 20, "SI5351 ERROR");
    u8g2.drawStr(0, 34, "Check wiring");
    u8g2.sendBuffer();
    while (true) delay(1000);   // halt
  }

  // Drive CLK0, disable CLK1 and CLK2
  si5351.output_enable(SI5351_CLK0, 1);
  si5351.output_enable(SI5351_CLK1, 0);
  si5351.output_enable(SI5351_CLK2, 0);

  // Set initial frequency
  updateSI5351();
#endif

  Serial.printf("VFO ready. Frequency: %llu Hz, Step: %s\n",
                vfoFreq, STEP_LABELS[stepIndex]);

  // Draw initial display
  updateDisplay();
}

// ---------------------------------------------------------------------------
// loop()
// ---------------------------------------------------------------------------
void loop() {
  bool changed = false;

  // --- Read encoder delta (atomic copy) ---
  int32_t delta = 0;
  noInterrupts();
  delta = encoderDelta;
  encoderDelta = 0;
  interrupts();

  if (delta != 0) {
    // Each full detent on most encoders = 4 raw steps; adjust if needed.
    // Divide by 4 for encoders with 4 pulses per detent, or use delta directly
    // for encoders with 1 pulse per detent.
    int32_t steps = delta / 4;
    if (steps == 0 && delta != 0) steps = (delta > 0) ? 1 : -1;

    int64_t newFreq = (int64_t)vfoFreq + (int64_t)steps * (int64_t)STEP_VALUES[stepIndex];

    // Clamp to valid range
    if (newFreq < (int64_t)FREQ_MIN) newFreq = (int64_t)FREQ_MIN;
    if (newFreq > (int64_t)FREQ_MAX) newFreq = (int64_t)FREQ_MAX;

    vfoFreq = (uint64_t)newFreq;
    changed = true;

    Serial.printf("Freq: %llu Hz\n", vfoFreq);
  }

  // --- Button: cycle step size ---
  if (digitalRead(ENC_SW) == LOW) {
    uint32_t now = millis();
    if (!btnPressed && (now - lastBtnTime) > BTN_DEBOUNCE_MS) {
      btnPressed  = true;
      lastBtnTime = now;
      stepIndex   = (stepIndex + 1) % NUM_STEPS;
      changed     = true;
      Serial.printf("Step: %s\n", STEP_LABELS[stepIndex]);
    }
  } else {
    btnPressed = false;
  }

  // --- Update hardware and display if anything changed ---
  if (changed) {
    updateSI5351();
    updateDisplay();
  }

  // --- S-meter — update independently of VFO changes ---
  updateSmeterDisplay();

  delay(5);   // small yield; encoder ISR handles timing-critical work
}
