#ifndef WIFIMANAGER_ESP32_H
#define WIFIMANAGER_ESP32_H

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>

// Library-level provisioning AP defaults
// These defaults are used when no runtime source (Preferences), compile-time
// secrets (secrets.h) or caller-supplied AP SSID/password are available.
// Keep defaults inside the library so mains do not need to provide fallback values.
#ifndef DEFAULT_PROV_AP_SSID
#define DEFAULT_PROV_AP_SSID "Roometrix"
#endif
#ifndef DEFAULT_PROV_AP_PASS
#define DEFAULT_PROV_AP_PASS "ConfigureME"
#endif

/**
 * @file WiFiManager_ESP32.h
 * @brief WiFi manager and provisioning portal for ESP32.
 *
 * This header declares WiFiManager_ESP32 which encapsulates:
 * - connecting to WiFi using stored credentials (Preferences)
 * - optional fallback to compile-time credentials (secrets.h)
 * - provisioning Access Point (AP) + simple web server to collect WiFi credentials
 * - periodic reconnect attempts
 *
 * Third-party libraries used and purpose:
 * - <WiFi.h> : ESP32 WiFi stack (connecting, softAP, scanning networks, RSSI)
 * - <WebServer.h> : lightweight HTTP server used for provisioning portal
 * - <Preferences.h> (used in implementation) : persistent key/value storage in flash
 * - <SPIFFS.h> (used in implementation) : serve static files from SPIFFS filesystem
 *
 * All public methods are documented. This class keeps main application code small by
 * handling WiFi lifecycle and provisioning UI internally.
 */

/**
 * @class WiFiManager_ESP32
 * @brief Manages WiFi connection and provisioning portal for ESP32.
 *
 * Usage example (in main):
 * @code
 * WiFiManager_ESP32 wifi;
 * if (wifi.autoConnect("AP_SSID", "AP_PASS")) {
 *   // connected to WiFi (STA)
 * } else {
 *   // provisioning portal started (AP)
 * }
 *
 * // In loop():
 * if (wifi.isAPMode()) wifi.handleClient();
 * wifi.handleReconnect(millis(), 30000);
 * @endcode
 */
class WiFiManager_ESP32 {
public:
    /** Construct a WiFiManager instance. */
    WiFiManager_ESP32();

    /**
     * @brief Connect to a WiFi network (blocking up to timeout).
     * @param ssid Network SSID
     * @param password Network password (nullptr or empty for open networks)
     * @param timeout Timeout in milliseconds to wait for connection
     * @return true if connected, false otherwise
     */
    bool connect(const char* ssid, const char* password, uint32_t timeout = 10000);

    /**
     * @brief Start a simple Access Point (softAP) with optional password.
     * @return true if AP started successfully
     */
    bool startAP(const char* ssid, const char* password = nullptr);

    /**
     * @brief Convenience: start AP and perform post-start actions (e.g. print MAC).
     */
    bool initAP(const char* ssid, const char* password = nullptr);

    /**
     * @brief Start provisioning portal: AP + internal WebServer to collect WiFi creds.
     * The server will serve files from SPIFFS if present (e.g. /resources/ap.html).
     * @return true if portal started.
     */
    bool startConfigPortal(const char* ssid, const char* password = nullptr);

    /**
     * @brief Call in main loop when in AP mode to handle web server clients.
     */
    void handleClient();

    /**
     * @brief Stop the provisioning portal and tear down AP/server.
     */
    void stopConfigPortal();

    /**
     * @brief High-level automatic WiFi setup.
     * Attempts: 1) Preferences-stored creds, 2) compile-time secrets, 3) fallback AP portal.
     * @param apSSID provisioning AP SSID
     * @param apPass provisioning AP password
     * @return true if device is connected to WiFi (STA mode) after the call
     */
    bool autoConnect(const char* apSSID, const char* apPass);

    /**
     * @brief Periodic reconnect handler. Call from loop with current millis().
     * @param now current millis()
     * @param intervalMs minimum interval between reconnect attempts
     * @return true if a reconnection succeeded
     */
    bool handleReconnect(unsigned long now, unsigned long intervalMs);

    /** @brief Returns true if the last provisioning attempt failed. */
    bool isProvisionFailed();

    /** @brief Returns true if WiFi is currently connected (STA). */
    bool isConnected();

    /** @brief Get local IP string or "0.0.0.0" if not connected. */
    String getLocalIP();

    /** @brief Get WiFi RSSI (signal strength) or 0 if not connected. */
    int getRSSI();

    /** @brief Get connected SSID or empty string. */
    String getSSID();

    /** @brief Get WiFi MAC address string. */
    String getMacAddress();

    /** @brief Print MAC address to Serial for debugging. */
    void showMacAddress();

    /** @brief Disconnect from WiFi (STA). */
    void disconnect();

    /** @brief Print network info to Serial (IP, gateway, DNS, RSSI). */
    void printNetworkInfo();

    /** @brief Return true if provisioning AP server is active. */
    bool isAPMode();

private:
    bool _connected;              ///< cached connection state
    unsigned long _connectStartTime; ///< time when connect() started

    WebServer* _apServer;         ///< internal provisioning web server (allocated on demand)
    bool _apMode;                 ///< true when AP provisioning portal is active

    bool _provisionFailed;        ///< true if last provisioning attempt failed
    unsigned long _lastWifiCheck; ///< last time reconnect check ran

    /** @name Internal AP handlers
     *  Internal handler methods for the provisioning web server. These are
     *  bound to endpoints like "/", "/nets", "/save".
     */
    void apHandleRoot();
    void apHandleStyle();
    void apHandleNets();
    void apHandleSave();
};

#endif // WIFIMANAGER_ESP32_H
