#include "resources/ap_web.h"
#include <WebServer.h>

// Bring in concrete types for debug web server implementation
#include "MHZ19C.h"
#include "ENS160.h"
#include "AHT2x.h"
#include "INMP441.h"
#include "PeopleCounter.h"
#include "HTTPApi.h"

String getHtmlPage(const String& apSSID, const String& apPass, const String& networksHtml) {
    // Return the embedded HTML page. Parameters are unused because the embedded page
    // uses client-side fetch('/nets') to populate networks.
    return String(ap_html);
}

const char* getCss() {
    return style_css;
}

// === Debug status web server implementation ===

static WebServer debugServer(80);
static bool debugServerStarted = false;

static MHZ19C* g_mhz = nullptr;
static ENS160* g_ens160 = nullptr;
static AHT2x* g_aht2x = nullptr;
static INMP441* g_mic = nullptr;
static people_counter::PeopleCounter* g_pc = nullptr;
static HTTPApi* g_api = nullptr;

static void handleDebugRoot() {
    if (!g_pc) {
        debugServer.send(500, "text/plain", "PeopleCounter not initialized");
        return;
    }

    String html = F("<html><head><meta http-equiv='refresh' content='2'>");
    html += F("<title>ESP32 Sensor Status</title></head><body>");
    html += F("<h1>ESP32 Sensor Status</h1>");

    unsigned long now = millis();
    html += "<p>Uptime: " + String(now / 1000) + " s</p>";

    // People Counter
    int32_t occ = g_pc->currentOccupancy();
    int32_t deltaWin = g_pc->getOccupancyDelta();
    int32_t deltaSince = g_pc->occupancyDeltaSinceReset();

    html += F("<h2>People Counter</h2>");
    html += "<p>Current occupancy: " + String(occ) + "</p>";
    html += "<p>Delta (window): " + String(deltaWin) + "</p>";
    html += "<p>Delta since reset: " + String(deltaSince) + "</p>";

    const auto &leftH = g_pc->leftSensorHealth();
    const auto &rightH = g_pc->rightSensorHealth();
    html += "<p>Left ToF healthy: " + String(leftH.healthy ? "yes" : "no") +
            " (errors: " + String(leftH.consecutiveErrors) + ", reinit attempts: " + String(leftH.reinitAttempts) + ")</p>";
    html += "<p>Right ToF healthy: " + String(rightH.healthy ? "yes" : "no") +
            " (errors: " + String(rightH.consecutiveErrors) + ", reinit attempts: " + String(rightH.reinitAttempts) + ")</p>";

    // MH-Z19C
    html += F("<h2>MH-Z19C CO2</h2>");
    if (g_mhz) {
        if (g_mhz->isWarming()) {
            // Older MHZ19C versions may not provide warmupRemainingMs(); show a generic warming message
            html += F("<p>Status: warming up</p>");
        } else {
            int co2 = g_mhz->getCO2();
            int temp = g_mhz->getTemperature();
            html += "<p>CO2: " + String(co2) + " ppm</p>";
            html += "<p>Temperature: " + String(temp) + " &deg;C</p>";
        }
    } else {
        html += F("<p>Sensor not initialized</p>");
    }

    // AHT21
    html += F("<h2>AHT21 (Temperature &amp; Humidity)</h2>");
    if (g_aht2x) {
        float t, h;
        if (g_aht2x->readSensor(t, h)) {
            html += "<p>Temperature: " + String(t, 1) + " &deg;C</p>";
            html += "<p>Humidity: " + String(h, 1) + " %</p>";
        } else {
            html += F("<p>Read error</p>");
        }
    } else {
        html += F("<p>Sensor not initialized</p>");
    }

    // ENS160
    html += F("<h2>ENS160 (Air Quality)</h2>");
    if (g_ens160) {
        if (g_ens160->isWarming()) {
            html += F("<p>Status: warming up...</p>");
        } else if (g_ens160->isDataReady()) {
            int tvoc = g_ens160->getTVOC();
            int eco2 = g_ens160->getECO2();
            int aqi = g_ens160->getAQI();
            html += "<p>TVOC: " + String(tvoc) + " ppb</p>";
            html += "<p>eCO2: " + String(eco2) + " ppm</p>";
            html += "<p>AQI: " + String(aqi) + "</p>";
        } else {
            html += F("<p>Data not ready</p>");
        }
    } else {
        html += F("<p>Sensor not initialized</p>");
    }

    // INMP441
    html += F("<h2>INMP441 Microphone</h2>");
    if (g_mic) {
        float spl;
        if (g_mic->readSPL(spl)) {
            html += "<p>SPL: " + String(spl, 2) + " dB</p>";
        } else {
            html += F("<p>Read error</p>");
        }
    } else {
        html += F("<p>Sensor not initialized</p>");
    }

    // Offline buffer + HTTP API diagnostics
    if (g_api) {
        html += F("<h2>HTTP API / Offline Buffer</h2>");
        size_t count = g_api->getOfflineBufferSize();
        html += "<p>Offline buffer size: " + String(count) + " samples</p>";

        unsigned long lastPingMs = g_api->getLastSuccessfulPingMillis();
        if (lastPingMs > 0) {
            html += "<p>Last successful ping: " + String(lastPingMs / 1000) + " s since boot</p>";
        } else {
            html += F("<p>Last successful ping: never</p>");
        }

        // Last 5 backup timestamps (most recent first)
        size_t backups = g_api->getBackupTimestampsCount();
        html += "<p>Backups in FLASH: " + String(backups) + " (most recent up to 5)</p>";
        if (backups > 0) {
            html += F("<ul>");
            for (size_t i = 0; i < backups; ++i) {
                unsigned long ts = g_api->getBackupTimestamp(i);
                html += "<li>" + String(ts / 1000) + " s since boot</li>";
            }
            html += F("</ul>");
        }

        // Show up to 10 oldest samples (from highest indices)
        if (count > 0) {
            html += F("<h3>Oldest buffered samples (up to 10)</h3>");
            html += F("<table border='1' cellpadding='2' cellspacing='0'>");
            html += F("<tr><th>Idx</th><th>CO2</th><th>T(°C)</th><th>RH(%)</th><th>TVOC</th><th>Noise(dB)</th><th>Occ</th></tr>");
            size_t maxToShow = count < 10 ? count : 10;
            // indices: 0=newest, size-1=oldest -> show from oldest backwards
            for (size_t k = 0; k < maxToShow; ++k) {
                size_t idx = count - 1 - k;
                const OfflineSample* s = g_api->getOfflineSample(idx);
                if (!s) continue;
                html += "<tr><td>" + String(idx) + "</td>";
                html += "<td>" + String((int)s->co2) + "</td>";
                html += "<td>" + String(s->temperature, 1) + "</td>";
                html += "<td>" + String(s->humidity, 1) + "</td>";
                html += "<td>" + String((int)s->tvoc) + "</td>";
                html += "<td>" + String(s->noise, 1) + "</td>";
                html += "<td>" + String((int)s->occupancy) + "</td></tr>";
            }
            html += F("</table>");
        }
    }

    html += F("</body></html>");
    debugServer.send(200, "text/html", html);
}

void debugWeb_init(MHZ19C* mhz,
                   ENS160* ens160,
                   AHT2x* aht2x,
                   INMP441* mic,
                   people_counter::PeopleCounter* pc,
                   HTTPApi* api) {
    g_mhz = mhz;
    g_ens160 = ens160;
    g_aht2x = aht2x;
    g_mic = mic;
    g_pc = pc;
    g_api = api;

    if (!debugServerStarted) {
        debugServer.on("/", handleDebugRoot);
        debugServer.begin();
        debugServerStarted = true;
    }
}

void debugWeb_handleClient() {
    if (debugServerStarted) {
        debugServer.handleClient();
    }
}
