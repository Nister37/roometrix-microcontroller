#ifndef AHT2X_H
#define AHT2X_H

#include <Arduino.h>
#include <Adafruit_AHTX0.h>

// ===== I2C Configuration (macros) =====
#define AHT2X_I2C_SDA        22    // I2C SDA pin
#define AHT2X_I2C_SCL        21    // I2C SCL pin
#define AHT2X_I2C_FREQ       400000 // I2C frequency (400kHz)
// ======================================

/**
 * @file AHT2x.h
 * @brief Wrapper for Adafruit AHT20/AHT21 Temperature and Humidity Sensor
 *
 * This class provides a simplified interface to the AHT21 sensor for reading
 * temperature and relative humidity. The AHT21 is an improved version of AHT20
 * with better stability and accuracy. Both sensors communicate via I2C and use
 * the same protocol.
 *
 * External libraries used:
 * - Adafruit_AHTX0.h : Adafruit AHT20/AHT21 Arduino library
 * - <Arduino.h> : basic Arduino types and I2C interface
 *
 * Usage example:
 * @code
 * AHT2x sensor;
 * sensor.init();
 * float temp = sensor.getTemperature();
 * float humidity = sensor.getHumidity();
 * @endcode
 */

class AHT2x {
public:
    /**
     * @brief Construct the AHT2x wrapper
     */
    AHT2x();

    /**
     * @brief Initialize sensor with default I2C settings
     * @return true if initialization successful, false otherwise
     */
    bool init();

    /**
     * @brief Initialize sensor (alias for init)
     * @return true if initialization successful, false otherwise
     */
    bool begin();

    /**
     * @brief Read temperature value
     * @return Temperature in degrees Celsius, or -999.0 on error
     */
    float getTemperature();

    /**
     * @brief Read relative humidity value
     * @return Relative humidity in percent (0-100), or -1.0 on error
     */
    float getHumidity();

    /**
     * @brief Read both temperature and humidity in one call
     * @param temp Reference to store temperature (Celsius)
     * @param humidity Reference to store humidity (percent)
     * @return true if read successful, false otherwise
     *
     * This method is more efficient than calling getTemperature() and
     * getHumidity() separately as it performs only one sensor read.
     */
    bool readSensor(float& temp, float& humidity);

    /**
     * @brief Check if sensor is responding
     * @return true if sensor detected, false otherwise
     */
    bool isConnected();

private:
    Adafruit_AHTX0 _sensor;            ///< Adafruit AHT20 sensor object
    sensors_event_t _humidity_event;   ///< Event structure for humidity reading
    sensors_event_t _temp_event;       ///< Event structure for temperature reading
};

#endif // AHT2X_H
