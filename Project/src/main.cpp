#include <Arduino.h>
#include "WiFiManager_ESP32.h"
#include "HTTPApi.h"
#include "LED_D2.h"

// The provisioning AP defaults are provided by the library (DEFAULT_PROV_AP_*) or
// by compile-time secrets in `secrets.h` (optional). Mains should not include secrets.h.

WiFiManager_ESP32 wifi;
HTTPApi* api = nullptr;
LED_D2 led;

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println("\nStarting - WiFi + HTTP API + LED");

    // Initialize LED driver (non-blocking patterns handled in loop via led.update())
    led.begin();

    // Use library defaults / compile-time secrets for provisioning AP
    bool connected = wifi.autoConnect(nullptr, nullptr);
    if (connected) {
        Serial.printf("Connected. IP: %s\n", wifi.getLocalIP().c_str());
        // Solid ON when connected
        led.setMode(LED_D2::MODE_CONNECTED);
        api = new HTTPApi(nullptr, &wifi, 80);
        api->begin();
    } else {
        Serial.println("In AP provisioning mode.");
        // Blink pattern while waiting for provisioning (or show provision failed)
        if (wifi.isAPMode()) led.setMode(LED_D2::MODE_DISCONNECTED);
    }
}

void loop() {
    // Keep LED patterns updated
    led.update();

    // Let provisioning server handle clients when in AP mode
    if (wifi.isAPMode()) wifi.handleClient();

    // Handle API requests if available
    if (api) api->handle();

    // Small sleep to yield CPU
    delay(200);
}
