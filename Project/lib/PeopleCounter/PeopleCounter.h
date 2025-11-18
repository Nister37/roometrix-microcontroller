#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include <SPIFFS.h>
#include <ToFFilter.h>
#include <VL53L1X.h>

namespace people_counter {

class PeopleCounter {
public:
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

    enum class MountMode : uint8_t { Side = 0, Overhead = 1 };

    enum class Result { Ok, InitError, SensorError, FileError };

    virtual ~PeopleCounter() = default;

    Result begin(const Config& cfg);
    void loop();

    void resetCounters();
    uint32_t enterCount() const;
    uint32_t exitCount() const;
    // Returns net delta (enter - exit) and resets both counters to zero.
    // Positive: more entries; Negative: more exits; Zero: no net change.
    int32_t consumeDelta();
    // Returns current estimated occupancy (entries minus exits).
    int32_t currentOccupancy() const { return occupancy_; }
    // Returns the net occupancy change since the last call to this method
    // (positive = more entries, negative = more exits) and resets the
    // internal short-window accumulator.
    int32_t getOccupancyDelta();
    // Returns the cumulative occupancy delta since the last explicit reset.
    int32_t occupancyDeltaSinceReset() const { return occupancyDeltaSinceReset_; }
    // Resets the cumulative occupancy delta since reset (used after each
    // successful HTTP POST so the next send reports only new changes).
    void resetOccupancyDeltaSinceReset() { occupancyDeltaSinceReset_ = 0; }

    void setMountMode(MountMode mode);
    MountMode mountMode() const;

    void setSensorMode(uint8_t mode);
    uint8_t sensorMode() const;

    void setLeftOutside(bool leftOutside);
    bool leftOutside() const;

    void setUserThreshold(int thresholdMm);
    int userThreshold() const;

    void savePreferences();
    void loadPreferences();
    void resetPreferences();

    void startCalibration(uint16_t seconds, bool saveAfter, bool requireClear = false);

    // Enables or disables verbose occupancy-debug logging. When enabled,
    // Enter/Exit events are logged with their triggering condition.
    void setDebugEnabled(bool enabled) { debugEnabled_ = enabled; }
    bool debugEnabled() const { return debugEnabled_; }

private:
    // Configuration
    Config config_{};
    MountMode mountMode_ = MountMode::Side;
    uint8_t sensorMode_ = 0; // 0=both,1=left,2=right
    bool leftIsOutside_ = true;

    // ToF sensors and filtering
    VL53L1X leftToF_{};
    VL53L1X rightToF_{};
    ToFFilter leftFilter_{};
    ToFFilter rightFilter_{};

    Preferences prefs_;

    bool okLeft_  = false;
    bool okRight_ = false;

    // Baselines and thresholds
    int baselineLeftMm_  = 1000;
    int baselineRightMm_ = 1000;
    int userThresholdMm_ = -1; // override if >= 0

    // Raw and filtered readings
    uint16_t lastLeftMm_  = 0;
    uint16_t lastRightMm_ = 0;
    double   lastLeftFiltered_  = NAN;
    double   lastRightFiltered_ = NAN;
    uint16_t lastLeftGoodMm_  = 1000;
    uint16_t lastRightGoodMm_ = 1000;

    struct Presence {
        bool present = false;
        int onCount = 0;
        int offCount = 0;
        int lastDepth = 0;
        uint32_t actMs = 0;
        uint32_t relMs = 0;
    };

    Presence presenceLeft_{};
    Presence presenceRight_{};

    uint32_t enterCount_ = 0;
    uint32_t exitCount_  = 0;
    // Net occupancy delta (enter - exit) since last consumer read.
    int32_t occupancyDelta_ = 0;
    // Cumulative occupancy since the beginning of the session. This is
    // updated whenever a person enters or leaves and can be queried via
    // currentOccupancy().
    int32_t occupancy_ = 0;
    // Accumulated occupancy delta since last explicit reset for use by
    // higher-level components (e.g. HTTPApi) that want a net delta
    // between transmissions.
    int32_t occupancyDeltaSinceReset_ = 0;

    File logFile_{};
    uint32_t lastFlushMs_ = 0;

    // Idle tracking
    uint32_t idleEnteredAt_ = 0;

    // Calibration buffers
    static constexpr size_t CalBufMax = 512;
    uint16_t calBufLeft_[CalBufMax]{};
    uint16_t calBufRight_[CalBufMax]{};

    // Config mode (auto-calibration after clear window)
    bool     cfgArmed_ = false;
    uint16_t cfgSeconds_ = 10;
    uint32_t cfgClearWindowMs_ = 10000;
    uint32_t cfgClearStarted_ = 0;

    // Forward declarations of internal helpers (implemented in .cpp)
    class DoorCounterFSM;

    void configureFilters_();
    static bool isInvalidRaw_(uint16_t v);
    void readSensors_();
    void updatePresence_();
    void applyIdleBaselineAdapt_();
    static void sortArray_(uint16_t* arr, size_t n);
    static uint16_t trimmedMedian_(uint16_t* arr, size_t n);

    void savePrefs_();
    void loadPrefs_();
    void resetPrefsInternal_();

    void printStatus_(const char* reason = nullptr);
    bool initTOFPair_();
    void reinitSensorsFromMode_();
    void startCalibrationSeconds_(uint16_t seconds, bool saveAfter, bool requireClear);

    // Control whether to emit periodic Serial status lines (default: off)
    bool serialStatusEnabled_ = false;
    // When true, emit detailed debug lines for every occupancy event.
    bool debugEnabled_ = false;

    // Internal helpers called when an ENTER or EXIT event is detected by the FSM.
    void handleEnterEvent(const char* reason);
    void handleExitEvent(const char* reason);
};

} // namespace people_counter
