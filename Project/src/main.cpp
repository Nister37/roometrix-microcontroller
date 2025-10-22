#include <Arduino.h>
#include <SPIFFS.h>

#include "MHZ19C.h"
#include "INMP441.h"
#include "WiFiManager_ESP32.h"
#include "HTTPApi.h"
#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "secrets.h is required for tests: define PROV_AP_SSID/PROV_AP_PASS or WIFI_SSID/WIFI_PASSWORD"
#endif
#include "LED_D2.h"

// ===== CONFIGURATION =====
// Note: pin configuration moved into sensor libraries. Use small helper
// function below to configure pins. This keeps `setup()` focused on high-level logic.
#define READ_INTERVAL 5000
#define WIFI_RECONNECT_INTERVAL 30000

// ===== OBJECTS =====
MHZ19C* mhz = nullptr;
INMP441 mic;
WiFiManager_ESP32 wifiManager;
HTTPApi* api = nullptr;
LED_D2 led;

bool apMode = false;
unsigned long lastReadTime = 0;
unsigned long lastWifiCheck = 0;

// ===== SETUP =====
void setup() {
    Serial.begin(115200);
    delay(500);
    Serial.println("\n=== ESP32 - MH-Z19C + INMP441 ===\n");

    // Initialize MH-Z19C object
    mhz = new MHZ19C(&Serial2);
    // Use library init wrappers which set pins and begin
    mhz->init();

    // Initialize INMP441 via its init() which sets default pins then begins
    mic.init();
    Serial.println("# INMP441 SPL ready");

    // Initialize SPIFFS
    if (!SPIFFS.begin(true)) Serial.println("SPIFFS mount failed!");
    else Serial.println("SPIFFS mounted.");

    // Initialize LED
    led.begin();

    // High-level WiFi setup delegated to WiFiManager (tries prefs, secrets.h, fallback AP)
    bool connected = wifiManager.autoConnect(nullptr, nullptr);
    if (connected) {
        led.setMode(LED_D2::MODE_CONNECTED);
        api = new HTTPApi(mhz, &wifiManager, 80);
        api->begin();
    } else {
        // If not connected, WiFiManager started AP portal; set LED according to provision outcome
        if (wifiManager.isAPMode()) {
            led.setMode(wifiManager.isProvisionFailed() ? LED_D2::MODE_PROVISION_FAILED : LED_D2::MODE_DISCONNECTED);
            apMode = true;
        } else {
            led.setMode(LED_D2::MODE_DISCONNECTED);
        }
    }

    Serial.println("Initialization complete.");
}

// ===== LOOP =====
void loop() {
    unsigned long now = millis();
    led.update();

    if (wifiManager.isAPMode()) {
        wifiManager.handleClient();
        return;
    }

    if (api) api->handle();

    // WiFi reconnect check — delegated to WiFiManager
    if (wifiManager.handleReconnect(now, WIFI_RECONNECT_INTERVAL)) {
        // Reconnected
        led.setMode(LED_D2::MODE_CONNECTED);
        if (!api) {
            api = new HTTPApi(mhz, &wifiManager, 80);
            api->begin();
        }
    }

    // ===== SENSOR READINGS =====
    if (now - lastReadTime >= READ_INTERVAL) {
        lastReadTime = now;
        Serial.println("----------------------------------------");
        Serial.printf("Time: %lu s\n", now / 1000);

        if (mhz->isWarming()) {
            const unsigned long WARMUP_MS = 5000UL;
            unsigned long elapsed = now;
            unsigned long remaining = (elapsed < WARMUP_MS) ? (WARMUP_MS - elapsed) / 1000 : 0;
            Serial.printf("MH-Z19C warming up: %lu s remaining\n", remaining);
        } else {
            int co2 = mhz->getCO2();
            int temp = mhz->getTemperature();

            if (co2 >= 0) Serial.printf("CO2: %d ppm\n", co2);
            else          Serial.println("CO2: Read error");

            if (temp > -999) Serial.printf("Temperature: %d°C\n", temp);
            else             Serial.println("Temperature: Read error");

        }

        float spl;
        if (mic.readSPL(spl)) {
            Serial.printf("SPL: %.2f dB\n", spl);
        }

        if (wifiManager.isConnected()) {
            Serial.printf("WiFi: Connected, IP: %s, RSSI: %d dBm\n",
                          wifiManager.getLocalIP().c_str(), wifiManager.getRSSI());
        } else Serial.println("WiFi: Disconnected");

        Serial.println("----------------------------------------\n");
    }
}
