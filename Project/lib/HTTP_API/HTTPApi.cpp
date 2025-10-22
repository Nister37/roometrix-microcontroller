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
#include "../WiFiManager_ESP32/WiFiManager_ESP32.h"
#include "../INMP441/INMP441.h" // added: make INMP441 complete for readSPL usage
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
static const float DUMMY_HUMIDITY = 0.0f;
static const float DUMMY_CO2 = 400.0f;
static const float DUMMY_NOISE = 0.0f;
static const float DUMMY_TVOC = 0.0f;
static const int   DUMMY_OCCUPANCY = 0;

// Default server base URL (can be changed in future if needed)
static const char* DEFAULT_SERVER_BASE = "http://192.168.1.100:8080";

HTTPApi::HTTPApi(MHZ19C* sensor, WiFiManager_ESP32* wifi, uint16_t /*port*/)
    : _sensor(sensor), _wifi(wifi), _mic(nullptr), _state(STATE_PING), _lastActionMillis(0),
      _pingIntervalMs(10000), _sendIntervalMs(30000), _nextDelayMs(0) {
    // If compile-time SERVER_HOST/PORT are available (in secrets.h) use them as default
#ifdef SERVER_HOST
    _serverBase = String("http://") + String(SERVER_HOST) + ":" + String(SERVER_PORT);
#else
    _serverBase = String(DEFAULT_SERVER_BASE);
#endif
}

// New constructor: accept explicit server base (by value to enable move)
HTTPApi::HTTPApi(MHZ19C* sensor, WiFiManager_ESP32* wifi, String serverBase, uint16_t /*port*/)
    : _sensor(sensor), _wifi(wifi), _mic(nullptr), _state(STATE_PING), _lastActionMillis(0),
      _pingIntervalMs(10000), _sendIntervalMs(30000), _serverBase(std::move(serverBase)), _nextDelayMs(0) {
}

void HTTPApi::begin() {
    // initialize timers so first action runs immediately
    _state = STATE_PING;
    _lastActionMillis = millis();
    _nextDelayMs = 0;
    Serial.println("HTTPApi: initialized (client mode)");
    // Show configured server base for debugging
    Serial.printf("HTTPApi: serverBase=%s\n", _serverBase.c_str());
}

void HTTPApi::handle() {
    // Only act when WiFi is connected
    if (!_wifi || !_wifi->isConnected()) return;

    unsigned long now = millis();
    if ((now - _lastActionMillis) < _nextDelayMs) return; // not yet time

    if (_state == STATE_PING) {
        Serial.println("HTTPApi: performing ping...");
        bool ok = doPing();
        _lastActionMillis = now;
        if (ok) {
            // On ping success immediately attempt to send
            _state = STATE_SEND;
            _nextDelayMs = 0;
        } else {
            // Ping failed, retry after ping interval
            _state = STATE_PING;
            _nextDelayMs = _pingIntervalMs;
        }
    } else if (_state == STATE_SEND) {
        Serial.println("HTTPApi: sending reading...");
        bool ok = sendReading();
        _lastActionMillis = now;
        if (ok) {
            // On successful send, wait sendInterval then start over with ping
            _state = STATE_PING;
            _nextDelayMs = _sendIntervalMs;
        } else {
            // On send failure, go back to ping (which will retry every 10s)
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
            // server returned a non-200 response; read body for diagnostics
            String body = http.getString();
            Serial.printf("HTTPApi: ping returned HTTP code=%d body=%s\n", code, body.c_str());
        } else {
            // Print human-friendly error for negative codes (connection failures)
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
    DynamicJsonDocument doc(512);
    doc["timestamp"] = makeIsoTimestamp();
    // sensor id: prefer compile-time SENSOR_ID macro if present
#ifdef SENSOR_ID
    doc["sensor_id"] = SENSOR_ID;
#else
    doc["sensor_id"] = DUMMY_SENSOR_ID;
#endif

    // CO2 and temperature from sensor if available
    if (_sensor) {
        int co2 = _sensor->getCO2();
        int temp = _sensor->getTemperature();
        doc["co2_last"] = (co2 >= 0) ? (float)co2 : DUMMY_CO2;
        doc["temperature_last"] = (temp > -999) ? (float)temp : DUMMY_TEMPERATURE;
    } else {
        doc["co2_last"] = DUMMY_CO2;
        doc["temperature_last"] = DUMMY_TEMPERATURE;
    }

    // Remaining fields not provided by this device are filled with dummy constants
    doc["humidity_last"] = DUMMY_HUMIDITY;
    // Use microphone SPL measurement when available
    float splVal = DUMMY_NOISE;
    if (_mic) {
        float measured;
        if (_mic->readSPL(measured)) {
            splVal = measured;
        }
    }
    doc["noise_last"] = splVal;
    doc["tvoc_last"] = DUMMY_TVOC;
    doc["occupancy_last"] = DUMMY_OCCUPANCY;

    String payload;
    serializeJson(doc, payload);
    Serial.printf("HTTPApi: payload=%s\n", payload.c_str());

    http.begin(url);
    http.addHeader("Content-Type", "application/json");
    int code = http.POST(payload);

    if (code > 0) {
        // read response body for both success and error codes
        String body = http.getString();
        Serial.printf("HTTPApi: POST returned code=%d body=%s\n", code, body.c_str());
        http.end();
        return (code == 200);
    } else {
        String err = HTTPClient::errorToString(code);
        Serial.printf("HTTPApi: POST failed, code=%d, err=%s\n", code, err.c_str());
        http.end();
        return false;
    }
}

String HTTPApi::makeIsoTimestamp() {
#ifdef ARDUINO_ARCH_ESP32
    struct tm timeinfo{}; // zero-initialize to avoid uninitialized warnings
    if (getLocalTime(&timeinfo)) {
        char buf[32];
        strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &timeinfo);
        return String{buf};
    }
#endif
    // Fallback: use millis as seconds since boot (not real time) expressed as an ISO-like string
    unsigned long secs = millis() / 1000UL;
    char buf[32];
    snprintf(buf, sizeof(buf), "%luZ", secs);
    return String{buf};
}
