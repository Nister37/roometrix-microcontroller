/**
 * @file AHT2x.cpp
 * @brief Implementation of AHT2x for Adafruit AHT20/AHT21 sensor
 *
 * This file implements the wrapper interface for the AHT21 temperature and
 * humidity sensor. The AHT21 is an improved version of AHT20 with better
 * long-term stability. It provides methods to read temperature and humidity values.
 *
 * External libraries used:
 * - Adafruit_AHTX0.h : Adafruit library for AHT20/AHT21 sensor
 * - Wire.h : Arduino I2C library
 */

#include "AHT2x.h"
#include <Wire.h>

AHT2x::AHT2x() {
}

bool AHT2x::init() {
    return begin();
}

bool AHT2x::begin() {
    // Don't call Wire.begin() here - let main control I2C initialization

    if (!_sensor.begin()) {
        return false;
    }

    return true;
}

float AHT2x::getTemperature() {
    if (!_sensor.getEvent(&_humidity_event, &_temp_event)) {
        return -999.0f;
    }
    return _temp_event.temperature;
}

float AHT2x::getHumidity() {
    if (!_sensor.getEvent(&_humidity_event, &_temp_event)) {
        return -1.0f;
    }
    return _humidity_event.relative_humidity;
}

bool AHT2x::readSensor(float& temp, float& humidity) {
    if (!_sensor.getEvent(&_humidity_event, &_temp_event)) {
        return false;
    }
    temp = _temp_event.temperature;
    humidity = _humidity_event.relative_humidity;
    return true;
}

bool AHT2x::isConnected() {
    // Try to read sensor to check connection
    sensors_event_t humidity, temp;
    return _sensor.getEvent(&humidity, &temp);
}
