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
static const float DUMMY_TEMPERATURE = 0.0f;
static const float DUMMY_HUMIDITY = 0.0f;
static const float DUMMY_CO2 = 0.0f;
static const float DUMMY_NOISE = 0.0f;
static const float DUMMY_TVOC = 0.0f;
static const int   DUMMY_OCCUPANCY = 0;

// Default server base URL
static const char* DEFAULT_SERVER_BASE = "http://192.168.1.100:8080";

HTTPApi::HTTPApi(MHZ19C* mhz19c, ENS160* ens160, AHT2x* aht2x, WiFiManager_ESP32* wifi, uint16_t /*port*/)
    : _mhz19c(mhz19c), _ens160(ens160), _aht2x(aht2x), _wifi(wifi), _mic(nullptr),
      _state(STATE_PING), _lastActionMillis(0), _pingIntervalMs(10000), _sendIntervalMs(30000), _serverBase(),
      _nextDelayMs(0), _offlineBuffer(), _sampleIntervalMs(30000), _lastSampleMillis(0),
      _backupIntervalMs(6UL * 60UL * 60UL * 1000UL), _lastBackupMillis(0), _isOnline(false),
      _lastSuccessfulPingMillis(0), _backupTimestampsCount(0) {
#ifdef SERVER_HOST
    _serverBase = String("http://") + String(SERVER_HOST) + ":" + String(SERVER_PORT);
#else
    _serverBase = String(DEFAULT_SERVER_BASE);
#endif

    size_t capacity = (36UL * 60UL * 60UL * 1000UL) / _sampleIntervalMs;
    if (_offlineBuffer.init(capacity)) {
        Serial.printf("HTTPApi: OfflineBuffer initialized with capacity=%u samples\n", (unsigned)capacity);
    } else {
        Serial.println("HTTPApi: Failed to initialize OfflineBuffer");
    }
}

HTTPApi::HTTPApi(MHZ19C* mhz19c, ENS160* ens160, AHT2x* aht2x, WiFiManager_ESP32* wifi, String serverBase, uint16_t /*port*/)
    : _mhz19c(mhz19c), _ens160(ens160), _aht2x(aht2x), _wifi(wifi), _mic(nullptr),
      _state(STATE_PING), _lastActionMillis(0), _pingIntervalMs(10000), _sendIntervalMs(30000),
      _serverBase(std::move(serverBase)), _nextDelayMs(0), _offlineBuffer(), _sampleIntervalMs(30000),
      _lastSampleMillis(0), _backupIntervalMs(6UL * 60UL * 60UL * 1000UL), _lastBackupMillis(0), _isOnline(false),
      _lastSuccessfulPingMillis(0), _backupTimestampsCount(0) {

    size_t capacity = (36UL * 60UL * 60UL * 1000UL) / _sampleIntervalMs;
    if (_offlineBuffer.init(capacity)) {
        Serial.printf("HTTPApi: OfflineBuffer initialized with capacity=%u samples\n", (unsigned)capacity);
    } else {
        Serial.println("HTTPApi: Failed to initialize OfflineBuffer");
    }
}

void HTTPApi::begin() {
    _state = STATE_PING;
    unsigned long now = millis();
    _lastActionMillis = now;
    _lastSampleMillis = now;
    _lastBackupMillis = now;
    _nextDelayMs = 0;
    _isOnline = false;
    Serial.println("HTTPApi: initialized (client mode)");
    Serial.printf("HTTPApi: serverBase=%s\n", _serverBase.c_str());
}

void HTTPApi::handle() {
    unsigned long now = millis();

    // 1) Periodic sampling independent of connectivity
    if (now - _lastSampleMillis >= _sampleIntervalMs) {
        OfflineSample sample{};
        if (readSensorsIntoSample(sample)) {
            if (!_wifi || !_wifi->isConnected() || !_isOnline) {
                // Offline: buffer the sample
                _offlineBuffer.addSample(sample);
            }
            // When online, the normal STATE_SEND will read and send fresh data.
        }
        _lastSampleMillis = now;
    }

    // 2) Periodic backup of offline buffer to SPIFFS
    if (!_offlineBuffer.empty() && (now - _lastBackupMillis) >= _backupIntervalMs) {
        if (_offlineBuffer.saveToFlash()) {
            Serial.println("HTTPApi: OfflineBuffer saved to SPIFFS backup.");
            // shift older timestamps right, insert newest at index 0
            for (size_t i = kMaxBackupTimestamps - 1; i > 0; --i) {
                _backupTimestamps[i] = _backupTimestamps[i - 1];
            }
            _backupTimestamps[0] = now;
            if (_backupTimestampsCount < kMaxBackupTimestamps) {
                ++_backupTimestampsCount;
            }
        } else {
            Serial.println("HTTPApi: Failed to save OfflineBuffer backup to SPIFFS.");
        }
        _lastBackupMillis = now;
    }

    // 3) Always attempt HTTP operations regardless of WiFi connection state
    //    This allows data transmission when any internet connectivity is available
    //    (e.g., through different networks, mobile hotspot, etc.)
    //    HTTP operations will naturally fail if no connectivity exists.

    if ((now - _lastActionMillis) < _nextDelayMs) return;

    if (_state == STATE_PING) {
        Serial.println("HTTPApi: performing ping...");
        bool ok = doPing();
        _lastActionMillis = now;
        if (ok) {
            _isOnline = true;
            _state = STATE_SEND;
            _nextDelayMs = 0;
        } else {
            _isOnline = false;
            _state = STATE_PING;
            _nextDelayMs = _pingIntervalMs;
        }
    } else if (_state == STATE_SEND) {
        // First, try to send any buffered readings in bulk
        if (!_offlineBuffer.empty()) {
            Serial.println("HTTPApi: sending buffered readings in bulk...");
            bool ok = sendBufferedReadings();
            _lastActionMillis = now;
            if (ok) {
                _state = STATE_PING;
                _nextDelayMs = _sendIntervalMs;
            } else {
                _state = STATE_PING;
                _nextDelayMs = _pingIntervalMs;
            }
            return;
        }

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
    if (code >= 200 && code < 300) {
        String body = http.getString();
        Serial.printf("HTTPApi: ping OK (%d) body=%s\n", code, body.c_str());
        http.end();
        _lastSuccessfulPingMillis = millis();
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

bool HTTPApi::readSensorsIntoSample(OfflineSample& out) {
    // Initialize with dummy values
    out.co2         = (int16_t)DUMMY_CO2;
    out.temperature = DUMMY_TEMPERATURE;
    out.humidity    = DUMMY_HUMIDITY;
    out.tvoc        = (uint16_t)DUMMY_TVOC;
    out.noise       = DUMMY_NOISE;
    out.occupancy   = (int16_t)DUMMY_OCCUPANCY;

    // Capture current Unix timestamp (seconds since epoch)
#ifdef ARDUINO_ARCH_ESP32
    struct tm timeinfo{};
    if (getLocalTime(&timeinfo)) {
        out.timestamp = (uint32_t)mktime(&timeinfo);
    } else {
        out.timestamp = millis() / 1000UL;  // Fallback to uptime
    }
#else
    out.timestamp = millis() / 1000UL;
#endif

    bool anyValid = false;

    // CO2 and temperature from MHZ19C
    if (_mhz19c) {
        int co2_val = _mhz19c->getCO2();
        if (co2_val >= 0) {
            out.co2 = (int16_t)co2_val;
            anyValid = true;
            Serial.printf("HTTPApi: MHZ19C CO2=%d ppm\n", co2_val);
        } else {
            out.co2 = -1;
        }

        int temp_mhz = _mhz19c->getTemperature();
        if (temp_mhz > -999) {
            out.temperature = (float)temp_mhz;
            anyValid = true;
            Serial.printf("HTTPApi: MHZ19C temp=%d C\n", temp_mhz);
        } else {
            out.temperature = NAN;
        }
    }

    // Humidity from AHT21
    if (_aht2x) {
        float temp_aht, hum_aht;
        if (_aht2x->readSensor(temp_aht, hum_aht)) {
            out.humidity = hum_aht;
            anyValid = true;
            Serial.printf("HTTPApi: AHT21 humidity=%.1f%%\n", hum_aht);
        } else {
            out.humidity = NAN;
        }
    }

    // TVOC from ENS160
    if (_ens160) {
        if (!isnan(out.temperature) && !isnan(out.humidity)) {
            _ens160->setCompensation(out.temperature, out.humidity);
        }

        if (_ens160->isDataReady()) {
            int tvoc_val = _ens160->getTVOC();
            if (tvoc_val >= 0) {
                out.tvoc = (uint16_t)tvoc_val;
                anyValid = true;
                Serial.printf("HTTPApi: ENS160 TVOC=%d ppb\n", tvoc_val);
            } else {
                out.tvoc = 0;
            }
        } else {
            Serial.println("HTTPApi: ENS160 data not ready");
            out.tvoc = 0;
        }
    }

    // Noise from microphone
    if (_mic) {
        float measured;
        if (_mic->readSPL(measured)) {
            out.noise = measured;
            anyValid = true;
        } else {
            out.noise = DUMMY_NOISE;
        }
    }

    // Occupancy delta for this sample
    int32_t occupancyDelta = getOccupancyDeltaSinceReset();
    out.occupancy = (int16_t)occupancyDelta;
    if (occupancyDelta != 0) {
        anyValid = true;
    }

    return anyValid;
}

bool HTTPApi::sendReading() {
    HTTPClient http;
    String url = String(_serverBase) + "/api/v1/sensor";
    Serial.printf("HTTPApi: POST %s\n", url.c_str());

    OfflineSample sample{};
    if (!readSensorsIntoSample(sample)) {
        Serial.println("HTTPApi: sendReading - no valid sensor data");
        return false;
    }

    DynamicJsonDocument doc(1024);
    doc["timestamp"] = makeIsoTimestamp();
#ifdef SENSOR_ID
    doc["sensor_id"] = SENSOR_ID;
#else
    doc["sensor_id"] = DUMMY_SENSOR_ID;
#endif

    doc["co2_last"]        = (int)sample.co2;
    doc["temperature_last"] = sample.temperature;
    doc["humidity_last"]    = sample.humidity;
    doc["tvoc_last"]        = (int)sample.tvoc;
    doc["noise_last"]       = sample.noise;
    doc["occupancy"]        = (int)sample.occupancy;

    String payload;
    serializeJson(doc, payload);

    Serial.print("HTTPApi: payload=");
    Serial.println(payload);

    http.begin(url);
    http.addHeader("Content-Type", "application/json");
    int code = http.POST(payload);

    if (code >= 200 && code < 300) {
        String body = http.getString();
        Serial.printf("HTTPApi: POST returned code=%d body=%s\n", code, body.c_str());
        http.end();
        resetOccupancyDeltaSinceReset();
        return true;
    } else {
        if (code > 0) {
            String body = http.getString();
            Serial.printf("HTTPApi: POST failed, code=%d, body=%s\n", code, body.c_str());
        } else {
            String err = HTTPClient::errorToString(code);
            Serial.printf("HTTPApi: POST failed, code=%d, err=%s\n", code, err.c_str());
        }
        http.end();
        return false;
    }
}

bool HTTPApi::sendBufferedReadings() {
    if (_offlineBuffer.empty()) {
        return false;
    }

    // Each element in the array is a single reading object with the
    // same shape as the normal /api/v1/sensor payload.
    // Newest sample is first in the array.
    DynamicJsonDocument doc(16384);
    JsonArray readings = doc.to<JsonArray>();

    size_t n = _offlineBuffer.size();
    for (size_t i = 0; i < n; ++i) {
        const OfflineSample* s = _offlineBuffer.getSample(i);
        if (!s) continue;

        JsonObject o = readings.createNestedObject();
        // Use the timestamp that was stored when the sample was taken
        o["timestamp"] = makeIsoTimestampFromUnix(s->timestamp);
#ifdef SENSOR_ID
        o["sensor_id"] = SENSOR_ID;
#else
        o["sensor_id"] = DUMMY_SENSOR_ID;
#endif
        o["co2_last"]         = (int)s->co2;
        o["temperature_last"] = s->temperature;
        o["humidity_last"]    = s->humidity;
        o["tvoc_last"]        = (int)s->tvoc;
        o["noise_last"]       = s->noise;
        o["occupancy"]        = (int)s->occupancy;
    }

    String payload;
    serializeJson(doc, payload);

    HTTPClient http;
    String url = String(_serverBase) + "/api/v1/sensor/batch";
    Serial.printf("HTTPApi: POST %s (bulk, %u samples)\n", url.c_str(), (unsigned)n);
    http.begin(url);
    http.addHeader("Content-Type", "application/json");
    int code = http.POST(payload);

    if (code >= 200 && code < 300) {
        String body = http.getString();
        Serial.printf("HTTPApi: bulk POST returned code=%d body=%s\n", code, body.c_str());
        http.end();
        _offlineBuffer.clear();
        return true;
    } else {
        if (code > 0) {
            String body = http.getString();
            Serial.printf("HTTPApi: bulk POST failed, code=%d, body=%s\n", code, body.c_str());
        } else {
            String err = HTTPClient::errorToString(code);
            Serial.printf("HTTPApi: bulk POST failed, code=%d, err=%s\n", code, err.c_str());
        }
        http.end();
        return false;
    }
}

void HTTPApi::restoreOfflineBufferFromFlash() {
    if (_offlineBuffer.loadFromFlash()) {
        Serial.printf("HTTPApi: Restored %u offline samples from SPIFFS backup.\n",
                      (unsigned)_offlineBuffer.size());
        _lastBackupMillis = millis();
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

String HTTPApi::makeIsoTimestampFromUnix(uint32_t unixTime) {
#ifdef ARDUINO_ARCH_ESP32
    time_t t = (time_t)unixTime;
    struct tm timeinfo{};
    if (gmtime_r(&t, &timeinfo)) {
        char buf[32];
        strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &timeinfo);
        return String{buf};
    }
#endif
    char buf[32];
    snprintf(buf, sizeof(buf), "%luZ", (unsigned long)unixTime);
    return String{buf};
}

