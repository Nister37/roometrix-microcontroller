
# Wi‑Fi Module

This document describes the Wi‑Fi subsystem and provisioning flow for the Roometrix air quality monitoring project.

## Quick summary

- Default provisioning AP SSID: `Roometrix` (AP IP: `192.168.4.1`)
- Default AP Password: `ConfigureME`
- Stored credentials namespace: Preferences (NVS) namespace `"wifi"`, keys `"ssid"` and `"pass"`
- Fallback credentials: `src/secrets.h` (local file, not committed)
- UART used by the MH‑Z19C sensor: `Serial2` on GPIO16 (RX2) and GPIO17 (TX2)

---

## Where the firmware reads Wi‑Fi credentials (order)

1. Preferences (NVS) — keys saved by the provisioning web UI
2. `src/secrets.h` — local file used for development
3. AP provisioning portal — runtime fallback if the above are unavailable or fail

---

## `src/secrets.h` (local development)

- Path: `src/secrets.h` (a template exists in the project root)
- Example contents (replace with your local credentials):

```cpp
#define WIFI_SSID "YourSSID"
#define WIFI_PASSWORD "YourPassword"
```

- Important: Do NOT commit real credentials. `src/secrets.h` is in `.gitignore` by default.

---

## AP provisioning portal

- If the device can't connect using Preferences or `secrets.h`, it starts an Access Point `MHZ19C-Setup`.
- Connect a browser to `http://192.168.4.1/` and enter SSID and password.
- On submit the firmware saves the credentials to Preferences and restarts.

---

## Preferences (NVS) storage

- Credentials are saved with the Arduino `Preferences` API:

```cpp
Preferences prefs;
prefs.begin("wifi", false);
prefs.putString("ssid", ssid);
prefs.putString("pass", pass);
prefs.end();
```

---

Note: this firmware uses the on-board LED on GPIO2 (referred to as `LED_D2`) to indicate Wi‑Fi and provisioning status. See `docs/LED_D2.md` for details on modes and behavior.

---

## `WiFiManager_ESP32` (quick reference)

Public methods available in `lib/WiFiManager_ESP32`:

- `bool connect(const char* ssid, const char* password, uint32_t timeout = 10000)` — connect to a network
- `bool startAP(const char* ssid, const char* password = nullptr)` — start Access Point
- `bool isConnected()` — return connection status
- `String getLocalIP()` — return current IP or `"0.0.0.0"`
- `int getRSSI()` — return RSSI in dBm
- `String getSSID()` — current connected SSID
- `String getMacAddress()` — station MAC string
- `void showMacAddress()` — print MAC to Serial (convenience)
- `void disconnect()` — disconnect
- `void printNetworkInfo()` — print detailed network info to Serial

---

## Troubleshooting and tips

- If the device fails to connect:
  - Check SSID/password spelling.
  - Ensure the network is 2.4 GHz (ESP32 typically does not support 5 GHz SSIDs).
  - Temporarily use `src/secrets.h` and reflash to verify credentials.
  - Open Serial Monitor (115200) to see connection logs, IP and MAC.

- To re-provision the device remotely, consider adding a `POST /api/clear-wifi` endpoint that clears saved credentials and restarts the device (not included by default).

---

## Build & run

- Build:

```bash
pio run -e esp32dev
```

- Upload + monitor:

```bash
pio run -t upload -t monitor -e esp32dev
```

---

