#ifndef HTTPAPI_H
#define HTTPAPI_H

#include <Arduino.h>
#include <WebServer.h>

// Forward declarations to avoid requiring headers here
class MHZ19C;
class WiFiManager_ESP32;

/**
 * @file HTTPApi.h
 * @brief Minimal HTTP REST API for exposing sensor and WiFi status and actions.
 *
 * The HTTPApi class wraps a WebServer instance and registers a few
 * lightweight endpoints that allow remote monitoring and simple control
 * (e.g. triggering sensor calibration).
 *
 * External libraries used:
 * - WebServer (ESP32 core) for HTTP handling
 * - ArduinoJson (used in implementation) for JSON serialization
 */
class HTTPApi {
public:
    /**
     * @brief Construct the HTTP API wrapper.
     * @param sensor Pointer to MHZ19C sensor instance (may be nullptr if sensor not present)
     * @param wifi Pointer to WiFiManager_ESP32 instance used for WiFi status
     * @param port TCP port to listen on (default 80)
     *
     * The constructor stores the pointers and initializes the internal WebServer
     * instance bound to the provided port. Handlers are registered in begin().
     */
    HTTPApi(MHZ19C* sensor, WiFiManager_ESP32* wifi, uint16_t port = 80);

    /**
     * @brief Register HTTP handlers and start the internal WebServer.
     *
     * Call this after WiFi is connected (or when you want the API to be available).
     */
    void begin();

    /**
     * @brief Process incoming HTTP clients.
     *
     * Call this from the main loop to allow the server to handle requests.
     */
    void handle();

private:
    MHZ19C* _sensor;                ///< optional pointer to CO2 sensor
    WiFiManager_ESP32* _wifi;       ///< pointer to WiFi manager for network info
    WebServer _server;              ///< internal HTTP server instance

    /**
     * @brief Handler for GET /api/status
     *
     * Builds a small JSON document with sensor values (co2, temperature, warming)
     * and WiFi information (connected, ip, rssi) and sends it with content-type
     * application/json.
     */
    void handleStatus();

    /**
     * @brief Handler for POST /api/calibrate
     *
     * Triggers sensor calibration (calibrateZero) when a sensor is available.
     * Returns a JSON result: {"result":"ok"} on success or
     * {"result":"no-sensor"} with HTTP 500 if no sensor is attached.
     */
    void handleCalibrate();

    /**
     * @brief Generic not-found handler that returns HTTP 404.
     */
    void handleNotFound();
};

#endif // HTTPAPI_H
