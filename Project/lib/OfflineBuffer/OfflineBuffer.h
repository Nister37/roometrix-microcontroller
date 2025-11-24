#pragma once

#include <stddef.h>
#include <stdint.h>

struct OfflineSample {
    int16_t  co2;          // ppm (or -1 if invalid)
    float    temperature;  // °C (or NAN if invalid)
    float    humidity;     // %RH (or NAN if invalid)
    uint16_t tvoc;         // ppb (or 0 / sentinel if invalid)
    float    noise;        // dB (or some SPL-like unit)
    int16_t  occupancy;    // occupancy delta for this sample (can be 0)
    uint32_t timestamp;    // Unix timestamp (seconds since epoch) when sample was taken
};

class OfflineBuffer {
public:
    OfflineBuffer();
    ~OfflineBuffer();

    // Allocate space for 'capacity' samples on the heap
    bool init(size_t capacity);

    // Free allocated memory and reset internal state
    void deinit();

    // Add a sample at index 0 (newest), dropping the oldest when full
    void addSample(const OfflineSample& sample);

    // Number of stored samples
    size_t size() const { return _size; }
    bool empty() const { return _size == 0; }

    // Remove all samples (RAM only)
    void clear();

    // Read-only indexed access; index 0 is newest
    const OfflineSample* getSample(size_t index) const;

    // -------- SPIFFS backup helpers --------

    // Save current buffer contents into SPIFFS file. Overwrites existing file.
    bool saveToFlash(const char* path = "/offline_buffer.bin") const;

    // Load buffer contents from SPIFFS file (if present). Overwrites current contents.
    bool loadFromFlash(const char* path = "/offline_buffer.bin");

private:
    OfflineSample* _data;   // heap pointer
    size_t         _capacity;
    size_t         _size;
};

