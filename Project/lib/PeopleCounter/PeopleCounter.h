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

    // Simple health status for ToF sensors and CO2 sensor
    struct SensorHealth {
        bool healthy = false;
        uint8_t consecutiveErrors = 0;
        uint8_t reinitAttempts = 0;
        uint32_t lastOkMs = 0;
        uint32_t lastErrorMs = 0;
    };

    virtual ~PeopleCounter() = default;

    Result begin(const Config& cfg);
    void loop();

    void resetCounters();
    uint32_t enterCount() const;
    uint32_t exitCount() const;
    int32_t consumeDelta();
    int32_t currentOccupancy() const { return occupancy_; }
    int32_t getOccupancyDelta();
    int32_t occupancyDeltaSinceReset() const { return occupancyDeltaSinceReset_; }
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

    // Enables or disables verbose occupancy-debug logging.
    void setDebugEnabled(bool enabled) { debugEnabled_ = enabled; }
    bool debugEnabled() const { return debugEnabled_; }

    // New: public health accessors
    const SensorHealth& leftSensorHealth() const { return leftHealth_; }
    const SensorHealth& rightSensorHealth() const { return rightHealth_; }
    bool isLeftHealthy() const { return leftHealth_.healthy; }
    bool isRightHealthy() const { return rightHealth_.healthy; }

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

    // Per-sensor health state
    SensorHealth leftHealth_{};
    SensorHealth rightHealth_{};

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
    int32_t occupancyDelta_ = 0;
    int32_t occupancy_ = 0;
    int32_t occupancyDeltaSinceReset_ = 0;

    File logFile_{};
    uint32_t lastFlushMs_ = 0;

    uint32_t idleEnteredAt_ = 0;

    static constexpr size_t CalBufMax = 512;
    uint16_t calBufLeft_[CalBufMax]{};
    uint16_t calBufRight_[CalBufMax]{};

    bool     cfgArmed_ = false;
    uint16_t cfgSeconds_ = 10;
    uint32_t cfgClearWindowMs_ = 10000;
    uint32_t cfgClearStarted_ = 0;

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

    bool serialStatusEnabled_ = false;
    bool debugEnabled_ = false;

    void handleEnterEvent(const char* reason);
    void handleExitEvent(const char* reason);
};

} // namespace people_counter
