/**
 * @file ENS160.cpp
 * @brief Implementation of ENS160 for SparkFun ENS160 sensor
 *
 * This file implements the wrapper interface for the ENS160 indoor air quality
 * sensor. It provides methods to read TVOC, eCO2, and AQI values.
 * Supports both I2C and SPI communication.
 *
 * External libraries used:
 * - SparkFun_ENS160.h : SparkFun library for ENS160 sensor
 * - Wire.h : Arduino I2C library
 * - SPI.h : Arduino SPI library
 */

#include "ENS160.h"
#include <Wire.h>
#include <SPI.h>

ENS160::ENS160() {
    _warmupTime = 0;
}

bool ENS160::init() {
    return begin(ENS160_DEFAULT_ADDRESS);
}

bool ENS160::begin(uint8_t address) {
    // Don't call Wire.begin() here - let main control I2C initialization

    if (!_sensor.begin(address)) {
        return false;
    }

    // Set operating mode to standard
    if (!_sensor.setOperatingMode(SFE_ENS160_STANDARD)) {
        return false;
    }

    _warmupTime = millis();
    return true;
}

bool ENS160::beginSPI(uint8_t csPin) {
    SPI.begin();

    if (!_sensor.begin(csPin)) {
        return false;
    }

    // Set operating mode to standard
    if (!_sensor.setOperatingMode(SFE_ENS160_STANDARD)) {
        return false;
    }

    _warmupTime = millis();
    return true;
}

int ENS160::getTVOC() {
    // Direct read - assume caller checked isDataReady()
    return _sensor.getTVOC();
}

int ENS160::getECO2() {
    // Direct read - assume caller checked isDataReady()
    return _sensor.getECO2();
}

int ENS160::getAQI() {
    // Direct read - assume caller checked isDataReady()
    return _sensor.getAQI();
}

void ENS160::setCompensation(float tempC, float humidityRH) {
    _sensor.setTempCompensationCelsius(tempC);
    _sensor.setRHCompensationFloat(humidityRH);
}

bool ENS160::isDataReady() {
    return _sensor.checkDataStatus();
}

bool ENS160::isWarming() {
    unsigned long elapsed = millis() - _warmupTime;
    return (elapsed < WARMUP_MS);
}
