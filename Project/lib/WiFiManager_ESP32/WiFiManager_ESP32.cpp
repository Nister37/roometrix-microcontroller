/**
 * @file WiFiManager_ESP32.cpp
 * @brief Implementation of WiFiManager_ESP32: WiFi connection, provisioning AP and web server.
 *
 * This file implements the methods declared in WiFiManager_ESP32.h.
 * It uses these external libraries:
 * - SPIFFS: to serve static files for the provisioning web UI (ap.html, style.css)
 * - Preferences: to read/write stored WiFi credentials persistently
 * - WiFi (ESP32 core): to manage station and softAP modes, scanning networks
 * - WebServer: a small HTTP server used for the provisioning portal
 */

#include "WiFiManager_ESP32.h"
#include <SPIFFS.h>
#include <Preferences.h>
#include "../../src/resources/ap_web.h"
#if __has_include("../../src/secrets.h")
#include "../../src/secrets.h"
#endif

WiFiManager_ESP32::WiFiManager_ESP32()
    : _connected(false), _connectStartTime(0), _apServer(nullptr), _apMode(false), _provisionFailed(false), _lastWifiCheck(0) {
}

/**
 * Connect to Wi-Fi network
 * @param ssid The SSID of the Wi-Fi network
 * @param password The password of the Wi-Fi network
 * @param timeout Connection timeout in milliseconds
 * @return True if connected, false otherwise
 */
bool WiFiManager_ESP32::connect(const char* ssid, const char* password, uint32_t timeout) {
    Serial.println("\n========================================");
    Serial.println("WiFi Manager - Connecting to network");
    Serial.println("========================================");
    Serial.printf("SSID: %s\n", ssid);

    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid, password);

    _connectStartTime = millis();

    while (WiFi.status() != WL_CONNECTED && (millis() - _connectStartTime) < timeout) {
        delay(500);
        Serial.print(".");
    }

    Serial.println();

    if (WiFi.status() == WL_CONNECTED) {
        _connected = true;
        Serial.println("✓ Connected to Wi-Fi!");
        printNetworkInfo();
        return true;
    } else {
        _connected = false;
        Serial.println("✗ Failed to connect to Wi-Fi!");
        return false;
    }
}

/**
 * Start Access Point mode
 * @param ssid The SSID for the Access Point
 * @param password The password for the Access Point, optional
 * @return True if Access Point started, false otherwise
 */
bool WiFiManager_ESP32::startAP(const char* ssid, const char* password) {
    Serial.println("\n========================================");
    Serial.println("WiFi Manager - Access Point mode");
    Serial.println("========================================");
    Serial.printf("SSID: %s\n", ssid);

    bool success;
    if (password != nullptr && strlen(password) > 0) {
        success = WiFi.softAP(ssid, password);
    } else {
        success = WiFi.softAP(ssid);
    }

    if (success) {
        Serial.println("✓ Access Point started!");
        Serial.printf("IP Address: %s\n", WiFi.softAPIP().toString().c_str());
        return true;
    } else {
        Serial.println("✗ Failed to start Access Point!");
        return false;
    }
}

/**
 * Initialize Access Point with given SSID and password
 * @param ssid The SSID for the Access Point
 * @param password The password for the Access Point, optional
 * @return True if Access Point initialized, false otherwise
 */
bool WiFiManager_ESP32::initAP(const char* ssid, const char* password) {
    bool ok = startAP(ssid, password);
    if (ok) {
        showMacAddress();
    }
    return ok;
}

/**
 * Start the configuration portal (Access Point + web server)
 * @param ssid The SSID for the Access Point
 * @param password The password for the Access Point, optional
 * @return True if configuration portal started, false otherwise
 */
bool WiFiManager_ESP32::startConfigPortal(const char* ssid, const char* password) {
    if (!initAP(ssid, password)) return false;

    if (!_apServer) {
        _apServer = new WebServer(80);
    }

    // register handlers
    _apServer->on("/", HTTP_GET, [this]() { this->apHandleRoot(); });
    _apServer->on("/style.css", HTTP_GET, [this]() { this->apHandleStyle(); });
    _apServer->on("/nets", HTTP_GET, [this]() { this->apHandleNets(); });
    _apServer->on("/save", HTTP_POST, [this]() { this->apHandleSave(); });

    _apServer->begin();
    _apMode = true;
    Serial.println("Config server running at http://192.168.4.1/");
    return true;
}

void WiFiManager_ESP32::handleClient() {
    if (_apServer && _apMode) {
        _apServer->handleClient();
    }
}

/**
 * Stop the configuration portal, disconnecting the Access Point and stopping the web server
 */
void WiFiManager_ESP32::stopConfigPortal() {
    if (_apServer) {
        _apServer->stop();
        delete _apServer;
        _apServer = nullptr;
    }
    if (_apMode) {
        WiFi.softAPdisconnect(true);
        _apMode = false;
    }
}

/**
 * Check if the device is connected to a Wi-Fi network
 * @return True if connected, false otherwise
 */
bool WiFiManager_ESP32::isConnected() {
    _connected = (WiFi.status() == WL_CONNECTED);
    return _connected;
}

/**
 * Check if the device is in Access Point mode
 * @return True if in Access Point mode, false otherwise
 */
bool WiFiManager_ESP32::isAPMode() {
    return _apMode;
}

/**
 * Get the local IP address of the device
 * @return The local IP address as a string
 */
String WiFiManager_ESP32::getLocalIP() {
    if (isConnected()) {
        return WiFi.localIP().toString();
    }
    return "0.0.0.0";
}

/**
 * Get the RSSI (signal strength) of the connected Wi-Fi network
 * @return The RSSI value in dBm
 */
int WiFiManager_ESP32::getRSSI() {
    if (isConnected()) {
        return WiFi.RSSI();
    }
    return 0;
}

/**
 * Get the SSID of the connected Wi-Fi network
 * @return The SSID as a string
 */
String WiFiManager_ESP32::getSSID() {
    if (isConnected()) {
        return WiFi.SSID();
    }
    return "";
}

/**
 * Get the MAC address of the device
 * @return The MAC address as a string
 */
String WiFiManager_ESP32::getMacAddress() {
    return WiFi.macAddress();
}

/**
 * Show the MAC address in the serial monitor
 */
void WiFiManager_ESP32::showMacAddress() {
    String mac = WiFi.macAddress();
    Serial.printf("MAC Address: %s\n", mac.c_str());
}

/**
 * Disconnect from the current Wi-Fi network
 */
void WiFiManager_ESP32::disconnect() {
    WiFi.disconnect();
    _connected = false;
    Serial.println("WiFi disconnected");
}

/**
 * Print information about the connected Wi-Fi network
 */
void WiFiManager_ESP32::printNetworkInfo() {
    if (isConnected()) {
        Serial.println("----------------------------------------");
        Serial.printf("SSID: %s\n", WiFi.SSID().c_str());
        Serial.printf("IP Address: %s\n", WiFi.localIP().toString().c_str());
        Serial.printf("Subnet Mask: %s\n", WiFi.subnetMask().toString().c_str());
        Serial.printf("Gateway: %s\n", WiFi.gatewayIP().toString().c_str());
        Serial.printf("DNS: %s\n", WiFi.dnsIP().toString().c_str());
        Serial.printf("MAC Address: %s\n", WiFi.macAddress().c_str());
        Serial.printf("RSSI: %d dBm\n", WiFi.RSSI());
        Serial.println("----------------------------------------");
    }
}

// ===== AP handlers implementation =====
/**
 * Handle the root URL (/) request in Access Point mode
 */
void WiFiManager_ESP32::apHandleRoot() {
    // Prefer gzipped resource if available
    if (SPIFFS.exists("/resources/ap.html.gz")) {
        File f = SPIFFS.open("/resources/ap.html.gz", "r");
        if (f) { _apServer->sendHeader("Content-Encoding", "gzip"); _apServer->streamFile(f, "text/html"); f.close(); return; }
    }

    if (SPIFFS.exists("/resources/ap.html")) {
        File f = SPIFFS.open("/resources/ap.html", "r");
        if (f) { _apServer->streamFile(f, "text/html"); f.close(); return; }
    }
    _apServer->send(200, "text/html", ap_html);
}

/**
 * Handle the request for the CSS file (/style.css) in Access Point mode
 */
void WiFiManager_ESP32::apHandleStyle() {
    // Prefer gzipped css if available
    if (SPIFFS.exists("/resources/style.css.gz")) {
        File f = SPIFFS.open("/resources/style.css.gz", "r");
        if (f) { _apServer->sendHeader("Content-Encoding", "gzip"); _apServer->streamFile(f, "text/css"); f.close(); return; }
    }

    if (SPIFFS.exists("/resources/style.css")) {
        File f = SPIFFS.open("/resources/style.css", "r");
        if (f) { _apServer->streamFile(f, "text/css"); f.close(); return; }
    }
    _apServer->send(200, "text/css", style_css);
}

/**
 * Handle the request for available networks (/nets) in Access Point mode
 */
void WiFiManager_ESP32::apHandleNets() {
    int n = WiFi.scanNetworks();
    String nets;
    for (int i = 0; i < n; ++i) {
        String s = WiFi.SSID(i);
        if (s.length() > 0) nets += "<option value=\"" + s + "\">";
    }
    WiFi.scanDelete();
    _apServer->send(200, "text/plain", nets);
}

/**
 * Handle the save action (/save) in Access Point mode
 */
void WiFiManager_ESP32::apHandleSave() {
    if (!_apServer->hasArg("ssid")) {
        _apServer->send(400, "text/plain", "Missing parameter: ssid");
        return;
    }
    String ssid = _apServer->arg("ssid");
    String pass = _apServer->arg("pass");

    Preferences prefs;
    prefs.begin("wifi", false);
    prefs.putString("ssid", ssid);
    prefs.putString("pass", pass);
    prefs.putBool("just_provisioned", true);
    prefs.end();

    _apServer->send(200, "text/html", "<html><body><h3>Saved. Restarting...</h3></body></html>");
    delay(1000);
    ESP.restart();
}

/**
 * Automatically connect to Wi-Fi network or start provisioning portal if failed
 * @param apSSID The SSID for the Access Point (provisioning mode)
 * @param apPass The password for the Access Point (provisioning mode)
 * @return True if connected to Wi-Fi, false if in provisioning mode
 */
bool WiFiManager_ESP32::autoConnect(const char* apSSID, const char* apPass) {
    Preferences prefs;
    prefs.begin("wifi", false);
    String storedSSID = prefs.getString("ssid", "");
    String storedPass = prefs.getString("pass", "");
    bool justProvisioned = prefs.getBool("just_provisioned", false);
    prefs.end();

    _provisionFailed = false;

    // 1) try stored credentials
    if (storedSSID.length() > 0) {
        Serial.printf("Found stored SSID: %s\n", storedSSID.c_str());
        if (connect(storedSSID.c_str(), storedPass.c_str(), 15000)) {
            Serial.printf("Connected: %s, IP: %s\n", storedSSID.c_str(), getLocalIP().c_str());
            _provisionFailed = false;
            return true;
        } else {
            Serial.println("Failed to connect to stored WiFi.");
            if (justProvisioned) {
                // mark provisioning failed and clear the flag
                _provisionFailed = true;
                prefs.begin("wifi", false);
                prefs.putBool("just_provisioned", false);
                prefs.end();
            }
        }
    }

    // 2) try compile-time secrets
// Provisioning AP defaults from secrets.h (allow override in secrets)
//
// Simplified macro block: if `secrets.h` does not define any of these symbols,
// we set them to an empty string. This allows safe compilation without embedding
// sensitive credentials in the repo, and treats an empty string as "no value"
// (for example: an open AP when the password is empty).
#ifndef WIFI_SSID
#define WIFI_SSID ""
#endif
#ifndef WIFI_PASSWORD
#define WIFI_PASSWORD ""
#endif
#ifndef PROV_AP_SSID
#define PROV_AP_SSID ""
#endif
#ifndef PROV_AP_PASS
#define PROV_AP_PASS ""
#endif

// Final compile-time fallback defaults for provisioning AP when nothing is set
// (moved to library header as DEFAULT_PROV_AP_SSID / DEFAULT_PROV_AP_PASS)

/*
 * Compile-time secrets fallback
 * ----------------------------
 * The code supports optional compile-time credentials provided via `src/secrets.h`.
 * Each symbol below may be defined in `secrets.h` (for local/dev builds). If a symbol
 * is not defined, we set it to an empty string so the runtime logic can treat it as
 * "not provided" and fall back to other sources (Preferences, caller args, then defaults).
 *
 * Keep these guards: they avoid compile errors when `secrets.h` is missing and make the
 * intention explicit. Do NOT put real credentials into the repository; keep `secrets.h`
 * in .gitignore and provide a `secrets.example.h` if desired.
 */

    // Copy compile-time macros into runtime pointers. We only need to test the first
    // character to know if a value was provided; macros are defined to an empty string
    // when not set, so the pointer is always non-null and only the first-char check
    // is meaningful.
    const char* compileWifiSsid = WIFI_SSID;
    const char* compileWifiPass = WIFI_PASSWORD;
    const char* compileProvSsid = PROV_AP_SSID;
    const char* compileProvPass = PROV_AP_PASS;

    // If a compile-time WiFi SSID was provided (non-empty), try it.
    if (compileWifiSsid[0] != '\0') {
        Serial.printf("Trying WiFi from secrets.h: %s\n", compileWifiSsid);
        if (connect(compileWifiSsid, compileWifiPass, 15000)) {
            _provisionFailed = false;
            return true;
        } else {
            Serial.println("Failed to connect with secrets.h credentials.");
        }
    }

    // 3) fallback: start provisioning portal (AP + webserver)
    Serial.println("No valid WiFi - starting AP mode.");
    // If caller did not supply AP credentials, allow compile-time secrets to provide them,
    // otherwise use final defaults.
    const char* portalSsid = (apSSID && apSSID[0] != '\0') ? apSSID
                              : (compileProvSsid[0] != '\0' ? compileProvSsid : DEFAULT_PROV_AP_SSID);
    const char* portalPass = (apPass && apPass[0] != '\0') ? apPass
                              : (compileProvPass[0] != '\0' ? compileProvPass : DEFAULT_PROV_AP_PASS);
    startConfigPortal(portalSsid, portalPass);
    return false;
}

/**
 * Handle reconnection to Wi-Fi network if disconnected
 * @param now Current time in milliseconds
 * @param intervalMs Reconnection check interval in milliseconds
 * @return True if reconnected, false otherwise
 */
bool WiFiManager_ESP32::handleReconnect(unsigned long now, unsigned long intervalMs) {
    if ((now - _lastWifiCheck) < intervalMs) return false;
    _lastWifiCheck = now;

    if (isConnected()) return false;

    Serial.println("WiFi disconnected - reconnecting...");

    Preferences prefs;
    prefs.begin("wifi", false);
    String s = prefs.getString("ssid", "");
    String p = prefs.getString("pass", "");
    prefs.end();

    if (s.length() > 0) {
        if (connect(s.c_str(), p.c_str(), 10000)) {
            Serial.println("Reconnected.");
            _provisionFailed = false;
            return true;
        }
    }
    return false;
}

/**
 * Check if the last provisioning attempt failed
 * @return True if provisioning failed, false otherwise
 */
bool WiFiManager_ESP32::isProvisionFailed() {
    return _provisionFailed;
}
