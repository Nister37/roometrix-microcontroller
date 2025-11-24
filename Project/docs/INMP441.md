# INMP441 — Sound Pressure Level (SPL) measurement library

Documentation for the INMP441 library for ESP32 (uses I2S via the audio-tools library).

## Brief overview

This library provides a simple interface for reading audio from an INMP441 MEMS microphone connected to an ESP32 using the I2S peripheral. The library reads 24-bit samples (MSB in a 32-bit word), computes RMS, converts to dBFS and then to an approximate dB SPL value (with a user calibration offset). It also applies exponential moving average (EMA) smoothing and reports samples at a fixed rate.

> Note: This document describes the library as implemented in `lib/INMP441`. Do not change library sources or the main program unless you know what you are doing.

## Requirements

- Platform: ESP32 (Arduino framework)
- Dependencies: `audio-tools` library (pschatzmann/arduino-audio-tools) — already required by the project

## Connections (default pins)

Default macros define the I2S pins used by the microphone:

- PIN_WS (LRCL / WS): 25
- PIN_BCK (BCLK / SCK): 26
- PIN_DATA (DOUT / SD): 33

If your wiring uses different pins, update the macros in `lib/INMP441/INMP441.h` before building.

## Configuration — macros in the header

The library uses several configuration macros (defined in `INMP441.h`):

- SAMPLE_RATE — sampling frequency (default 48000)
- I2S_BITS — bits per I2S word (default 32; INMP441 provides 24-bit MSB-aligned data in 32-bit words)
- CHANNELS — number of channels (1 = mono)
- BUFFER_SAMPLES — number of samples per read buffer (default 256)
- BASE_OFFSET_DB — baseline offset for converting dBFS -> dB SPL (default approx. 120.0f; module-dependent)
- USER_CAL_DB — user calibration offset (default approx. -12.5f; adjust to taste)
- EMA_ALPHA — EMA smoothing factor (0..1; higher = smoother)
- REPORT_HZ — target report frequency (default 30 Hz)

## Public API

Provided class and methods:

- INMP441::begin()
  - Initializes the audio-tools I2S configuration and starts the microphone input.
  - Uses the macros listed above.
  - Should be called from `setup()`.

- INMP441::readSPL(float &spl_out)
  - Reads one buffer from I2S and updates the internal EMA SPL value.
  - Returns `true` when a value should be reported according to `REPORT_HZ` (approx. REPORT_HZ times per second).
  - When it returns `true`, `spl_out` contains the current smoothed SPL (in dB SPL).
  - When it returns `false`, `spl_out` is not modified.

## Example usage

Typical usage in an Arduino sketch for ESP32:

```cpp
#include "INMP441.h"

INMP441 mic; // default constructor

void setup() {
  Serial.begin(115200);
  mic.begin();
}

void loop() {
  float spl;
  if (mic.readSPL(spl)) {
    Serial.printf("SPL: %.2f dB\n", spl);
  }
  // other tasks...
}
```

> Note: Your project may instantiate the class differently (for example using a parameterized constructor). If `main.cpp` expects a constructor signature that is not implemented in the library, the build will fail with "undefined reference" linker errors. Either adapt `main.cpp` to the available API above or add the missing constructor(s) to the library.

## Calibration

`BASE_OFFSET_DB` and `USER_CAL_DB` are applied to convert dBFS to approximate dB SPL. Defaults are approximate and depend on the physical microphone module and environment.

To calibrate:
1. Use a good quality sound source measurement device (simple app on smartphone will work).
2. Read the reported SPL from the device.
3. Adjust `USER_CAL_DB` by the difference between the known SPL and the reported value.

Example: if a 94 dB SPL source reads ~81.5 dB, set `USER_CAL_DB += (94.0 - 81.5) ≈ +12.5`.

## How SPL is computed (brief)

1. Read a buffer of 32-bit words where the microphone provides signed 24-bit MSB-aligned samples. The library shifts each word right by 8 bits to obtain the signed 24-bit sample: `s = (buf[i] >> 8)`.
2. Compute the RMS of the samples (root of mean square).
3. Convert RMS to dBFS using full-scale for 24-bit data (FS = 2^23).
4. Apply `BASE_OFFSET_DB` and `USER_CAL_DB` to convert dBFS to an approximate dB SPL.
5. Clamp the result to [0, 120] dB and smooth with EMA (controlled by `EMA_ALPHA`).

## Common issues and troubleshooting

- Linker errors such as "undefined reference to INMP441::<symbol>" mean the code expects functions or constructors that are not implemented. Check that:
  - `INMP441.cpp` is present and compiled (PlatformIO should include `lib/INMP441`).
  - `INMP441.h` declarations match definitions in `INMP441.cpp`. If `main.cpp` uses an absent constructor, either change `main.cpp` or add the constructor implementation to the library.

- No readings / always zero: verify I2S wiring, microphone power, and I2S settings (`SAMPLE_RATE`, `I2S_BITS`). Also ensure the microphone module is compatible with the configured I2S mode.

- Noisy or unstable values: tweak `EMA_ALPHA` (lower values respond faster), adjust `BUFFER_SAMPLES`, or change `REPORT_HZ` to affect averaging and measurement bandwidth.

## Next steps and possible improvements

- Expose constructors that accept pin parameters to allow runtime pin selection.
- Provide API to return raw RMS or dBFS values in addition to dB SPL.
- Save calibration to non-volatile memory (Preferences) so calibration persists across reboots.

## Source files

- `lib/INMP441/INMP441.h` — declarations and configuration macros
- `lib/INMP441/INMP441.cpp` — method implementations

---

## Glossary

### MEMS
**Micro-Electro-Mechanical Systems** — miniaturized mechanical and electromechanical devices constructed using microfabrication techniques. The INMP441 uses a MEMS microphone, which contains a tiny diaphragm and capacitive sensing elements etched onto a silicon chip. MEMS microphones are compact, power-efficient, and provide consistent performance compared to traditional electret microphones.

### I2S
**Inter-IC Sound** (also written as I²S) — a serial bus interface standard for connecting digital audio devices. Originally developed by Philips (now NXP), I2S transmits audio data between devices like microphones, DACs, ADCs, and processors using three main signals:
- **WS (Word Select)**: Left/Right channel indicator (also called LRCL)
- **BCK (Bit Clock)**: Serial clock for data bits (also called BCLK or SCK)
- **DATA**: Serial data line (SD or DOUT)

The INMP441 outputs 24-bit audio samples via I2S, which the ESP32 reads using its hardware I2S peripheral.

### RMS
**Root Mean Square** — a statistical measure of the magnitude of a varying signal. For audio, RMS represents the effective amplitude of the sound wave:
```
RMS = sqrt( (s₁² + s₂² + ... + sₙ²) / n )
```
where s₁, s₂, ... sₙ are individual sample values. RMS is used instead of simple averaging because audio signals alternate between positive and negative values (which would average to zero). RMS provides a measure of the signal's "power" or intensity.

### dBFS
**Decibels relative to Full Scale** — a unit of measurement for digital audio levels where 0 dBFS is the maximum possible digital value (full scale). All other values are negative:
- **0 dBFS**: Maximum digital level (clipping point)
- **-6 dBFS**: Half the maximum amplitude
- **-∞ dBFS**: Complete silence (zero signal)

Formula: `dBFS = 20 × log₁₀(RMS / FS)`, where FS is the full-scale value (2²³ for 24-bit audio).

### EMA
**Exponential Moving Average** — a type of moving average that gives more weight to recent values while still considering historical data. Formula:
```
EMA(t) = α × current_value + (1 - α) × EMA(t-1)
```
where α (alpha) is the smoothing factor (0 to 1):
- **Higher α** (closer to 1): More responsive, less smoothing
- **Lower α** (closer to 0): More smoothing, slower response

The library uses EMA to smooth SPL readings and reduce noise/fluctuations.

### PIN_WS
**Pin Word Select** — the I2S Word Select (WS) signal pin, also called **LRCL** (Left/Right Clock). This signal indicates which audio channel is being transmitted:
- **WS = LOW**: Left channel data
- **WS = HIGH**: Right channel data

For mono microphones like the INMP441, the microphone is configured to output data on one channel (typically when WS = LOW or HIGH, depending on the L/R pin connection). Default pin: **GPIO 25** on ESP32.

### PIN_BCK
**Pin Bit Clock** — the I2S Bit Clock (BCK) signal pin, also called **BCLK** or **SCK** (Serial Clock). This clock signal synchronizes the transmission of individual data bits. The BCK frequency is:
```
BCK frequency = Sample Rate × Bits per Sample × Channels
```
For example: 48000 Hz × 32 bits × 1 channel = 1.536 MHz. Default pin: **GPIO 26** on ESP32.

### PIN_DATA
**Pin Data** — the I2S serial data signal pin, also called **SD** (Serial Data) or **DOUT** (Data Out). This line carries the actual audio sample data serially, synchronized with BCK. For the INMP441, this outputs 24-bit samples MSB-aligned in 32-bit words. Default pin: **GPIO 33** on ESP32.

---

If you want, I can add an example sketch in `examples/` or extend the calibration section with an automated calibration routine — tell me which you prefer.
