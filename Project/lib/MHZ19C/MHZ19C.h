#ifndef MHZ19C_H
#define MHZ19C_H

#include <Arduino.h>

/**
 * @file MHZ19C.h
 * @brief Driver interface for MH-Z19C CO2 sensor using UART (HardwareSerial).
 *
 * This class provides methods to initialize the sensor, read CO2 concentration,
 * read onboard temperature and perform calibration. The implementation uses a
 * HardwareSerial instance to communicate with the MH-Z19C device using its
 * binary command/response protocol.
 *
 * External libraries used:
 * - <Arduino.h> : basic Arduino types and HardwareSerial interface.
 *
 * Usage example:
 * @code
 * MHZ19C sensor(&Serial2);
 * sensor.setDefaultPins(); // optional
 * sensor.begin();
 * int co2 = sensor.getCO2();
 * @endcode
 */

// Default pins for MH-Z19C on this project (can be overridden)
#define MHZ19C_DEFAULT_RX_PIN 16
#define MHZ19C_DEFAULT_TX_PIN 17

class MHZ19C {
public:
    /**
     * @brief Construct the MHZ19C wrapper with a serial port.
     * @param serial Pointer to HardwareSerial to use (e.g., &Serial2).
     *
     * The constructor only stores the serial pointer. Call begin()/init()
     * to configure pins and start the UART.
     */
    MHZ19C(HardwareSerial* serial);

    /**
     * @brief Initialize sensor with explicit RX/TX pins for HW Serial.
     * @param rxPin ESP32 pin connected to sensor TX (device TX -> ESP RX)
     * @param txPin ESP32 pin connected to sensor RX (device RX <- ESP TX)
     *
     * This will call _serial->begin(9600, SERIAL_8N1, rxPin, txPin) and set
     * internal warmup timestamp.
     */
    void begin(int rxPin, int txPin);

    /**
     * @brief Initialize sensor using previously set pins or defaults.
     *
     * Equivalent to begin(_rxPin, _txPin). Useful if pins were configured
     * earlier via setPins() or setDefaultPins().
     */
    void begin();

    /**
     * @brief Set UART pins to use for sensor communication (call before begin()).
     * @param rxPin ESP32 RX pin number
     * @param txPin ESP32 TX pin number
     */
    void setPins(int rxPin, int txPin);

    /**
     * @brief Set default pins (project defaults defined by macros).
     *
     * Convenience helper that calls setPins(MHZ19C_DEFAULT_RX_PIN, MHZ19C_DEFAULT_TX_PIN).
     */
    void setDefaultPins();

    /**
     * @brief Convenience init: set default pins and call begin().
     *
     * Equivalent to setDefaultPins(); begin();
     */
    void init();

    /**
     * @brief Read CO2 concentration in ppm.
     * @return CO2 concentration in ppm or -1 on error.
     *
     * This method sends the standard MH-Z19 read command and parses a 9-byte
     * response. It returns -1 if the response could not be read or was invalid.
     */
    int getCO2();

    /**
     * @brief Read temperature reported by the MH-Z19C (in degrees Celsius).
     * @return Temperature in degrees Celsius, or -999 on error.
     *
     * The sensor encodes temperature as (rawByte - 40) according to the protocol.
     */
    int getTemperature();

    /**
     * @brief Send zero-point calibration command to the sensor.
     *
     * This triggers the manual zero-point calibration command described in the
     * MH-Z19 protocol. Use only in known calibration conditions.
     */
    void calibrateZero();

    /**
     * @brief Enable or disable automatic baseline calibration (ABC) on the sensor.
     * @param mode true to enable ABC, false to disable.
     */
    void setAutoCalibration(bool mode);

    /**
     * @brief Return true while the sensor is still warming up after begin().
     *
     * During warmup the sensor readings may not be stable; callers can use
     * this to show a "warming" state or skip reading.
     */
    bool isWarming();

    /**
     * @brief Get remaining warmup time in ms (0 if warmed up).
     * @return milliseconds remaining until warmup complete.
     */
    unsigned long warmupRemainingMs();

private:
    HardwareSerial* _serial; /**< Underlying serial port */
    unsigned long _warmupTime; /**< Timestamp when begin() was called */
    int _rxPin; /**< Configured RX pin */
    int _txPin; /**< Configured TX pin */
    static const unsigned long WARMUP_PERIOD = 180000UL; // 3 minutes

    /**
     * @brief Read a binary response from the sensor into the provided buffer.
     * @param response Buffer to fill
     * @param length Expected length
     * @return true if full response read, false on timeout
     *
     * This is a blocking helper with a small timeout. It reads exactly `length`
     * bytes or fails.
     */
    bool readResponse(byte* response, int length);

    /**
     * @brief Helper to compute checksum for MH-Z19C commands (not currently used).
     * @param packet Pointer to 9-byte command packet
     * @return checksum byte according to MH-Z19 algorithm
     */
    byte calculateChecksum(byte* packet);
};

#endif // MHZ19C_H
