# Roometrix ESP32 Firmware

Firmware for an ESP32-based sensor node used in the Roometrix project. It collects air-quality and occupancy data and periodically sends it to a backend over HTTP.

**Author**: Paweł Ryfiak  
**Project**: Roometrix - Indoor Air Quality and Occupancy Monitoring System  
**Date**: November 2025  

---

## Project Credits

This entire ESP32 firmware project was developed by **Paweł Ryfiak**, including:

- Hardware integration and sensor selection
- Custom sensor wrapper libraries (MHZ19C, ENS160, AHT2x, INMP441)
- People counting algorithm using VL53L1X ToF sensors
- Offline buffering system with SPIFFS persistence
- HTTP API client with state machine
- Wi-Fi provisioning system with captive portal
- Debug web interface
- Complete documentation suite
- Real-time plotting tools

### Development Tools

**IDE**: JetBrains CLion with PlatformIO plugin  
**Build System**: PlatformIO  
**Framework**: Arduino for ESP32  
**Language**: C++ (firmware), Python (tools)

The Arduino framework was chosen for rapid prototyping and access to extensive sensor libraries, allowing quick implementation and validation of the sensor system.

---

## Hardware

### ESP32 Development Board

**Board**: ESP32-WROOM-32 (generic ESP32 development board)  
**MCU**: ESP32-D0WD (dual-core Xtensa LX6, 240 MHz)  
**RAM**: 320 KB SRAM  
**Flash**: 4 MB  
**Connectivity**: Wi-Fi 802.11 b/g/n (2.4 GHz only)

### Sensor Selection Rationale

The following sensors were carefully selected for comprehensive indoor air quality and occupancy monitoring:

#### MH-Z19C (CO₂ Sensor)
- **Technology**: NDIR (Non-Dispersive Infrared)
- **Why**: Direct CO₂ measurement (not estimation like ENS160)
- **Accuracy**: ±(50ppm + 5% of reading)
- **Use Case**: Accurate ventilation control, IAQ compliance
- **Interface**: UART (Serial2)

#### ENS160 (Air Quality Sensor)
- **Technology**: MOX (Metal Oxide)
- **Why**: Comprehensive VOC detection for general air quality assessment
- **Measurements**: TVOC, eCO₂ (estimated), AQI
- **Use Case**: Detect cleaning products, off-gassing, general pollution
- **Interface**: I²C (address 0x53)

#### AHT21 (Temperature & Humidity)
- **Technology**: Capacitive humidity sensor
- **Why**: High accuracy, stable long-term performance, low cost
- **Accuracy**: ±0.3°C, ±2% RH
- **Use Case**: Environmental compensation for ENS160, comfort monitoring
- **Interface**: I²C (address 0x38)

#### INMP441 (Microphone)
- **Technology**: MEMS (digital I²S microphone)
- **Why**: Consistent performance, no analog noise, calibrated sensitivity
- **Measurements**: Sound Pressure Level (SPL) in dB
- **Use Case**: Noise monitoring, acoustic comfort assessment
- **Interface**: I²S (WS=GPIO25, BCK=GPIO26, DATA=GPIO33)

#### VL53L1X (ToF Sensors)
- **Technology**: Time-of-Flight laser ranging
- **Why**: More accurate people counting through doorways than Ir or ultrasonic sensors (dual sensor setup)
- **Range**: Up to 4 meters
- **Accuracy**: ±3% at simple cases, ±15% in complex scenarios
- **Use Case**: Occupancy tracking, bi-directional counting
- **Interface**: I²C (addresses configurable via XSHUT)

**For more details**: See sensor datasheets in **[docs/manuals/](docs/manuals/)** and individual documentation files in **[docs/](docs/)**.

---

## ⚠️ POWER WARNINGS

### Critical Safety Information

#### 🔴 NEVER CONNECT USB AND VIN POWER SIMULTANEOUSLY!

**DANGER**: Connecting both USB cable and external 5V power to VIN at the same time **WILL DAMAGE YOUR ESP32!**

This is how I burned my first board. The voltage regulators and power circuits cannot handle dual power sources and will fail.

**Safe Power Options:**

1. **USB Power Only** (Development/Testing):
   - Connect USB cable to computer
   - ESP32 draws ~500mA @ 5V from USB
   - **Do NOT** connect anything to VIN pin

2. **External Power Only** (Deployment):
   - Connect 5V regulated power supply to VIN pin
   - **Do NOT** connect USB cable
   - ESP32 regulates 5V down to 3.3V internally
   - Current consumption: ~200-300mA typical, ~500mA peak

3. **Battery Power**:
   - Use 5V power bank or regulated 5V from battery
   - Connect to VIN pin only
   - Ensure stable 5V output (not USB passthrough)

### Power Specifications

**Input Voltage**: 5V ± 0.25V  
**Input Pin**: VIN (also marked as 5V on some boards)  
**USB Power**: 5V from USB port  
**Logic Level**: 3.3V (ESP32 I/O)  
**Current Draw**:
- Idle: ~80mA
- Wi-Fi active: ~150-200mA
- All sensors active: ~250-300mA
- Peak (Wi-Fi TX): ~500mA

### Power Supply Recommendations

✅ **Good**:
- Computer USB port (500mA minimum)
- Wall adapter 5V/1A or higher
- Regulated 5V power supply
- 5V power bank (2A rated)

❌ **Bad**:
- USB hub without external power
- Unregulated power supply
- 3.7V LiPo battery directly (use 5V boost converter)
- Underpowered USB ports (<500mA)

### Symptoms of Power Issues

If you experience these problems, check your power supply:

- Random resets or brownouts
- Wi-Fi connection failures
- Sensor read errors
- ESP32 won't boot
- Hot voltage regulator
- Burnt smell (too late!)

---

## Features

- **Sensors**
  - `MHZ19C` – CO₂ and temperature
  - `AHT2x` – temperature & humidity
  - `ENS160` – TVOC (air quality)
  - `INMP441` – sound level (SPL)
  - `PeopleCounter` – occupancy based on ToF sensors
- **Wi‑Fi management** with `WiFiManager_ESP32` and captive-portal AP for configuration
- **HTTP API client** (`HTTPApi`) implementing a small state machine:
  - `STATE_PING` – `GET /api/v1/sensor/ping` every 10 s until a 2xx response
  - `STATE_SEND` – `POST /api/v1/sensor` every 30 s; on failure, falls back to `STATE_PING`
- **Offline buffering** in RAM using `OfflineBuffer` plus periodic backup to SPIFFS
- **Bulk upload** endpoint (`POST /api/v1/sensor/bulk`) used to flush buffered samples after reconnect
- **Local debug web UI** over HTTP when connected to a dedicated debug Wi‑Fi SSID

---

## Libraries

### Local Libraries (Custom Implementation)

Located in `lib/` directory - developed specifically for this project:

- **MHZ19C** - UART driver for MH-Z19C NDIR CO₂ sensor with automatic calibration support
- **ENS160** - I²C wrapper for SparkFun ENS160 air quality sensor (TVOC, eCO₂, AQI)
- **AHT2x** - I²C wrapper for Adafruit AHT20/AHT21 temperature and humidity sensor
- **INMP441** - I²S audio interface for INMP441 MEMS microphone with SPL calculation and EMA smoothing
- **PeopleCounter** - Bi-directional people counting algorithm using dual VL53L1X ToF sensors with state machine
- **WiFiManager_ESP32** - Wi-Fi provisioning system with captive portal AP and credentials storage
- **HTTPApi** - HTTP client with ping/send state machine, offline buffering, and bulk upload support
- **OfflineBuffer** - RAM-backed circular buffer with SPIFFS persistence for up to 36 hours of sensor data
- **LED_D2** - PWM-based LED controller for Wi-Fi status indication (connected/disconnected/provisioning)

### External Libraries (Fetched via PlatformIO)

Downloaded automatically from PlatformIO registry:

#### Audio Processing
- **[arduino-audio-tools](https://github.com/pschatzmann/arduino-audio-tools)** - I²S audio stream processing for INMP441 microphone
  - Used for: 24-bit audio sample reading, RMS calculation, dBFS conversion

#### Sensor Drivers
- **[Adafruit AHTX0](https://github.com/adafruit/Adafruit_AHTX0)** - Official driver for AHT20/AHT21 sensors
  - Used for: Temperature and humidity readings with factory calibration
  
- **[SparkFun ENS160](https://github.com/sparkfun/SparkFun_Indoor_Air_Quality_Sensor-ENS160_Arduino_Library)** - Official driver for ENS160 sensor
  - Used for: TVOC, eCO₂, and AQI measurements with MOX sensor

- **[VL53L1X](https://github.com/pololu/vl53l1x-arduino)** - Pololu driver for VL53L1X ToF distance sensor
  - Used for: Accurate ranging (up to 4m) for people counting

- **[ToFFilter](https://github.com/Mataas08/ToFFilter)** - Noise filtering for ToF sensor readings
  - Used for: Median filtering and baseline adaptation for stable distance measurements

#### Data Handling
- **[ArduinoJson](https://arduinojson.org/)** (v6.21.5) - JSON serialization/deserialization library
  - Used for: HTTP API payloads, bulk data transmission, configuration storage

### Built-in ESP32 Libraries

Part of the ESP32 Arduino framework (no installation needed):

#### Networking
- **WiFi** - ESP32 Wi-Fi stack for station mode, AP mode, and scanning
- **WebServer** - Lightweight HTTP server for provisioning portal and debug interface
- **HTTPClient** - HTTP client for backend communication

#### Storage
- **Preferences** - NVS (Non-Volatile Storage) key-value storage for credentials and configuration
- **SPIFFS** - SPI Flash File System for offline buffer backups and web UI resources
- **FS** - Virtual file system abstraction layer

#### Communication
- **Wire** - I²C master interface (used by ENS160, AHT21, VL53L1X)
- **I2S** - Inter-IC Sound interface (used by INMP441 microphone)
- **Serial** - UART interface (used by MH-Z19C CO₂ sensor on Serial2)

#### Utilities
- **Ticker** - Non-blocking timer library for periodic tasks
- **time.h** - NTP time synchronization and timestamp generation

**For detailed configuration**: See **[docs/platformio.md](docs/platformio.md)** for library dependencies and version specifications.

---

## System Overview

### Data Transmission
The firmware sends sensor readings to a backend server via HTTP. It supports both single reading transmission (every 30s) and bulk upload for offline buffered data. All data includes timestamps and sensor metadata.

**For details**: See **[docs/API.md](docs/API.md)** for complete endpoint specifications and data formats.

### Offline Buffering
When network connectivity is lost, readings are buffered in RAM (up to ~36 hours) with periodic SPIFFS backups. Upon reconnection, buffered data is automatically uploaded in bulk.

**For details**: See **[docs/OfflineBuffer.md](docs/OfflineBuffer.md)** for buffer structure and persistence mechanism.

### Debug Interface
A local web interface is available when connected to a debug Wi-Fi network, displaying live sensor readings, offline buffer status, and diagnostics.

**For details**: See `src/resources/ap_web.*` and **[docs/AP.md](docs/AP.md)** for provisioning interface.

## Documentation

Comprehensive documentation for all components is available in the `docs/` directory:

### Hardware & Sensors
- **[ENS160_AHT2x.md](docs/ENS160_AHT2x.md)** — Air quality sensor (TVOC, eCO2, AQI) and temperature/humidity sensor
- **[MHZ19C.md](docs/MHZ19C.md)** — NDIR CO2 sensor with wiring diagram
- **[INMP441.md](docs/INMP441.md)** — MEMS microphone for sound pressure level (SPL) measurement
- **[PeopleCounter.md](docs/PeopleCounter.md)** — Bi-directional people counting using VL53L1X ToF sensors
- **[LED_D2.md](docs/LED_D2.md)** — On-board LED status indicator

**Datasheets**: See **[docs/manuals/](docs/manuals/)** for official sensor datasheets (MH-Z19C, ENS160, AHT20, INMP441) and ESP32 layout.

### Networking & Data Transmission
- **[WIFI.md](docs/WIFI.md)** — Wi-Fi configuration, credentials storage, and provisioning flow
- **[AP.md](docs/AP.md)** — Access Point provisioning troubleshooting guide (detailed step-by-step)
- **[API.md](docs/API.md)** — HTTP API endpoints for data transmission (single reading + batch upload)
- **[OfflineBuffer.md](docs/OfflineBuffer.md)** — Offline data buffering system with SPIFFS persistence

### Build System & Tools
- **[platformio.md](docs/platformio.md)** — PlatformIO configuration guide
- **[mic_plot.md](docs/mic_plot.md)** — Real-time SPL plotting tool documentation

---

## Setting Up PlatformIO

### Prerequisites

- **Operating System**: Windows, macOS, or Linux
- **Python**: 3.6 or newer (PlatformIO requires Python)
- **IDE**: JetBrains CLion (recommended) or Visual Studio Code

### Option 1: CLion with PlatformIO Plugin (Recommended)

This is the development environment used for this project.

1. **Install JetBrains CLion**:
   - Download from [jetbrains.com/clion](https://www.jetbrains.com/clion/)
   - Get a student/educational license if applicable

2. **Install PlatformIO Plugin**:
   - Open CLion
   - Go to **File → Settings → Plugins** (or **CLion → Preferences → Plugins** on macOS)
   - Search for "PlatformIO"
   - Click **Install** and restart CLion

3. **Open Project**:
   - **File → Open** → Select this project directory
   - CLion will detect `platformio.ini` automatically
   - Wait for PlatformIO to index the project (~1-2 minutes first time)

4. **First Build** (downloads all dependencies):
   - Click **Build** button in toolbar, or
   - Run: **Tools → PlatformIO → Build**
   - PlatformIO will automatically download:
     - ESP32 platform tools (~300 MB)
     - All library dependencies
     - Toolchain and compilers

### Option 2: Visual Studio Code with PlatformIO

1. **Install Visual Studio Code**:
   - Download from [code.visualstudio.com](https://code.visualstudio.com/)

2. **Install PlatformIO IDE Extension**:
   - Open VS Code
   - Go to **Extensions** (Ctrl+Shift+X)
   - Search for "PlatformIO IDE"
   - Click **Install**

3. **Open Project**:
   - **File → Open Folder** → Select this project directory
   - PlatformIO will detect `platformio.ini`
   - Wait for initialization

4. **Build the Project**:
   - Click the **Build** icon (checkmark) on the bottom toolbar
   - Or use **PlatformIO: Build** from Command Palette (Ctrl+Shift+P)

### Option 3: Command Line (PlatformIO Core)

For headless servers or advanced users:

1. **Install PlatformIO Core**:
   ```bash
   # Using pip
   pip install platformio
   
   # Or using the installer script
   python -c "$(curl -fsSL https://raw.githubusercontent.com/platformio/platformio/master/scripts/get-platformio.py)"
   ```

2. **Navigate to Project**:
   ```bash
   cd "C:\Users\pawel\CLionProjects\untitled1 — kopia\Project"
   ```

3. **Build**:
   ```bash
   pio run
   ```

### Verifying Installation

After installation, verify PlatformIO is working:

```bash
# Check PlatformIO version
pio --version

# Should output something like: PlatformIO Core, version 6.x.x
```

### First-Time Setup Notes

**On first build, PlatformIO will download**:
- ESP32 platform package (~150 MB)
- Toolchain (xtensa-esp32-elf-gcc) (~80 MB)
- Framework (Arduino ESP32) (~70 MB)
- All library dependencies (audio-tools, Adafruit, SparkFun, etc.)

**Total download**: ~500 MB  
**Time**: 5-15 minutes depending on internet speed

**Note**: These are downloaded once and cached globally. Subsequent projects using ESP32 will reuse these files.

### Creating secrets.h

Before building, create `src/secrets.h` with your credentials:

```cpp
// src/secrets.h
#ifndef SECRETS_H
#define SECRETS_H

// Wi-Fi credentials (optional, can use provisioning portal instead)
#define WIFI_SSID "YourNetworkName"
#define WIFI_PASSWORD "YourNetworkPassword"

// Backend server configuration
#define SERVER_HOST "192.168.1.100"  // Your server IP
#define SERVER_PORT 8080

// Optional: Debug Wi-Fi for local web interface
#define DEBUGGING_WIFI_SSID "YourDebugNetwork"

// Optional: Sensor ID for backend identification
#define SENSOR_ID 101

#endif
```

**Note**: `secrets.h` is in `.gitignore` and will not be committed to version control.

### Troubleshooting Setup

**Issue**: "platformio: command not found"
- **Solution**: Make sure Python and pip are in PATH
- **Windows**: Restart terminal after installation
- **Linux/Mac**: Run `source ~/.bashrc` or restart terminal

**Issue**: "Error: Unknown development platform 'espressif32'"
- **Solution**: Run `pio platform install espressif32`

**Issue**: CLion doesn't detect PlatformIO
- **Solution**: 
  1. Check plugin is installed: **Settings → Plugins**
  2. Restart CLion
  3. Manually reload project: **File → Reload CMake Project**

**Issue**: Build fails with "Library not found"
- **Solution**: Delete `.pio/` folder and rebuild
  ```bash
  rm -rf .pio
  pio run
  ```

**For detailed configuration**: See **[docs/platformio.md](docs/platformio.md)** for complete guide including partition tables, build flags, and advanced troubleshooting.

---

## Building and flashing

The project uses PlatformIO. From the project root:

```powershell
# build
pio run

# upload firmware (adjust environment as needed)
pio run -t upload

# monitor serial output
pio device monitor
```

Make sure you have a valid `secrets.h` in `src/` providing Wi‑Fi credentials and server configuration (e.g. `SERVER_HOST`, `SERVER_PORT`, `DEBUGGING_WIFI_SSID`).