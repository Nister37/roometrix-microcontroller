#ifndef MHZ19C_H
#define MHZ19C_H

#include <Arduino.h>

class MHZ19C {
public:
    MHZ19C(HardwareSerial* serial);
    void begin(int rxPin, int txPin);
    void begin();
    void setPins(int rxPin, int txPin);
    void setDefaultPins();
    void init();

    int getCO2();
    int getTemperature();
    void calibrateZero();
    void setAutoCalibration(bool mode);
    bool isWarming();

private:
    HardwareSerial* _serial;
    unsigned long _warmupTime;
    int _rxPin;
    int _txPin;
    static const unsigned long WARMUP_PERIOD = 5000UL; // 5 seconds

    void sendCommand(byte cmd, byte b3 = 0, byte b4 = 0, byte b5 = 0, byte b6 = 0, byte b7 = 0, byte b8 = 0);
    byte calculateChecksum(byte* packet);
    bool readResponse(byte* response, int length);
};

#endif // MHZ19C_H
