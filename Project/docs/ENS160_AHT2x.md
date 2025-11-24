# ENS160 + AHT2x — Air Quality and Environmental Monitoring

Documentation for the ENS160 (air quality sensor) and AHT2x (temperature/humidity sensor) libraries for ESP32.

## Overview

This document describes two complementary sensor libraries that work together to provide comprehensive indoor environmental monitoring:

- **ENS160**: Indoor air quality sensor that measures TVOC (Total Volatile Organic Compounds) and estimates eCO2 (equivalent CO2)
- **AHT2x**: Temperature and humidity sensor (supports AHT20 and AHT21 variants)

These sensors share the same I2C bus and are typically used together because:
1. The ENS160 requires temperature and humidity compensation for accurate readings
2. Combined data provides complete indoor air quality (IAQ) assessment

> **Note**: For accurate CO2 measurement, use a dedicated NDIR sensor like MH-Z19C instead of ENS160's estimated eCO2. See `docs/MHZ19C.md` for details.

---

## ENS160 — Indoor Air Quality Sensor

### Brief Description

The ENS160 is a digital multi-gas sensor designed for indoor air quality monitoring. It uses metal oxide (MOX) technology to detect a wide range of volatile organic compounds (VOCs) and provides:

- **TVOC** (Total Volatile Organic Compounds): 0-65000 ppb
- **eCO2** (Equivalent CO2): 400-65000 ppm (calculated estimate, not direct measurement)
- **AQI** (Air Quality Index): 1-5 scale (1=Excellent, 5=Unhealthy)

The sensor requires a warmup period and benefits significantly from temperature/humidity compensation.

### Hardware Connections (I2C)

Default I2C configuration (shared with AHT2x):

| ENS160 Pin | ESP32 Pin | Description |
|------------|-----------|-------------|
| SDA        | GPIO 22   | I2C Data    |
| SCL        | GPIO 21   | I2C Clock   |
| VCC        | 3.3V      | Power       |
| GND        | GND       | Ground      |

**I2C Address**: 0x53 (default)  
**I2C Frequency**: 400 kHz

> **Note**: If your wiring uses different pins, update the macros in `lib/ENS160/ENS160.h`:
> ```cpp
> #define ENS160_I2C_SDA       22
> #define ENS160_I2C_SCL       21
> #define ENS160_I2C_FREQ      400000
> ```

### Alternative: SPI Mode

The ENS160 also supports SPI communication. To use SPI mode:

```cpp
ENS160 sensor;
sensor.beginSPI(5);  // CS pin = GPIO 5
```

Default ESP32 SPI pins: MOSI=23, MISO=19, SCK=18

### Public API

#### Initialization

```cpp
ENS160 sensor;

// Initialize with default I2C address (0x53)
bool success = sensor.init();

// Or with explicit address
bool success = sensor.begin(0x53);

// Or using SPI
bool success = sensor.beginSPI(csPin);
```

#### Reading Sensor Data

```cpp
// Get TVOC (Total Volatile Organic Compounds)
int tvoc = sensor.getTVOC();  // Returns ppb, or -1 on error

// Get equivalent CO2 (estimated, not measured!)
int eco2 = sensor.getECO2();  // Returns ppm, or -1 on error

// Get Air Quality Index (1-5 scale)
int aqi = sensor.getAQI();    // Returns 1-5, or -1 on error
```

#### Temperature/Humidity Compensation

**Highly recommended** for accurate readings:

```cpp
float temperature = 23.5;  // °C from AHT21
float humidity = 45.2;     // %RH from AHT21

sensor.setCompensation(temperature, humidity);
```

Call this before reading TVOC/eCO2 values. The firmware typically does this automatically when both sensors are present.

#### Data Availability

```cpp
// Check if new data is available
bool ready = sensor.isDataReady();

// Check if sensor is still warming up
bool warming = sensor.isWarming();
```

### Warmup Period

The ENS160 requires warmup time for accurate readings:
- **Initial warmup** (first use): ~1 hour for full accuracy
- **Quick warmup** (after power cycle): ~3 minutes minimum
- **Firmware default**: 10 seconds (shortened for faster startup, readings may be less accurate initially)

To adjust warmup time, modify `WARMUP_MS` in `lib/ENS160/ENS160.h`:
```cpp
static const unsigned long WARMUP_MS = 10000; // 10 seconds default
```

### AQI Scale Reference

| AQI Value | Category   | Typical TVOC Range |
|-----------|------------|--------------------|
| 1         | Excellent  | 0-65 ppb          |
| 2         | Good       | 65-220 ppb        |
| 3         | Moderate   | 220-660 ppb       |
| 4         | Poor       | 660-2200 ppb      |
| 5         | Unhealthy  | >2200 ppb         |

### Important Notes on eCO2

⚠️ **The ENS160's eCO2 is an ESTIMATE, not a direct measurement**:
- It's calculated based on TVOC readings and internal algorithms
- It does NOT measure actual CO2 molecules in the air
- For accurate CO2 monitoring, use a dedicated NDIR sensor like MH-Z19C
- Best used for general air quality trends, not precise CO2 levels

---

## AHT2x — Temperature and Humidity Sensor

### Brief Description

The AHT2x family (AHT20, AHT21) are high-accuracy digital temperature and humidity sensors using I2C communication. The AHT21 is an improved version with better long-term stability.

**Specifications:**
- **Temperature**: -40°C to +85°C, ±0.3°C accuracy
- **Humidity**: 0-100% RH, ±2% RH accuracy
- **Response time**: ~5 seconds (humidity), ~30 seconds (temperature)

### Hardware Connections (I2C)

| AHT2x Pin | ESP32 Pin | Description |
|-----------|-----------|-------------|
| SDA       | GPIO 22   | I2C Data    |
| SCL       | GPIO 21   | I2C Clock   |
| VCC       | 3.3V      | Power       |
| GND       | GND       | Ground      |

**I2C Address**: 0x38 (fixed, not configurable)  
**I2C Frequency**: 400 kHz

> **Note**: The AHT2x shares the same I2C bus with ENS160. Make sure both sensors are connected to the same SDA/SCL pins.

### Public API

#### Initialization

```cpp
AHT2x sensor;

// Initialize sensor
bool success = sensor.init();

// Alternative (same as init)
bool success = sensor.begin();
```

#### Reading Individual Values

```cpp
// Get temperature only
float temp = sensor.getTemperature();  // Returns °C, or -999.0 on error

// Get humidity only
float humidity = sensor.getHumidity();  // Returns %RH, or -1.0 on error
```

#### Reading Both Values (Recommended)

More efficient than separate calls:

```cpp
float temp, humidity;
bool success = sensor.readSensor(temp, humidity);

if (success) {
    Serial.printf("Temperature: %.1f°C\n", temp);
    Serial.printf("Humidity: %.1f%%\n", humidity);
}
```

#### Connection Check

```cpp
// Verify sensor is responding
bool connected = sensor.isConnected();
```

---

## Combined Usage Example

Typical usage pattern combining both sensors (from main.cpp):

```cpp
#include "ENS160.h"
#include "AHT2x.h"

ENS160 airQuality;
AHT2x tempHumidity;

void setup() {
    Serial.begin(115200);
    
    // Initialize both sensors (share I2C bus)
    if (!airQuality.init()) {
        Serial.println("ENS160 initialization failed!");
    }
    
    if (!tempHumidity.init()) {
        Serial.println("AHT2x initialization failed!");
    }
    
    Serial.println("Sensors initialized. Waiting for ENS160 warmup...");
}

void loop() {
    // Read temperature and humidity
    float temp, humidity;
    if (tempHumidity.readSensor(temp, humidity)) {
        Serial.printf("Temp: %.1f°C, Humidity: %.1f%%\n", temp, humidity);
        
        // Apply compensation to ENS160
        airQuality.setCompensation(temp, humidity);
    }
    
    // Check if ENS160 is ready (warmup complete)
    if (airQuality.isWarming()) {
        Serial.println("ENS160 warming up...");
        delay(5000);
        return;
    }
    
    // Read air quality data
    if (airQuality.isDataReady()) {
        int tvoc = airQuality.getTVOC();
        int eco2 = airQuality.getECO2();
        int aqi = airQuality.getAQI();
        
        Serial.printf("TVOC: %d ppb, eCO2: %d ppm, AQI: %d\n", 
                      tvoc, eco2, aqi);
    } else {
        Serial.println("ENS160: Data not ready (waiting for next sample)");
    }
    
    delay(5000);  // Wait 5 seconds between readings
}
```

---

## Troubleshooting

### I2C Communication Issues

**Symptoms**: Sensor initialization fails, returns -1 or -999 values

**Solutions**:
1. Verify wiring (SDA/SCL not swapped, proper voltage levels)
2. Check I2C addresses:
   - Use I2C scanner sketch to detect devices
   - ENS160 should appear at 0x53
   - AHT2x should appear at 0x38
3. Check pull-up resistors (usually built into development boards)
4. Verify both sensors are powered (3.3V)
5. Test sensors individually to isolate the problem

### ENS160 Returns Invalid Data

**Symptoms**: TVOC/eCO2 values seem incorrect or stuck at maximum

**Solutions**:
1. Wait for full warmup period (3+ minutes after power-on)
2. Ensure temperature/humidity compensation is applied
3. Check that `isDataReady()` returns true before reading
4. Place sensor in clean air environment for baseline establishment
5. Avoid touching sensor or exposing to strong odors during warmup

### AHT2x Always Returns -999 or -1

**Symptoms**: Temperature returns -999.0, humidity returns -1.0

**Solutions**:
1. Check I2C wiring and address (0x38)
2. Verify power supply (3.3V stable)
3. Try `isConnected()` to check if sensor responds at all
4. Some AHT2x sensors require a short delay after power-up before first read
5. Ensure you're using compatible Adafruit_AHTX0 library

### Inconsistent Readings

**Symptoms**: Values jump unexpectedly or seem noisy

**For ENS160**:
- Allow proper warmup time
- Ensure stable temperature/humidity environment
- Avoid rapid temperature changes
- Check for air currents or direct sunlight on sensor

**For AHT2x**:
- Wait full response time between readings (5-30 seconds)
- Avoid heating from nearby components
- Ensure proper ventilation around sensor

---

## Configuration Macros

Both libraries use compile-time macros for pin configuration. To change pins, edit the header files:

**ENS160** (`lib/ENS160/ENS160.h`):
```cpp
#define ENS160_I2C_SDA       22    // Change to your SDA pin
#define ENS160_I2C_SCL       21    // Change to your SCL pin
#define ENS160_I2C_FREQ      400000
```

**AHT2x** (`lib/AHT2x/AHT2x.h`):
```cpp
#define AHT2X_I2C_SDA        22    // Must match ENS160
#define AHT2X_I2C_SCL        21    // Must match ENS160
#define AHT2X_I2C_FREQ       400000
```

---

## Dependencies

### ENS160
- **SparkFun_ENS160.h**: SparkFun ENS160 Arduino library
- Install via PlatformIO: `lib_deps = sparkfun/SparkFun Indoor Air Quality Sensor - ENS160`

### AHT2x
- **Adafruit_AHTX0.h**: Adafruit AHT20/AHT21 Arduino library
- **Adafruit_Sensor.h**: Adafruit unified sensor library (dependency)
- Install via PlatformIO: `lib_deps = adafruit/Adafruit AHTX0`

---

## Source Files

### ENS160
- `lib/ENS160/ENS160.h` — class declaration and configuration
- `lib/ENS160/ENS160.cpp` — method implementations

### AHT2x
- `lib/AHT2x/AHT2x.h` — class declaration and configuration
- `lib/AHT2x/AHT2x.cpp` — method implementations

---

## Glossary

### TVOC
**Total Volatile Organic Compounds** — the sum concentration of various VOCs in the air, measured in parts per billion (ppb). VOCs are organic chemicals that evaporate easily at room temperature and include substances like:
- Cleaning products
- Paint fumes
- Air fresheners
- Off-gassing from furniture, carpets, building materials
- Human breath and perspiration

High TVOC levels indicate poor air quality and may cause health effects like headaches, eye irritation, or respiratory issues.

### eCO2
**Equivalent CO2** — an estimated CO2 concentration calculated from TVOC levels using algorithms. It is NOT a direct measurement of actual CO2 molecules but rather an approximation of what the CO2 level might be if TVOC sources were typical human activities and respiration.

⚠️ For accurate CO2 monitoring (ventilation control, IAQ compliance), use a dedicated NDIR CO2 sensor like MH-Z19C.

### AQI
**Air Quality Index** — a simplified 1-5 scale indicating overall air quality:
- **1 (Excellent)**: Minimal VOC levels, excellent air quality
- **2 (Good)**: Low VOC levels, good air quality
- **3 (Moderate)**: Moderate VOC levels, acceptable for most people
- **4 (Poor)**: High VOC levels, may cause discomfort
- **5 (Unhealthy)**: Very high VOC levels, ventilation recommended

### NDIR
**Non-Dispersive Infrared** — an optical gas sensing technology that measures specific gas concentrations (like CO2) by detecting infrared light absorption. Unlike MOX sensors that estimate based on general VOC detection, NDIR sensors directly measure the target gas by its unique infrared absorption spectrum.

### MOX
**Metal Oxide** — a sensor technology that detects gases by measuring resistance changes in a heated metal oxide semiconductor when exposed to volatile compounds. Used in ENS160 for broad VOC detection.

### I2C
**Inter-Integrated Circuit** — a synchronous serial communication protocol using two wires (SDA for data, SCL for clock) to connect multiple devices to a microcontroller. Each device has a unique 7-bit address. Both ENS160 and AHT2x use I2C and can share the same bus.

### RH
**Relative Humidity** — the amount of water vapor present in air expressed as a percentage of the maximum amount the air could hold at that temperature. 100% RH means the air is fully saturated with water vapor.

---

## See Also

- `docs/MHZ19C.md` — For accurate CO2 measurement using NDIR sensor
- `docs/INMP441.md` — For sound pressure level (noise) monitoring
- `docs/PeopleCounter.md` — For occupancy tracking using ToF sensors
- `docs/API.md` — For HTTP API and data transmission details

