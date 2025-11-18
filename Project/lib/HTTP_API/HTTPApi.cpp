/**
 * @file HTTPApi.cpp
 * @brief HTTP client to send sensor readings to Data Collector server.
 *
 * Implements the sequence:
 *  - Ping: GET /api/v1/sensor/ping until 200 OK (retry every 10s)
 *  - Send: POST /api/v1/sensor and wait for 200 OK (on failure go back to Ping)
 *  - On successful POST wait 30s then repeat from Ping
 */

#include "HTTPApi.h"
#include "../MHZ19C/MHZ19C.h"
#include "../ENS160/ENS160.h"
#include "../AHT2x/AHT2x.h"
#include "../WiFiManager_ESP32/WiFiManager_ESP32.h"
#include "../INMP441/INMP441.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>

#ifdef ARDUINO_ARCH_ESP32
#include "time.h"
#endif

#if __has_include("secrets.h")
#include "secrets.h"
#endif

// Dummy defaults used when sensor data is not available
static const int DUMMY_SENSOR_ID = 101;
static const float DUMMY_TEMPERATURE = 20.0f;
static const float DUMMY_HUMIDITY = 50.0f;
static const float DUMMY_CO2 = 400.0f;
static const float DUMMY_NOISE = 0.0f;
static const float DUMMY_TVOC = 0.0f;
static const int   DUMMY_OCCUPANCY = 0;

// Default server base URL
static const char* DEFAULT_SERVER_BASE = "http://192.168.1.100:8080";

HTTPApi::HTTPApi(MHZ19C* mhz19c, ENS160* ens160, AHT2x* aht2x, WiFiManager_ESP32* wifi, uint16_t /*port*/)
    : _mhz19c(mhz19c), _ens160(ens160), _aht2x(aht2x), _wifi(wifi), _mic(nullptr),
      _state(STATE_PING), _lastActionMillis(0), _pingIntervalMs(10000), _sendIntervalMs(30000), _nextDelayMs(0) {
#ifdef SERVER_HOST
    _serverBase = String("http://") + String(SERVER_HOST) + ":" + String(SERVER_PORT);
#else
    _serverBase = String(DEFAULT_SERVER_BASE);
#endif
}

HTTPApi::HTTPApi(MHZ19C* mhz19c, ENS160* ens160, AHT2x* aht2x, WiFiManager_ESP32* wifi, String serverBase, uint16_t /*port*/)
    : _mhz19c(mhz19c), _ens160(ens160), _aht2x(aht2x), _wifi(wifi), _mic(nullptr),
      _state(STATE_PING), _lastActionMillis(0), _pingIntervalMs(10000), _sendIntervalMs(30000),
      _serverBase(std::move(serverBase)), _nextDelayMs(0) {
}

void HTTPApi::begin() {
    _state = STATE_PING;
    _lastActionMillis = millis();
    _nextDelayMs = 0;
    Serial.println("HTTPApi: initialized (client mode)");
    Serial.printf("HTTPApi: serverBase=%s\n", _serverBase.c_str());
}

void HTTPApi::handle() {
    if (!_wifi || !_wifi->isConnected()) return;

    unsigned long now = millis();
    if ((now - _lastActionMillis) < _nextDelayMs) return;

    if (_state == STATE_PING) {
        Serial.println("HTTPApi: performing ping...");
        bool ok = doPing();
        _lastActionMillis = now;
        if (ok) {
            _state = STATE_SEND;
            _nextDelayMs = 0;
        } else {
            _state = STATE_PING;
            _nextDelayMs = _pingIntervalMs;
        }
    } else if (_state == STATE_SEND) {
        Serial.println("HTTPApi: sending reading...");
        bool ok = sendReading();
        _lastActionMillis = now;
        if (ok) {
            _state = STATE_PING;
            _nextDelayMs = _sendIntervalMs;
        } else {
            _state = STATE_PING;
            _nextDelayMs = _pingIntervalMs;
        }
    }
}

bool HTTPApi::doPing() {
    HTTPClient http;
    String url = String(_serverBase) + "/api/v1/sensor/ping";
    Serial.printf("HTTPApi: GET %s\n", url.c_str());
    http.begin(url);
    int code = http.GET();
    if (code == 200) {
        String body = http.getString();
        Serial.printf("HTTPApi: ping OK (200) body=%s\n", body.c_str());
        http.end();
        return true;
    } else {
        if (code > 0) {
            String body = http.getString();
            Serial.printf("HTTPApi: ping returned HTTP code=%d body=%s\n", code, body.c_str());
        } else {
            String err = HTTPClient::errorToString(code);
            Serial.printf("HTTPApi: ping failed, HTTP code=%d, err=%s\n", code, err.c_str());
        }
        http.end();
        return false;
    }
}

bool HTTPApi::sendReading() {
    HTTPClient http;
    String url = String(_serverBase) + "/api/v1/sensor";
    Serial.printf("HTTPApi: POST %s\n", url.c_str());

    // Build JSON payload according to the Data Collector schema
    DynamicJsonDocument doc(1024);

    doc["timestamp"] = makeIsoTimestamp();
    // sensor id: prefer compile-time SENSOR_ID macro if present
#ifdef SENSOR_ID
    doc["sensor_id"] = SENSOR_ID;
#else
    doc["sensor_id"] = DUMMY_SENSOR_ID;
#endif

    // Read sensor data
    float temperature = DUMMY_TEMPERATURE;
    float humidity = DUMMY_HUMIDITY;
    float co2 = DUMMY_CO2;
    float tvoc = DUMMY_TVOC;

    // Get CO2 and temperature from MHZ19C (primary source for both)
    if (_mhz19c) {
        int co2_val = _mhz19c->getCO2();
        if (co2_val >= 0) {
            co2 = (float)co2_val;
            Serial.printf("HTTPApi: MHZ19C CO2=%d ppm\n", co2_val);
        }

        int temp_mhz = _mhz19c->getTemperature();
        if (temp_mhz > -999) {
            temperature = (float)temp_mhz;
            Serial.printf("HTTPApi: MHZ19C temp=%d°C\n", temp_mhz);
        }
    }

    // Get humidity from AHT21
    if (_aht2x) {
        float temp_aht, hum_aht;
        if (_aht2x->readSensor(temp_aht, hum_aht)) {
            humidity = hum_aht;
            Serial.printf("HTTPApi: AHT21 humidity=%.1f%%\n", hum_aht);
        }
    }

    // Get TVOC from ENS160
    if (_ens160) {
        // Apply temperature compensation if we have temp/humidity data
        if (temperature != DUMMY_TEMPERATURE && humidity != DUMMY_HUMIDITY) {
            _ens160->setCompensation(temperature, humidity);
        }

        // Check if data is ready before reading
        if (_ens160->isDataReady()) {
            int tvoc_val = _ens160->getTVOC();
            if (tvoc_val >= 0) {
                tvoc = (float)tvoc_val;
                Serial.printf("HTTPApi: ENS160 TVOC=%d ppb\n", tvoc_val);
            }
        } else {
            Serial.println("HTTPApi: ENS160 data not ready");
        }
    }

    // Main fields - only one temperature from MHZ19C
    doc["co2_last"] = co2;
    doc["temperature_last"] = temperature;
    doc["humidity_last"] = humidity;
    doc["tvoc_last"] = tvoc;

    // Noise from microphone
    float splVal = DUMMY_NOISE;
    if (_mic) {
        float measured;
        if (_mic->readSPL(measured)) {
            splVal = measured;
        }
    }
    doc["noise_last"] = splVal;

    // People counter: send only the cumulative occupancy delta since last HTTP send
    // Positive value means more people entered than left; negative means more left.
    int32_t occupancyDelta = getOccupancyDeltaSinceReset();
    doc["occupancy"] = occupancyDelta;

    String payload;
    serializeJson(doc, payload);

    Serial.print("HTTPApi: payload=");
    Serial.println(payload);

    http.begin(url);
    http.addHeader("Content-Type", "application/json");
    int code = http.POST(payload);

    if (code > 0) {
        String body = http.getString();
        Serial.printf("HTTPApi: POST returned code=%d body=%s\n", code, body.c_str());
        http.end();
        // On successful send, reset the occupancy delta accumulator
        resetOccupancyDeltaSinceReset();
        return true;
    } else {
        String err = HTTPClient::errorToString(code);
        Serial.printf("HTTPApi: POST failed, code=%d, err=%s\n", code, err.c_str());
        http.end();
        return false;
    }
}

String HTTPApi::makeIsoTimestamp() {
#ifdef ARDUINO_ARCH_ESP32
    struct tm timeinfo{};
    if (getLocalTime(&timeinfo)) {
        char buf[32];
        strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &timeinfo);
        return String{buf};
    }
#endif
    unsigned long secs = millis() / 1000UL;
    char buf[32];
    snprintf(buf, sizeof(buf), "%luZ", secs);
    return String{buf};
}
