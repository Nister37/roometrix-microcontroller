                                                                                                # PlatformIO Configuration Guide

This document explains the `platformio.ini` configuration file for the Roometrix ESP32 firmware project.

## Overview

The project uses **PlatformIO** as the build system with the **Arduino framework** for ESP32. This configuration was chosen for rapid development and prototyping, leveraging the extensive Arduino ecosystem of libraries while maintaining professional build capabilities.

---

## Configuration Breakdown

### Environment: `esp32dev`

```ini
[env:esp32dev]
```

Defines a build environment named `esp32dev`. All subsequent settings apply to this environment.

### Platform and Board

```ini
platform = espressif32
board = esp32dev
framework = arduino
```

- **platform**: `espressif32` — Official Espressif ESP32 platform package
- **board**: `esp32dev` — Generic ESP32 development board (ESP32-WROOM-32 module)
- **framework**: `arduino` — Arduino core for ESP32, provides familiar API and extensive library support

**Why Arduino framework?**
- Rapid prototyping and development
- Extensive sensor library ecosystem (Adafruit, SparkFun)
- Easy integration with third-party libraries
- Familiar API for quick implementation
- Good community support

### Serial Communication

```ini
monitor_speed = 115200
upload_speed = 921600
```

- **monitor_speed**: `115200` — Serial monitor baud rate for debugging output
- **upload_speed**: `921600` — Fast firmware upload speed (reduces flash time from ~30s to ~15s)

> **Note**: If uploads fail, reduce `upload_speed` to `460800` or `115200`

### Partition Scheme

```ini
board_build.partitions = huge_app.csv
```

Uses custom partition table `huge_app.csv` to allocate maximum space for the application:

| Partition Type | Size      | Purpose                          |
|----------------|-----------|----------------------------------|
| Bootloader     | ~32 KB    | ESP32 bootloader                 |
| Partition Table| ~4 KB     | Partition information            |
| Application    | ~3 MB     | Firmware binary (huge_app)       |
| SPIFFS         | ~1 MB     | Flash filesystem (offline buffer)|

**Why huge_app?**
- Default partition (~1.25 MB) is too small for this project
- We don't need OTA (Over-The-Air updates) for prototyping
- More space for application code and libraries
- ~3 MB allows for audio-tools library and all sensor libraries

### Library Dependencies

```ini
lib_deps =
    https://github.com/pschatzmann/arduino-audio-tools.git
    adafruit/Adafruit AHTX0
    sparkfun/SparkFun Indoor Air Quality Sensor - ENS160
    bblanchon/ArduinoJson@^6.20.0
    Mataas08/ToFFilter
    pololu/VL53L1X@^1.3.1
```

#### External Libraries

| Library | Purpose | Sensor/Component |
|---------|---------|------------------|
| **arduino-audio-tools** | Audio processing and I2S interface | INMP441 microphone |
| **Adafruit AHTX0** | Temperature and humidity sensor driver | AHT21 (AHT20) |
| **SparkFun ENS160** | Indoor air quality sensor driver | ENS160 (TVOC, eCO2) |
| **ArduinoJson** | JSON serialization for HTTP API | Data transmission |
| **ToFFilter** | Time-of-Flight sensor filtering | People counter |
| **VL53L1X** | Distance measurement driver | VL53L1X ToF sensors |

All libraries are automatically downloaded and managed by PlatformIO during the first build.

### Build Flags

```ini
build_flags =
    -I include
    -I .pio/libdeps/esp32dev/audio-tools/src
    -Wl,--allow-multiple-definition
    -DBOARD_HAS_PSRAM
    -DCONFIG_ESP32_DEFAULT_CPU_FREQ_240=y
    -Os
    -ffunction-sections
    -fdata-sections
    -Wl,--gc-sections
```

#### Include Directories

```ini
-I include
-I .pio/libdeps/esp32dev/audio-tools/src
```

- Adds `include/` directory for custom headers
- Adds `audio-tools` source directory (required for some audio-tools headers)

#### Linker Flags

```ini
-Wl,--allow-multiple-definition
```

Allows duplicate symbol definitions (some libraries may have overlapping symbols, particularly with networking code).

#### Preprocessor Macros

```ini
-DBOARD_HAS_PSRAM
```

Enables PSRAM-aware code paths. While the basic ESP32-WROOM-32 doesn't have PSRAM, this flag prevents compilation warnings in some libraries.

```ini
-DCONFIG_ESP32_DEFAULT_CPU_FREQ_240=y
```

Sets default CPU frequency to 240 MHz (maximum performance for ESP32).

#### Optimization Flags

```ini
-Os                      # Optimize for size
-ffunction-sections      # Place each function in separate section
-fdata-sections          # Place each variable in separate section
-Wl,--gc-sections        # Remove unused sections during linking
```

These flags optimize the binary size by:
1. Using size-optimized compilation (`-Os`)
2. Isolating code/data into sections (`-ffunction-sections`, `-fdata-sections`)
3. Removing unused sections during linking (`-Wl,--gc-sections`)

**Result**: ~40% reduction in binary size compared to default `-O2` optimization.

---

## Building and Uploading

### First-time Setup

1. **Install PlatformIO** (if using CLion):
   - Install PlatformIO plugin from CLion marketplace
   - Restart CLion

2. **Open Project**:
   - File → Open → Select project directory
   - CLion will detect `platformio.ini` automatically

3. **First Build** (downloads all dependencies):
   ```bash
   pio run -e esp32dev
   ```

### Regular Development Workflow

**Build only**:
```bash
pio run -e esp32dev
```

**Upload firmware**:
```bash
pio run -e esp32dev -t upload
```

**Build + Upload + Monitor**:
```bash
pio run -e esp32dev -t upload -t monitor
```

**Clean build** (when libraries change):
```bash
pio run -e esp32dev -t clean
pio run -e esp32dev
```

---

## Troubleshooting

### Build Errors

**"Library not found"**
- Solution: Run `pio lib install` to download dependencies

**"Multiple definition of..."**
- Already handled by `-Wl,--allow-multiple-definition`
- If error persists, check for conflicting library versions

**"Sketch too big"**
- Check that `board_build.partitions = huge_app.csv` is set
- Current build uses ~1.3 MB (fits comfortably in 3 MB partition)

### Upload Errors

**"Serial port not found"**
- Check USB cable connection
- Verify COM port in Device Manager (Windows)
- Add upload port: `upload_port = COM3`

**"Timed out waiting for packet header"**
- Hold BOOT button during upload
- Reduce `upload_speed` to `460800` or `115200`
- Try different USB cable (some are power-only)

**"Hash of data verified" but code doesn't run**
- Check power supply (needs stable 5V via VIN or USB)
- Try pressing RESET button after upload
- Check serial output for boot errors

---

## Custom Configuration

### Changing Serial Ports

Add to `[env:esp32dev]`:
```ini
monitor_port = COM5       ; Windows
upload_port = COM5        ; Windows
; or
monitor_port = /dev/ttyUSB0   ; Linux
upload_port = /dev/ttyUSB0    ; Linux
```

### Enabling Debug Output

Add to `build_flags`:
```ini
-DCORE_DEBUG_LEVEL=5      ; Maximum debug verbosity
-DDEBUG_ESP_PORT=Serial   ; Debug output to Serial
```

### Disabling Brownout Detector (if power issues)

Add to `build_flags`:
```ini
-DCONFIG_ESP32_BROWNOUT_DET=0
```

> ⚠️ **Warning**: Only use this temporarily for debugging. Fix power supply issues instead.

---

## Project Structure

```
Project/
├── platformio.ini          # This configuration file
├── src/
│   ├── main.cpp           # Main application entry point
│   └── resources/         # Web UI resources
├── include/               # Custom library headers
├── lib/                   # Custom libraries (local)
│   ├── MHZ19C/
│   ├── ENS160/
│   ├── AHT2x/
│   ├── INMP441/
│   └── ...
├── data/                  # SPIFFS filesystem data
└── .pio/                  # PlatformIO build artifacts (auto-generated)
    ├── build/
    └── libdeps/           # Downloaded libraries
```

---

## Advanced: Custom Partition Table

The `huge_app.csv` partition table is defined as:

```csv
# Name,   Type, SubType, Offset,  Size,    Flags
nvs,      data, nvs,     0x9000,  0x5000,
otadata,  data, ota,     0xe000,  0x2000,
app0,     app,  ota_0,   0x10000, 0x300000,
spiffs,   data, spiffs,  0x310000,0xF0000,
```

- **nvs**: 20 KB for Preferences (WiFi credentials, calibration)
- **otadata**: 8 KB for OTA metadata (unused but required)
- **app0**: 3 MB for firmware binary
- **spiffs**: 960 KB for filesystem (offline buffer backup)

To create a custom partition table, place `huge_app.csv` in the project root.

---

## See Also

- **[README.md](../README.md)** — Project overview and features
- **[API.md](API.md)** — HTTP endpoints and data transmission
- **[WIFI.md](WIFI.md)** — Network configuration
- Official PlatformIO documentation: https://docs.platformio.org/
- ESP32 Arduino core: https://github.com/espressif/arduino-esp32

