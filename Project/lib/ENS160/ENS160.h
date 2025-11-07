#ifndef ENS160_H
#define ENS160_H

#include <Arduino.h>
#include <SparkFun_ENS160.h>

// ===== I2C Configuration (macros) =====
#define ENS160_I2C_SDA       22    // I2C SDA pin
#define ENS160_I2C_SCL       21    // I2C SCL pin
#define ENS160_I2C_FREQ      400000 // I2C frequency (400kHz)
// ======================================

/**
 * @file ENS160.h
 * @brief Wrapper for SparkFun ENS160 Indoor Air Quality Sensor
 *
 * This class provides a simplified interface to the ENS160 sensor for reading
 * TVOC (Total Volatile Organic Compounds) and eCO2 (equivalent CO2) values.
 * The ENS160 communicates via I2C or SPI. Use SPI when CS pin is pulled LOW.
 *
 * External libraries used:
 * - SparkFun_ENS160.h : SparkFun ENS160 Arduino library
 * - <Arduino.h> : basic Arduino types and I2C/SPI interface
 *
 * Usage example (I2C):
 * @code
 * ENS160 sensor;
 * sensor.init();
 * int tvoc = sensor.getTVOC();
 * int eco2 = sensor.getECO2();
 * @endcode
 *
 * Usage example (SPI):
 * @code
 * ENS160 sensor;
 * sensor.beginSPI(5);  // CS pin 5
 * int tvoc = sensor.getTVOC();
 * @endcode
 */

// Default I2C address for ENS160
#define ENS160_DEFAULT_ADDRESS 0x53

class ENS160 {
public:
    /**
     * @brief Construct the ENS160 wrapper
     */
    ENS160();

    /**
     * @brief Initialize sensor with default I2C address and pins
     * @return true if initialization successful, false otherwise
     */
    bool init();

    /**
     * @brief Initialize sensor with explicit I2C address
     * @param address I2C address of the sensor (default 0x53)
     * @return true if initialization successful, false otherwise
     */
    bool begin(uint8_t address = ENS160_DEFAULT_ADDRESS);

    /**
     * @brief Initialize sensor using SPI communication
     * @param csPin Chip Select pin number
     * @return true if initialization successful, false otherwise
     *
     * When using SPI, the CS pin must be LOW during communication.
     * Default SPI pins on ESP32: MOSI=23, MISO=19, SCK=18
     */
    bool beginSPI(uint8_t csPin);

    /**
     * @brief Read TVOC (Total Volatile Organic Compounds) value
     * @return TVOC in ppb (parts per billion), or -1 on error
     */
    int getTVOC();

    /**
     * @brief Read equivalent CO2 value
     * @return eCO2 in ppm, or -1 on error
     */
    int getECO2();

    /**
     * @brief Read Air Quality Index (AQI)
     * @return AQI value (1-5 scale), or -1 on error
     *
     * AQI Scale:
     * 1 = Excellent
     * 2 = Good
     * 3 = Moderate
     * 4 = Poor
     * 5 = Unhealthy
     */
    int getAQI();

    /**
     * @brief Set temperature and humidity for compensation
     * @param tempC Temperature in degrees Celsius
     * @param humidityRH Relative humidity in percent (0-100)
     *
     * This improves accuracy of the ENS160 readings when external
     * temperature/humidity sensor data is available.
     */
    void setCompensation(float tempC, float humidityRH);

    /**
     * @brief Check if sensor data is ready
     * @return true if new data available, false otherwise
     */
    bool isDataReady();

    /**
     * @brief Check if sensor is warming up
     * @return true if still in warmup period, false otherwise
     *
     * ENS160 requires approximately 1 hour for initial warmup and
     * 3 minutes for subsequent warmups after power cycle.
     */
    bool isWarming();

private:
    SparkFun_ENS160 _sensor;           ///< SparkFun ENS160 sensor object
    unsigned long _warmupTime;         ///< Timestamp when sensor was initialized (millis)
    static const unsigned long WARMUP_MS = 10000; ///< Warmup period: 10 seconds (shortened from 3 minutes)
};

#endif // ENS160_H
