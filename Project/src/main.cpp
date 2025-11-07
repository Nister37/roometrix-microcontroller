#include <Arduino.h>
#include <SPIFFS.h>
#include <Wire.h>

#include "MHZ19C.h"
#include "ENS160.h"
#include "AHT2x.h"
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
#define READ_INTERVAL 5000
#define WIFI_RECONNECT_INTERVAL 30000

// ===== OBJECTS =====
MHZ19C* mhz = nullptr;
ENS160* ens160 = nullptr;
AHT2x* aht2x = nullptr;
INMP441 mic;
WiFiManager_ESP32 wifiManager;
HTTPApi* api = nullptr;
LED_D2 led;

// Keep a small compile-time reference to SERVER_HOST/PORT so static analysis
// recognizes that including secrets.h is intentional. These are compile-time
// constants only and do not change runtime behavior.
#if defined(SERVER_HOST)
static constexpr const char* cfg_server_host = SERVER_HOST;
#else
static constexpr const char* cfg_server_host = "";
#endif
#if defined(SERVER_PORT)
static constexpr int cfg_server_port = SERVER_PORT;
#else
static constexpr int cfg_server_port = 0;
#endif

unsigned long lastReadTime = 0;

// ===== SETUP =====
void setup() {
    Serial.begin(115200);
    delay(500);
    Serial.println("\n=== ESP32 - MH-Z19C + ENS160 + AHT21 + INMP441 ===\n");

    // Initialize MH-Z19C (CO2 sensor via UART)
    mhz = new MHZ19C(&Serial2);
    mhz->init();
    Serial.println("# MH-Z19C ready");

    // Initialize I2C for ENS160 and AHT21
    Wire.begin(ENS160_I2C_SDA, ENS160_I2C_SCL);
    Wire.setClock(ENS160_I2C_FREQ);

    // Initialize ENS160 sensor (Air Quality)
    ens160 = new ENS160();
    ens160->init();
    Serial.println("# ENS160 ready");

    // Initialize AHT21 sensor (Temperature & Humidity)
    aht2x = new AHT2x();
    aht2x->init();
    Serial.println("# AHT21 ready");

    // Initialize INMP441
    mic.init();
    Serial.println("# INMP441 SPL ready");

    // Initialize SPIFFS
    if (!SPIFFS.begin(true)) Serial.println("SPIFFS mount failed!");
    else Serial.println("SPIFFS mounted.");

    // Initialize LED
    led.begin();

    // WiFi setup
    bool connected = wifiManager.autoConnect(nullptr, nullptr);
    if (connected) {
        led.setMode(LED_D2::MODE_CONNECTED);
        String serverBase = String("http://") + String(SERVER_HOST) + ":" + String(SERVER_PORT);
        configTime(0, 0, "pool.ntp.org", "time.nist.gov");
        struct tm timeinfo{};
        unsigned long tstart = millis();
        while (!getLocalTime(&timeinfo) && (millis() - tstart) < 2000) {
            delay(200);
        }
        api = new HTTPApi(mhz, ens160, aht2x, &wifiManager, serverBase, 80);
        api->setMicrophone(&mic);
        api->begin();
    } else {
        if (wifiManager.isAPMode()) {
            led.setMode(wifiManager.isProvisionFailed() ? LED_D2::MODE_PROVISION_FAILED : LED_D2::MODE_DISCONNECTED);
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

    // WiFi reconnect check
    if (wifiManager.handleReconnect(now, WIFI_RECONNECT_INTERVAL)) {
        led.setMode(LED_D2::MODE_CONNECTED);
        if (!api) {
            String serverBase = String("http://") + String(SERVER_HOST) + ":" + String(SERVER_PORT);
            api = new HTTPApi(mhz, ens160, aht2x, &wifiManager, serverBase, 80);
            api->setMicrophone(&mic);
            api->begin();
        }
    }

    // ===== SENSOR READINGS =====
    if (now - lastReadTime >= READ_INTERVAL) {
        lastReadTime = now;
        Serial.println("========================================");
        Serial.printf("Time: %lu s\n", now / 1000);
        Serial.println("----------------------------------------");

        // Read MH-Z19C (CO2 and Temperature)
        if (mhz) {
            if (mhz->isWarming()) {
                Serial.println("MH-Z19C warming up...");
            } else {
                int co2 = mhz->getCO2();
                int temp_mhz = mhz->getTemperature();

                if (co2 >= 0) Serial.printf("CO2 (MHZ19C): %d ppm\n", co2);
                else          Serial.println("CO2 (MHZ19C): Read error");

                if (temp_mhz > -999) Serial.printf("Temperature (MHZ19C): %d°C\n", temp_mhz);
                else                 Serial.println("Temperature (MHZ19C): Read error");
            }
        }

        Serial.println("----------------------------------------");

        // Read AHT21 (Temperature and Humidity)
        if (aht2x) {
            float temperature, humidity;
            if (aht2x->readSensor(temperature, humidity)) {
                // Only humidity to console (temperature hidden)
                Serial.printf("Humidity (AHT21): %.1f%%\n", humidity);

                // Apply temperature compensation to ENS160
                if (ens160) {
                    ens160->setCompensation(temperature, humidity);
                }
            } else {
                Serial.println("Humidity (AHT21): Read error");
            }
        }

        Serial.println("----------------------------------------");

        // Read ENS160 (Air Quality) - only TVOC
        if (ens160) {
            if (ens160->isWarming()) {
                Serial.println("ENS160 warming up...");
            } else if (ens160->isDataReady()) {
                // Only TVOC to console (eCO2 and AQI hidden)
                int tvoc = ens160->getTVOC();

                if (tvoc >= 0) Serial.printf("TVOC (ENS160): %d ppb\n", tvoc);
                else           Serial.println("TVOC (ENS160): Read error");
            } else {
                Serial.println("ENS160: Data not ready (waiting for next sample)");
            }
        }

        Serial.println("----------------------------------------");

        // Read microphone (SPL)
        float spl;
        if (mic.readSPL(spl)) {
            Serial.printf("SPL: %.2f dB\n", spl);
        }

        Serial.println("----------------------------------------");

        // WiFi status
        if (wifiManager.isConnected()) {
            Serial.printf("WiFi: Connected, IP: %s, RSSI: %d dBm\n",
                          wifiManager.getLocalIP().c_str(), wifiManager.getRSSI());
        } else {
            Serial.println("WiFi: Disconnected");
        }

        Serial.println("========================================\n");
    }
}
