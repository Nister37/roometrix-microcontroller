#include <Arduino.h>
#include "WiFiManager_ESP32.h"
#include "HTTPApi.h"
#include "LED_D2.h"
#include "MHZ19C.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "secrets.h is required for tests: define PROV_AP_SSID/PROV_AP_PASS or WIFI_SSID/WIFI_PASSWORD"
#endif

// The provisioning AP defaults are provided by the library (DEFAULT_PROV_AP_*) or
// by compile-time secrets in `secrets.h`.

WiFiManager_ESP32 wifi;
HTTPApi* api = nullptr;
LED_D2 led;
MHZ19C* mhz = nullptr;

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println("\nStarting - WiFi + HTTP API + LED + MHZ19C");

    led.begin();

    // Initialize MH-Z19C on Serial2 using library convenience init()
    mhz = new MHZ19C(&Serial2);
    mhz->init();

    // Use library defaults / compile-time secrets for provisioning AP
    bool connected = wifi.autoConnect(nullptr, nullptr);
    if (connected) {
        Serial.printf("Connected. IP: %s\n", wifi.getLocalIP().c_str());
        led.setMode(LED_D2::MODE_CONNECTED);
        api = new HTTPApi(mhz, &wifi, 80);
        api->begin();
    } else {
        Serial.println("In AP provisioning mode.");
        if (wifi.isAPMode()) led.setMode(LED_D2::MODE_DISCONNECTED);
    }
}

void loop() {
    // LED background updates
    led.update();

    // If in AP mode, let the provisioning web server handle clients
    if (wifi.isAPMode()) wifi.handleClient();

    // Handle API if active
    if (api) api->handle();

    // Debug: print sensor values every 5 seconds
    static unsigned long last = 0;
    unsigned long now = millis();
    if (now - last >= 5000) {
        last = now;
        if (mhz) {
            if (mhz->isWarming()) {
                Serial.println("MH-Z19C warming up...");
            } else {
                int co2 = mhz->getCO2();
                int t = mhz->getTemperature();
                Serial.printf("CO2: %d ppm, Temp: %d C\n", co2, t);
            }
        }
    }
    delay(50);
}
