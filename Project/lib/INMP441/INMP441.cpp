/**
 * @file INMP441.cpp
 * @brief Driver for INMP441 I2S MEMS microphone and SPL calculation.
 *
 * This file implements the INMP441 wrapper using the AudioTools I2SStream
 * API to read raw audio samples, compute RMS and convert to dBFS and dB SPL.
 * The implementation applies an exponential moving average (EMA) to smooth
 * SPL readings and exposes a `readSPL(float& spl_out)` method that returns
 * a new smoothed value at a fixed report rate.
 *
 * External libraries used:
 * - AudioTools (pschatzmann/arduino-audio-tools): I2S configuration and stream I/O
 * - <Arduino.h>: timing and basic types
 *
 * Notes for maintainers:
 * - Calibration constants (BASE_OFFSET_DB, USER_CAL_DB) are defined in the header
 *   and should be adjusted for accurate SPL readings using a known reference.
 */

#include "INMP441.h"
#include <math.h>

void INMP441::setPins(int pin_ws, int pin_bck, int pin_data) {
    _pin_ws = pin_ws;
    _pin_bck = pin_bck;
    _pin_data = pin_data;
}

void INMP441::setDefaultPins() {
    setPins(PIN_WS, PIN_BCK, PIN_DATA);
}

void INMP441::init() {
    setDefaultPins();
    begin();
}

void INMP441::begin(int pin_ws, int pin_bck, int pin_data) {
    setPins(pin_ws, pin_bck, pin_data);
    begin();
}

void INMP441::begin() {
    cfg = mic.defaultConfig(audio_tools::RX_MODE);
    cfg.sample_rate     = SAMPLE_RATE;
    cfg.channels        = CHANNELS;
    cfg.bits_per_sample = I2S_BITS;   // 32-bit words from I2S
    cfg.pin_ws          = _pin_ws;
    cfg.pin_bck         = _pin_bck;
    cfg.pin_data        = _pin_data;   // input data pin
    mic.begin(cfg);

    splEma = NAN;
    nextReport = 0;
}

float INMP441::computeSPLFromBuffer(int n) {
    // INMP441 outputs signed 24-bit data MSB-aligned in 32-bit words -> shift down by 8
    long double sumsq = 0.0L;
    for (int i = 0; i < n; ++i) {
        int32_t s = (buf[i] >> 8); // signed 24-bit
        sumsq += (long double)s * (long double)s;
    }
    const float rms = sqrtf((float)(sumsq / (long double)n));

    // dBFS for 24-bit full scale (FS = 2^23)
    const float FS24     = 8388608.0f;   // 2^23
    const float EPSILON_ = 1e-20f;       // avoid log(0); name avoids SDK EPS macro
    float dbfs = 20.0f * log10f(fmaxf(rms, EPSILON_) / FS24);
    if (dbfs > 0.f) dbfs = 0.f;

    // dB SPL = dBFS + offsets
    float spl = dbfs + BASE_OFFSET_DB + USER_CAL_DB;
    if (spl < 0.f)   spl = 0.f;
    if (spl > 120.f) spl = 120.f;
    return spl;
}

bool INMP441::readSPL(float& spl_out) {
    const int nbytes = mic.readBytes((uint8_t*)buf, sizeof(buf));
    if (nbytes <= 0) return false;
    const int n = nbytes / sizeof(buf[0]);
    if (n <= 0) return false;

    const float spl = computeSPLFromBuffer(n);
    splEma = isnan(splEma) ? spl : (EMA_ALPHA * splEma + (1.f - EMA_ALPHA) * spl);

    const uint32_t now = millis();
    if (now >= nextReport) {
        nextReport = now + (1000 / REPORT_HZ);
        spl_out = splEma;
        return true;
    }
    return false;
}
