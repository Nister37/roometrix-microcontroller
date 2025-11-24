# PeopleCounter Library

Doorway people counting using dual VL53L1X ToF sensors with robust state machine and filtering.

## Overview

`people_counter::PeopleCounter` implements bi-directional people counting through a doorway or corridor using one or two VL53L1X time‑of‑flight distance sensors. It:

- Tracks motion from "outside" to "inside" and vice versa.
- Filters noisy distance data with `ToFFilter` and adapts baselines over time.
- Handles complex cases such as blocking, returns, two people at once, and oscillations.
- Persists configuration and calibration in `Preferences` and logs raw sessions to SPIFFS.

The library is independent from networking/HTTP and can be used in any Arduino‑compatible sketch (ESP32‑focused).

---

### Important to mention!
Since the algorythm is very advanced and we had less time for microcontroler development and start gathering data asap,
I decided to help my self with Claude Sonnet 4.5, generate this library and modify it thus the code may seem like a spaghetti code,
nevertheless the functionality remains mostly reliable (It's hard to predict all possible cases and overcome them with only two distance measure laser sensors).

## Dependencies

The library relies on several platform components:

### Arduino core

```cpp
#include <Arduino.h>
```

Used for:
- `millis()`, `delay()`
- Basic types (e.g., `String`) and Serial for debugging

### Preferences

```cpp
#include <Preferences.h>
```

Used for storing and loading configuration and calibration values in non‑volatile flash:

- Baseline distances for left/right sensors.
- User‑selected threshold override.
- Mount/sensor mode and direction (which side is "outside").

This allows the counter to retain its tuning across reboots.

### SPIFFS

```cpp
#include <SPIFFS.h>
```

Used for optional session logging:

- Opens a log file at the path given by `Config::logPath`.
- Appends text records with timestamps, raw/filtered distances, presence state, and FSM transitions.
- Flushes periodically to reduce flash wear.

Logging is entirely optional but very useful for development and debugging complex edge cases.

### ToFFilter

```cpp
#include <ToFFilter.h>
```

A helper filter for raw VL53L1X readings:

- Rejects out‑of‑range samples.
- Smooths distance using an internal low‑pass / median strategy.
- Publishes updated filtered values at a fixed interval.

Two filter instances are used internally (`leftFilter_`, `rightFilter_`) to produce stable depth signals for the FSM.

### VL53L1X

```cpp
#include <VL53L1X.h>
```

The low‑level time‑of‑flight sensor driver:

- One instance per side (`leftToF_`, `rightToF_`).
- The library configures timing budget, inter‑measurement period, and range mode depending on mount mode.

Addresses are fixed internally to 0x2A (left) and 0x2B (right).

---

## Namespace

All symbols are contained in the `people_counter` namespace:

```cpp
using people_counter::PeopleCounter;
```

---

## Class: PeopleCounter

### Purpose

High‑level façade around two VL53L1X sensors and a door‑crossing state machine. The class owns sensors, filters, preferences, and logging, and exposes a minimal public API:

- `begin()` / `loop()` for lifecycle.
- Configuration helpers (`setMountMode`, `setLeftOutside`, etc.).
- Counter access (`enterCount`, `exitCount`, `consumeDelta`).
- Calibration and preference management.

### Configuration struct: PeopleCounter::Config

```cpp
struct Config {
    int sdaPin = 22;
    int sclPin = 21;
    int xshutLeftPin = 18;
    int xshutRightPin = 19;
    bool leftIsOutside = true;
    uint8_t sensorMode = 0; // 0=both,1=left,2=right
    const char* prefsNamespace = "doorcntr";
    const char* logPath = "/session.txt";
};
```

Fields:

- **sdaPin**, **sclPin** – I²C pins to which both VL53L1X sensors are connected.
- **xshutLeftPin**, **xshutRightPin** – GPIO pins driving the XSHUT lines to individually reset/assign addresses to the two sensors.
- **leftIsOutside** – logical orientation of the installation:
  - `true`: the left sensor sees the "outside" side of the door.
  - `false`: the right sensor is outside.
  This affects how L→R vs R→L crossings are mapped to enter vs exit.
- **sensorMode** – which sensors are active:
  - `0`: use both sensors (recommended and default).
  - `1`: only left sensor active.
  - `2`: only right sensor active.
- **prefsNamespace** – NVS namespace used by `Preferences` to store calibration and configuration.
- **logPath** – SPIFFS path of the session log file. If `nullptr` or SPIFFS is not mounted, logging is disabled.

Usage example:

```cpp
people_counter::PeopleCounter counter;
people_counter::PeopleCounter::Config cfg;
cfg.leftIsOutside = true;        // door orientation
cfg.prefsNamespace = "doorcntr"; // NVS namespace
cfg.logPath = "/door_session.txt";

if (counter.begin(cfg) != people_counter::PeopleCounter::Result::Ok) {
    Serial.println("PeopleCounter init failed");
}
```

### Enum: PeopleCounter::MountMode

```cpp
enum class MountMode : uint8_t { Side = 0, Overhead = 1 };
```

Describes how the sensors are mounted:

- **Side** – sensors on the side of the doorway, looking horizontally across.
- **Overhead** – sensors above the doorway, looking down.

The library chooses different timing budgets and thresholds internally for each mode.

### Enum: PeopleCounter::Result

```cpp
enum class Result { Ok, InitError, SensorError, FileError };
```

Return codes for `begin()`:

- **Ok** – initialization succeeded.
- **InitError** – generic configuration or I²C error.
- **SensorError** – one or both VL53L1X sensors failed to initialize or start.
- **FileError** – SPIFFS logging file could not be opened/created.

---

## Public API

### Constructor / Destructor

```cpp
virtual ~PeopleCounter() = default;
```

The default destructor releases any owned resources (sensors, preferences, file handles). You typically allocate `PeopleCounter` as a global or static object.

### begin

```cpp
Result begin(const Config& cfg);
```

Initializes the people counter:

- Configures I²C and XSHUT pins.
- Brings up left/right VL53L1X sensors and assigns addresses.
- Configures filters and baseline distances.
- Opens preferences storage and loads stored calibration.
- Optionally opens a SPIFFS log file.

Returns a `Result` indicating success or the type of failure.

Call this once from `setup()` before using `loop()`.

### loop

```cpp
void loop();
```

Main processing step; must be called frequently from `loop()`:

- Reads current distances from the active ToF sensors.
- Updates filters and presence state for each side.
- Advances the internal door‑crossing finite state machine.
- Updates entry/exit counters when complete passes are detected.
- Writes periodic status/log entries if logging is enabled.

The frequency does not have to be fixed; calling it as often as your main loop permits is sufficient.

### resetCounters

```cpp
void resetCounters();
```

Resets the internal entry and exit counters to zero without affecting current state or calibration. Use this if you want to start counting from a clean slate.

### enterCount / exitCount

```cpp
uint32_t enterCount() const;
uint32_t exitCount() const;
```

Returns the number of detected entries and exits since the last reset:

- `enterCount()` – count of people that crossed from outside to inside.
- `exitCount()` – count of people that crossed from inside to outside.

Both counters are monotonically increasing until `resetCounters()` or `consumeDelta()` is called.

### consumeDelta

```cpp
// Returns net delta (enter - exit) and resets both counters to zero.
// Positive: more entries; Negative: more exits; Zero: no net change.
int32_t consumeDelta();
```

Computes the net flow of people and resets the internal counters:

- **Return value**: `enterCount() - exitCount()`.
  - `> 0` → more people entered than left.
  - `< 0` → more people left than entered.
  - `== 0` → no net change.
- Side effect: sets both `enterCount_` and `exitCount_` to zero.

This is ideal for periodic reporting, for example every 30 seconds via HTTP:

```cpp
int32_t delta = counter.consumeDelta();
currentOccupancy += delta; // track total inside
// send delta or currentOccupancy to server
```

### setMountMode / mountMode

```cpp
void setMountMode(MountMode mode);
MountMode mountMode() const;
```

Changes or queries the current mount mode:

- Updates internal timing budgets and thresholds tailored for side vs overhead installations.
- Does not re‑initialize sensors; call `begin()` first.

### setSensorMode / sensorMode

```cpp
void setSensorMode(uint8_t mode);
uint8_t sensorMode() const;
```

Configures which sensors are active at runtime:

- `0` – both sensors.
- `1` – left only.
- `2` – right only.

This can be useful for diagnostics or if one sensor is permanently blocked.

### setLeftOutside / leftOutside

```cpp
void setLeftOutside(bool leftOutside);
bool leftOutside() const;
```

Defines which side of the doorway is considered "outside":

- `true` – left sensor measures the outside side.
- `false` – right sensor is outside.

The state machine uses this flag to map movement direction to entry vs exit.

### setUserThreshold / userThreshold

```cpp
void setUserThreshold(int thresholdMm);
int userThreshold() const;
```

Overrides the automatically detected depth threshold for presence detection:

- `thresholdMm >= 0` – force this value as the presence threshold (in mm).
- `thresholdMm < 0` – return to automatic thresholding based on baseline.

Use this if the automatic calibration is not accurate enough for your installation.

### savePreferences / loadPreferences / resetPreferences

```cpp
void savePreferences();
void loadPreferences();
void resetPreferences();
```

High‑level wrappers around internal NVS storage:

- **savePreferences()** – writes current configuration (baselines, threshold override, mount/sensor mode, direction) to flash under `prefsNamespace`.
- **loadPreferences()** – loads previously saved values and applies them. Called automatically during `begin()`.
- **resetPreferences()** – clears stored values and reverts to library defaults.

### startCalibration

```cpp
void startCalibration(uint16_t seconds, bool saveAfter, bool requireClear = false);
```

Starts an automatic calibration session for a given duration:

- **seconds** – how long the calibration phase should last.
- **saveAfter** – if `true`, computed baselines and thresholds are saved to preferences at the end.
- **requireClear** – if `true`, the algorithm first waits for a period where the doorway is clear (no presence) before sampling.

During calibration, the library collects distance samples to compute stable baselines for each sensor.

Call this when installing the system or after changing the physical setup.

---

## Internal design notes

The header also declares several private helpers (implemented in `PeopleCounter.cpp`):

- `configureFilters_()` – sets up `ToFFilter` instances for both sensors.
- `isInvalidRaw_()` – validates raw VL53L1X readings.
- `readSensors_()` – performs a single sensor read and updates filtered values.
- `updatePresence_()` – converts depth changes into boolean presence for each side.
- `applyIdleBaselineAdapt_()` – slowly adapts baselines when the doorway is idle.
- `sortArray_()` / `trimmedMedian_()` – utilities for calibration statistics.
- `savePrefs_()`, `loadPrefs_()`, `resetPrefsInternal_()` – low‑level preference management.
- `printStatus_()` – optional debug printing of the FSM state and raw/filtered values.
- `initTOFPair_()`, `reinitSensorsFromMode_()` – sensor bring‑up and reinitialization.
- `startCalibrationSeconds_()` – implementation detail for `startCalibration()`.

The nested class `DoorCounterFSM` encapsulates the full door‑crossing finite state machine. It is intentionally not exposed in the public API; instead, `PeopleCounter` surfaces a small, stable interface focused on occupancy metrics.

---

## Typical usage pattern

1. **Create and configure** a `PeopleCounter` instance (global or static).
2. **Call `begin(cfg)`** once in `setup()`, and verify the returned `Result`.
3. Optionally **start calibration** with `startCalibration()` after ensuring the doorway is clear.
4. In your main `loop()`, **call `peopleCounter.loop()` frequently**.
5. Periodically read and/or consume counts:

```cpp
void loop() {
    peopleCounter.loop();

    static uint32_t lastReport = 0;
    uint32_t now = millis();
    if (now - lastReport >= 30000) { // every 30 seconds
        lastReport = now;
        int32_t delta = peopleCounter.consumeDelta();
        currentOccupancy += delta;
        Serial.printf("Net flow: %ld, current occupancy: %ld\n",
                      (long)delta, (long)currentOccupancy);
    }
}
```

6. Use `savePreferences()` after calibration to persist tuning across restarts.

---

## Error handling and limitations

- If only one sensor is available or working, the FSM still operates but some complex cases (two people crossing, blocking) may be less accurate.
- SPIFFS logging is optional; the library continues to work if the log file cannot be opened (returns `FileError` on `begin()`).
- The algorithm is tuned for typical walking speeds through a standard doorway; very fast motions, long blocking, or unusual movement patterns may still confuse the state machine. These edge cases are logged in the session log for later analysis.

This documentation is focused on the public API and typical integration patterns; for deeper algorithmic details, see `door_counter_fsm_analysis.md` in the project root.

