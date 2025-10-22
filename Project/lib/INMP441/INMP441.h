#pragma once
#include <Arduino.h>
#include "AudioTools.h"   // pschatzmann/arduino-audio-tools

// ===== Configuration (macros) =====
#define PIN_WS           25    // LRCL / WS
#define PIN_BCK          26    // BCLK / SCK
#define PIN_DATA         33    // DOUT / SD

#define SAMPLE_RATE      48000 // 44.1k also fine; 48k is often very stable
#define I2S_BITS         32    // read 32-bit words (24-bit audio is MSB-aligned)
#define CHANNELS         1     // mono (L/R tied to GND => left channel)
#define BUFFER_SAMPLES   256   // block size (int32 samples)

#define BASE_OFFSET_DB   120.0f  // ~INMP441: 94 dB SPL ≈ −26 dBFS
#define USER_CAL_DB      (-12.5f) // adjust after calibration (negative = reduce)

#define EMA_ALPHA        0.85f  // 0..1 (higher = smoother, lower = faster)
#define REPORT_HZ        30     // report rate in Hz
// ===================================

/**
 * @file INMP441.h
 * @brief Wrapper for the INMP441 I2S microphone providing SPL measurements.
 *
 * The INMP441 class configures I2S input using AudioTools and computes an
 * SPL estimate (dB) from raw audio samples. It performs RMS calculation on
 * 24-bit audio (MSB aligned inside 32-bit words) and converts to dBFS then
 * to approximate dB SPL using a base offset and optional user calibration.
 *
 * External libraries used:
 * - AudioTools (pschatzmann/arduino-audio-tools) for I2S stream and read APIs.
 * - <Arduino.h> for timing and types.
 *
 * Usage:
 *
 * INMP441 mic; mic.init();
 * float spl; if (mic.readSPL(spl)) Serial.printf("SPL: %.2f dB\n", spl);
 */

class INMP441 {
public:
    /**
     * @brief Begin I2S using previously set pins.
     *
     * Call after setting custom pins with setPins() or after setDefaultPins()/init().
     */
    void begin();                         // init I2S via AudioTools

    /**
     * @brief Begin with explicit pins (overload).
     * @param pin_ws LRCLK/WS pin (word select)
     * @param pin_bck BCLK pin (bit clock)
     * @param pin_data SD/DOUT pin (data)
     *
     * Convenience overload that sets pins and calls begin().
     */
    void begin(int pin_ws, int pin_bck, int pin_data);

    /**
     * @brief Set pins explicitly before calling begin().
     * @param pin_ws LRCLK/WS pin
     * @param pin_bck BCLK pin
     * @param pin_data SD/DOUT pin
     */
    void setPins(int pin_ws, int pin_bck, int pin_data);

    /**
     * @brief Set default pins defined by the header macros.
     *
     * Calls setPins(PIN_WS, PIN_BCK, PIN_DATA).
     */
    void setDefaultPins();

    /**
     * @brief Convenience init: set default pins and begin I2S.
     */
    void init();

    /**
     * @brief Read SPL (dB) using RMS and EMA smoothing.
     * @param spl_out Reference to float where result will be stored when ready.
     * @return true when spl_out contains a new value to report (approximately REPORT_HZ times/sec), false otherwise.
     *
     * The method returns true only at the reporting rate to avoid flooding logs.
     */
    bool readSPL(float& spl_out);         // returns true ~REPORT_HZ times/sec (EMA)

private:
    audio_tools::I2SStream mic;
    audio_tools::I2SConfig cfg;
    int32_t  buf[BUFFER_SAMPLES];         // 32-bit container, 24-bit MSB-aligned audio
    float    splEma;                      // EMA smoothed SPL value
    uint32_t nextReport;                  // next timestamp to allow report

    int _pin_ws;                          // LRCLK pin used for I2S
    int _pin_bck;                         // BCLK pin used for I2S
    int _pin_data;                        // DATA pin used for I2S

    /**
     * @brief Compute SPL (dB) from the current contents of buf[] (n samples).
     * @param n Number of samples available in buf.
     * @return SPL value in dB (clamped to 0..120 dB).
     *
     * Performs RMS calculation, converts to dBFS using 24-bit full scale and
     * then applies BASE_OFFSET_DB and USER_CAL_DB to estimate dB SPL.
     */
    float computeSPLFromBuffer(int n);    // RMS(24-bit) -> dBFS -> dB SPL
};
