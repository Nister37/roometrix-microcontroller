#include <Arduino.h>
#include "WiFiManager_ESP32.h"

WiFiManager_ESP32 wifi;

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println("\nStarting - WiFi manager");

    // Use library defaults / compile-time secrets for provisioning AP
    bool connected = wifi.autoConnect(nullptr, nullptr);
    if (connected) {
        Serial.printf("Connected. IP: %s\n", wifi.getLocalIP().c_str());
    } else {
        Serial.println("In AP provisioning mode.");
    }
}

void loop() {
    // In AP mode the WiFi manager hosts a web UI. Call handleClient() regularly so
    // the internal WebServer can process requests. When not in AP mode there's nothing
    // to do in this minimal example.
    if (wifi.isAPMode()) {
        wifi.handleClient();
    }
    delay(200);
}
