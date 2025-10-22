/**
 * @file MHZ19C.cpp
 * @brief Implementation of MHZ19C UART driver for the MH-Z19C CO2 sensor.
 *
 * This file implements communication with the MH-Z19C sensor using a
 * HardwareSerial instance on ESP32. It provides functions to send binary
 * commands, read binary responses and parse CO2 concentration and onboard
 * temperature. The implementation uses simple blocking reads with a timeout.
 *
 * External libraries used:
 * - <Arduino.h> : for HardwareSerial, millis(), delay(), and basic types.
 *
 * Notes for maintainers:
 * - The driver sends/receives 9-byte command/response packets according to
 *   MH-Z19C protocol. Timeout and warmup period are configurable in the
 *   header file.
 */

#include "MHZ19C.h"

MHZ19C::MHZ19C(HardwareSerial* serial) {
    _serial = serial;
    _warmupTime = 0;
    // initialize pins to defaults
    _rxPin = MHZ19C_DEFAULT_RX_PIN;
    _txPin = MHZ19C_DEFAULT_TX_PIN;
}

void MHZ19C::setPins(int rxPin, int txPin) {
    _rxPin = rxPin;
    _txPin = txPin;
}

void MHZ19C::setDefaultPins() {
    setPins(MHZ19C_DEFAULT_RX_PIN, MHZ19C_DEFAULT_TX_PIN);
}

void MHZ19C::init() {
    // convenience: set defaults and begin
    setDefaultPins();
    begin();
}

void MHZ19C::begin() {
    // begin using configured pins
    begin(_rxPin, _txPin);
}

void MHZ19C::begin(int rxPin, int txPin) {
    _serial->begin(9600, SERIAL_8N1, rxPin, txPin);
    _warmupTime = millis();
}

int MHZ19C::getCO2() {
    byte cmd[9] = {0xFF, 0x01, 0x86, 0x00, 0x00, 0x00, 0x00, 0x00, 0x79};
    byte response[9];

    _serial->write(cmd, 9);
    delay(50);

    if (readResponse(response, 9)) {
        if (response[0] == 0xFF && response[1] == 0x86) {
            int co2 = (response[2] << 8) | response[3];
            return co2;
        }
    }
    return -1;
}

int MHZ19C::getTemperature() {
    byte cmd[9] = {0xFF, 0x01, 0x86, 0x00, 0x00, 0x00, 0x00, 0x00, 0x79};
    byte response[9];

    _serial->write(cmd, 9);
    delay(50);

    if (readResponse(response, 9)) {
        if (response[0] == 0xFF && response[1] == 0x86) {
            int temp = response[4] - 40;
            return temp;
        }
    }
    return -999;
}

void MHZ19C::calibrateZero() {
    byte cmd[9] = {0xFF, 0x01, 0x87, 0x00, 0x00, 0x00, 0x00, 0x00, 0x78};
    _serial->write(cmd, 9);
    delay(50);
}

void MHZ19C::setAutoCalibration(bool mode) {
    byte cmd[9];
    if (mode) {
        cmd[0] = 0xFF; cmd[1] = 0x01; cmd[2] = 0x79;
        cmd[3] = 0xA0; cmd[4] = 0x00; cmd[5] = 0x00;
        cmd[6] = 0x00; cmd[7] = 0x00; cmd[8] = 0xE6;
    } else {
        cmd[0] = 0xFF; cmd[1] = 0x01; cmd[2] = 0x79;
        cmd[3] = 0x00; cmd[4] = 0x00; cmd[5] = 0x00;
        cmd[6] = 0x00; cmd[7] = 0x00; cmd[8] = 0x86;
    }
    _serial->write(cmd, 9);
    delay(50);
}

bool MHZ19C::isWarming() {
    return (millis() - _warmupTime) < WARMUP_PERIOD;
}

unsigned long MHZ19C::warmupRemainingMs() {
    unsigned long now = millis();
    if (now - _warmupTime >= WARMUP_PERIOD) return 0;
    return WARMUP_PERIOD - (now - _warmupTime);
}

bool MHZ19C::readResponse(byte* response, int length) {
    int timeout = 0;
    int bytesRead = 0;

    while (bytesRead < length && timeout < 1000) {
        if (_serial->available() > 0) {
            response[bytesRead] = _serial->read();
            bytesRead++;
        } else {
            delay(1);
            timeout++;
        }
    }

    return (bytesRead == length);
}

byte MHZ19C::calculateChecksum(byte* packet) {
    byte checksum = 0;
    for (int i = 1; i < 8; i++) {
        checksum += packet[i];
    }
    checksum = 0xFF - checksum;
    checksum += 1;
    return checksum;
}
