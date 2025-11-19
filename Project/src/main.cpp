#include <Arduino.h>
#include <SPIFFS.h>
#include <Wire.h>
#include <Preferences.h>

#include "MHZ19C.h"
#include "ENS160.h"
#include "AHT2x.h"
#include "INMP441.h"
#include "WiFiManager_ESP32.h"
#include "HTTPApi.h"
#include "OfflineBuffer.h"
#include "PeopleCounter.h"
#include "resources/ap_web.h"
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
people_counter::PeopleCounter peopleCounter;

// Track last time we printed a full sensor/occupancy status block
static unsigned long lastReadTime = 0;

// Global accessors used by HTTPApi to fetch occupancy information.
// Returns the current estimated number of people inside the monitored area.
int32_t getCurrentOccupancy() {
    return peopleCounter.currentOccupancy();
}
// Returns the net occupancy change (enter - exit) since the last successful
// HTTP POST. Positive means more entries than exits; negative means more
// exits than entries.
int32_t getOccupancyDeltaSinceReset() {
    return peopleCounter.occupancyDeltaSinceReset();
}
// Resets the cumulative occupancy delta used for HTTP reporting.
void resetOccupancyDeltaSinceReset() {
    peopleCounter.resetOccupancyDeltaSinceReset();
}

// ===== SETUP =====
void setup() {
    Serial.begin(115200);
    delay(500);
    Serial.println("\n=== ESP32 - MH-Z19C + ENS160 + AHT21 + INMP441 ===\n");

    // Extra startup delay to test power-up sequencing issues on power bank.
    // Increase/decrease as needed while debugging.
    delay(3000);
    Serial.println("[BOOT] Startup delay complete, initializing sensors...");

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

    // Initialize PeopleCounter
    people_counter::PeopleCounter::Config counterCfg;
    counterCfg.sdaPin = 22;
    counterCfg.sclPin = 21;
    counterCfg.xshutLeftPin = 18;
    counterCfg.xshutRightPin = 19;
    counterCfg.leftIsOutside = true;
    counterCfg.sensorMode = 0; // both sensors
    counterCfg.prefsNamespace = "doorcntr";
    counterCfg.logPath = "/session.txt";

    auto counterResult = peopleCounter.begin(counterCfg);
    if (counterResult == people_counter::PeopleCounter::Result::Ok) {
        Serial.println("# PeopleCounter ready");

        // Enable verbose occupancy-debug logging (per ENTER/EXIT event)
        peopleCounter.setDebugEnabled(true);

        // Check if calibration is needed (after erase_flash or first boot)
        // If userThreshold is still at default (-1) and baselines are defaults (1000mm),
        // it indicates sensors need calibration
        Preferences prefs;
        prefs.begin("doorcntr", true);
        bool hasCalibration = prefs.isKey("baseL") && prefs.isKey("baseR");
        prefs.end();

        if (!hasCalibration) {
            Serial.println("\n==============================================");
            Serial.println("   ToF SENSORS CALIBRATION REQUIRED");
            Serial.println("==============================================");
            Serial.println("The sensors need to be calibrated.");
            Serial.println("Please ensure the doorway is CLEAR.");
            Serial.println("Calibration will start in 5 seconds...");
            Serial.println("==============================================\n");

            // Use GPIO directly for calibration blinking (LED_D2 pin is GPIO 2)
            const int ledPin = 2;
            pinMode(ledPin, OUTPUT);

            // Blink LED every 250ms during countdown
            for (int i = 5; i > 0; i--) {
                Serial.printf("Starting calibration in %d seconds...\n", i);
                for (int j = 0; j < 4; j++) {  // 4 blinks per second
                    digitalWrite(ledPin, HIGH);
                    delay(125);
                    digitalWrite(ledPin, LOW);
                    delay(125);
                }
            }

            Serial.println("\n>>> Starting 15-second calibration <<<");
            Serial.println("Keep the doorway clear during calibration!");

            // Turn LED ON during entire calibration
            digitalWrite(ledPin, HIGH);

            // Start calibration
            unsigned long calStart = millis();
            const unsigned long calDuration = 15000;
            peopleCounter.startCalibration(15, true, false);

            // Wait for calibration to complete, processing loop
            unsigned long lastProgressPrint = 0;
            while (millis() - calStart < calDuration) {
                peopleCounter.loop();

                unsigned long now = millis();

                // Print progress every second
                if (now - lastProgressPrint >= 1000) {
                    lastProgressPrint = now;
                    unsigned long remaining = (calDuration - (now - calStart)) / 1000;
                    Serial.printf("Calibration: %lu s remaining\n", remaining);
                }

                delay(10); // Small delay to prevent tight loop
            }

            // Turn LED OFF after calibration completes
            digitalWrite(ledPin, LOW);

            // Calibration finished; any baseline information is managed internally
            Serial.println(">>> Calibration complete! <<<\n");
        } else {
            Serial.println("# ToF sensors already calibrated (baselines loaded from preferences)");
        }
    } else {
        Serial.println("# PeopleCounter initialization failed");
    }

    // Initialize SPIFFS
    if (!SPIFFS.begin(true)) Serial.println("SPIFFS mount failed!");
    else Serial.println("SPIFFS mounted.");

    // Initialize LED
    led.begin();

    // WiFi setup
    bool connected = wifiManager.autoConnect(nullptr, nullptr);
    if (connected) {
        led.setMode(LED_D2::MODE_CONNECTED);

        IPAddress ip = WiFi.localIP();
        Serial.print("[WiFi] Connected, IP address: ");
        Serial.println(ip);

        String currentSsid = WiFi.SSID();
        Serial.print("[WiFi] Connected SSID: ");
        Serial.println(currentSsid);

        if (currentSsid == String(DEBUGGING_WIFI_SSID)) {
            // In debug WiFi, create HTTPApi so debug page can inspect it
            String serverBase = String("http://") + String(SERVER_HOST) + ":" + String(SERVER_PORT);
            api = new HTTPApi(mhz, ens160, aht2x, &wifiManager, serverBase, 80);
            api->setMicrophone(&mic);
            api->restoreOfflineBufferFromFlash();
            api->begin();

            debugWeb_init(mhz, ens160, aht2x, &mic, &peopleCounter, api);
            Serial.println("Local debug status WebServer enabled on port 80.");
        } else {
            // Normal HTTPApi behavior for production networks
            String serverBase = String("http://") + String(SERVER_HOST) + ":" + String(SERVER_PORT);
            configTime(0, 0, "pool.ntp.org", "time.nist.gov");
            struct tm timeinfo{};
            unsigned long tstart = millis();
            while (!getLocalTime(&timeinfo) && (millis() - tstart) < 2000) {
                delay(200);
            }
            api = new HTTPApi(mhz, ens160, aht2x, &wifiManager, serverBase, 80);
            api->setMicrophone(&mic);
            api->restoreOfflineBufferFromFlash();
            api->begin();
        }
    } else {
        led.setMode(LED_D2::MODE_DISCONNECTED);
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

    // Delegate debug web handling or normal API handling
    if (WiFi.isConnected() && WiFi.SSID() == String(DEBUGGING_WIFI_SSID)) {
        debugWeb_handleClient();
    } else if (api) {
        api->handle();
    }

    // Update people counter
    peopleCounter.loop();

    // WiFi reconnect check
    if (wifiManager.handleReconnect(now, WIFI_RECONNECT_INTERVAL)) {
        led.setMode(LED_D2::MODE_CONNECTED);
#if !ENABLE_LOCAL_STATUS_WEBSERVER
        if (!api) {
            String serverBase = String("http://") + String(SERVER_HOST) + ":" + String(SERVER_PORT);
            api = new HTTPApi(mhz, ens160, aht2x, &wifiManager, serverBase, 80);
            api->setMicrophone(&mic);
            api->restoreOfflineBufferFromFlash();
            api->begin();
        }
#endif
    }

    // ===== SENSOR READINGS & STATUS (every 5s) =====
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

        // People Counter short status (difference only)
        int32_t windowDelta = peopleCounter.getOccupancyDelta();
        int32_t totalDelta = peopleCounter.occupancyDeltaSinceReset();
        int32_t currentOcc = peopleCounter.currentOccupancy();

        Serial.printf("People Counter occupancy change (last %d ms): %ld\n",
                      READ_INTERVAL, (long)windowDelta);
        Serial.printf("Cumulative occupancy delta since last HTTP send: %ld\n",
                      (long)totalDelta);
        Serial.printf("Estimated current occupancy: %ld\n", (long)currentOcc);

        Serial.println("========================================\n");
    }
}
