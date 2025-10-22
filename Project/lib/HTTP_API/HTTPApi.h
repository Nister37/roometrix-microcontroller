#ifndef HTTPAPI_H
#define HTTPAPI_H

#include <Arduino.h>

// Forward declarations to avoid requiring headers here
class MHZ19C;
class WiFiManager_ESP32;
class INMP441;

/**
 * @file HTTPApi.h
 * @brief Lightweight HTTP client used by the device to send data to a Data Collector
 *
 * This class implements a small state machine that follows the sequence requested
 * by the Data Collector API documentation:
 *  1) Ping the server (GET /api/v1/sensor/ping) until a 200 OK is received (retry every 10s)
 *  2) POST a single sensor reading to /api/v1/sensor and wait for 200 OK
 *     - if POST fails, go back to step (1)
 *  3) On success, wait 30s and repeat from step (1)
 *
 * The public interface keeps the same methods used in `main.cpp`: constructor,
 * `begin()` and `handle()` so integration is minimal. The class uses the
 * provided `MHZ19C*` sensor pointer to fill CO2/temperature values. Missing
 * fields are replaced by dummy constants as required.
 */
class HTTPApi {
public:
    /**
     * @brief Construct the HTTP API client.
     * @param sensor Pointer to MHZ19C sensor instance (may be nullptr)
     * @param wifi Pointer to WiFiManager_ESP32 used for network state
     * @param port Unused for client mode; kept for backwards compatibility with existing calls
     */
    HTTPApi(MHZ19C* sensor, WiFiManager_ESP32* wifi, uint16_t port = 80);

    /**
     * @brief Construct the HTTP API client with explicit server base URL.
     * @param serverBase Full base URL (e.g. "http://192.168.1.100:8080")
     */
    HTTPApi(MHZ19C* sensor, WiFiManager_ESP32* wifi, String serverBase, uint16_t port = 80);

    /**
     * @brief Initialize internal state. Call once after object creation.
     */
    void begin();

    /**
     * @brief Periodic handler that must be called from the main loop.
     *
     * The handler drives the ping/post state machine and performs network requests
     * when timers expire.
     */
    void handle();

    /**
     * @brief Provide microphone instance so HTTPApi can include measured noise level in payloads.
     * @param mic Pointer to INMP441 instance (may be nullptr)
     */
    void setMicrophone(INMP441* mic) { _mic = mic; }

private:
    MHZ19C* _sensor;                ///< optional pointer to CO2 sensor
    WiFiManager_ESP32* _wifi;       ///< pointer to WiFi manager for network info
    INMP441* _mic;                  ///< optional pointer to microphone for SPL (noise) readings

    // State machine for ping -> send sequence
    enum State { STATE_PING, STATE_SEND };
    State _state;

    // Timing control (milliseconds)
    unsigned long _lastActionMillis;
    unsigned long _pingIntervalMs;  // retry ping every 10s when pinging
    unsigned long _sendIntervalMs;  // cycle every 30s after successful send

    // Server base URL (default can be changed in the implementation)
    String _serverBase;

    // Next delay before performing the next action (ms)
    unsigned long _nextDelayMs;

    // Helper actions
    bool doPing();                 ///< perform GET /api/v1/sensor/ping
    bool sendReading();            ///< perform POST /api/v1/sensor with JSON payload
    String makeIsoTimestamp();     ///< produce ISO-8601 UTC timestamp
};

#endif // HTTPAPI_H
