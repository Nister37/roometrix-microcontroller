/**
 * @file HTTPApi.cpp
 * @brief Simple HTTP REST API exposing sensor and network status.
 *
 * Implements a minimal HTTP API that exposes endpoints such as:
 *  - GET /api/status  -> returns JSON with sensor and WiFi status
 *  - POST /api/calibrate -> triggers sensor calibration
 *
 * External libraries used:
 * - WebServer (ESP32 core): lightweight HTTP server used to register handlers
 * - ArduinoJson: JSON construction and serialization
 *
 * Notes for maintainers:
 * - The API holds pointers to a sensor instance (`MHZ19C*`) and a `WiFiManager_ESP32*`.
 *   The sensor pointer may be nullptr in early development stages; handlers must
 *   guard against that.
 */

#include "HTTPApi.h"
#include "../MHZ19C/MHZ19C.h"
#include "../WiFiManager_ESP32/WiFiManager_ESP32.h"
#include <ArduinoJson.h>

HTTPApi::HTTPApi(MHZ19C* sensor, WiFiManager_ESP32* wifi, uint16_t port)
    : _sensor(sensor), _wifi(wifi), _server(port) {
}

void HTTPApi::begin() {
    _server.on("/api/status", HTTP_GET, [this]() { handleStatus(); });
    _server.on("/api/calibrate", HTTP_POST, [this]() { handleCalibrate(); });
    _server.onNotFound([this]() { handleNotFound(); });
    _server.begin();
}

void HTTPApi::handle() {
    _server.handleClient();
}

void HTTPApi::handleStatus() {
    DynamicJsonDocument doc(256);
    if (_sensor) {
        int co2 = _sensor->getCO2();
        int temp = _sensor->getTemperature();
        bool warming = _sensor->isWarming();
        doc["co2"] = co2;
        doc["temperature"] = temp;
        doc["warming"] = warming;
    }
    if (_wifi) {
        doc["wifi_connected"] = _wifi->isConnected();
        doc["ip"] = _wifi->getLocalIP();
        doc["rssi"] = _wifi->getRSSI();
    }
    String out;
    serializeJson(doc, out);
    _server.send(200, "application/json", out);
}

void HTTPApi::handleCalibrate() {
    if (_sensor) {
        _sensor->calibrateZero();
        _server.send(200, "application/json", "{\"result\":\"ok\"}");
    } else {
        _server.send(500, "application/json", "{\"result\":\"no-sensor\"}");
    }
}

void HTTPApi::handleNotFound() {
    _server.send(404, "text/plain", "Not Found");
}
