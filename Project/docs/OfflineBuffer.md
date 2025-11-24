# OfflineBuffer

`OfflineBuffer` is a lightweight in-RAM circular history of sensor samples used by `HTTPApi` to buffer data while the device is offline. It also supports periodic backup to SPI flash (SPIFFS) so that unsent data survives power loss and reboot.

## OfflineSample structure

Each entry in the buffer is an `OfflineSample` struct:

```cpp
struct OfflineSample {
    int16_t  co2;          // ppm (or -1 if invalid)
    float    temperature;  // °C (or NAN if invalid)
    float    humidity;     // %RH (or NAN if invalid)
    uint16_t tvoc;         // ppb (or 0 / sentinel if invalid)
    float    noise;        // dB (SPL-like)
    int16_t  occupancy;    // occupancy delta for this sample (can be 0)
    uint32_t timestamp;    // Unix timestamp (seconds since epoch) when sample was taken
};
```

As of **24 November 2025**, the buffer now stores a Unix timestamp (seconds since epoch) for each sample. When bulk uploading to the backend, each reading includes its actual capture timestamp converted to ISO 8601 format.

### Disclaimer
```
The library is still in development and may change in future releases as for 24th November 2025.
```
## Buffer semantics

- The primary buffer lives in RAM as a dynamically allocated array of `OfflineSample`.
- Capacity is configured at runtime (for this project: ~36 hours of data at 30 s intervals ≈ 4320 samples).
- Index `0` always contains the **newest** sample; higher indices are older.
- When adding a sample:
  - If `_size < _capacity`:
    - Elements in range `[0 .. _size-1]` are shifted one position to the right.
    - New sample is written at index `0`.
    - `_size` is incremented.
  - If `_size == _capacity` (buffer full):
    - Elements in range `[0 .. _capacity-2]` are shifted to `[1 .. _capacity-1]`.
    - The oldest sample (previously at index `_capacity-1`) is dropped.
    - New sample is written at index `0`.

This yields a fixed-size, "drop oldest" history where `getSample(0)` is always the most recent reading and `getSample(size-1)` is the oldest retained reading.

## API overview

`OfflineBuffer` is declared in `lib/OfflineBuffer/OfflineBuffer.h` and implemented in `lib/OfflineBuffer/OfflineBuffer.cpp`.

```cpp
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
    size_t size() const;
    bool empty() const;

    // Remove all samples (RAM only)
    void clear();

    // Read-only indexed access; index 0 is newest
    const OfflineSample* getSample(size_t index) const;

    // -------- SPIFFS backup helpers --------

    // Save current buffer contents into SPIFFS file. Overwrites existing file.
    bool saveToFlash(const char* path = "/offline_buffer.bin") const;

    // Load buffer contents from SPIFFS file (if present). Overwrites current contents.
    bool loadFromFlash(const char* path = "/offline_buffer.bin");
};
```

### Dynamic allocation

`init(size_t capacity)` allocates the underlying array on the heap using `new OfflineSample[capacity]`. `deinit()` and the destructor free this memory with `delete[]`.

If `init()` fails (e.g. not enough heap), `_data` is set to `nullptr` and `size() == 0`.

### Indexing

- `size()` returns the number of valid samples (0 ≤ `size` ≤ `capacity`).
- `getSample(index)` returns `nullptr` when `index >= size()`.
- By convention:
  - index 0 = newest sample,
  - index `size()-1` = oldest sample.

## SPIFFS backup format

`OfflineBuffer` can persist its content to SPI flash using SPIFFS. This is controlled by `saveToFlash()` and `loadFromFlash()`.

### Header

A small binary header is written before the raw samples:

```cpp
struct OfflineBufferHeader {
    uint32_t magic;      // 0x4F424655u ('OBFU')
    uint16_t version;    // currently 1
    uint16_t reserved;   // 0
    uint32_t capacity;   // capacity of the buffer when saved
    uint32_t count;      // number of valid samples stored
};
```

- `magic` is a constant marker used to validate that the file contains an `OfflineBuffer`.
- `version` allows future changes to the file format.
- `capacity` and `count` describe how many samples were present.

### saveToFlash()

```cpp
bool OfflineBuffer::saveToFlash(const char* path) const;
```

1. Opens the file with `SPIFFS.open(path, FILE_WRITE)`.
2. Writes an `OfflineBufferHeader` with current `_capacity` and `_size`.
3. Writes `_size * sizeof(OfflineSample)` bytes from the `_data` array.
4. Returns `true` on success, `false` on any I/O error.

The file is overwritten on each call; no appending is performed.

### loadFromFlash()

```cpp
bool OfflineBuffer::loadFromFlash(const char* path);
```

1. Checks `SPIFFS.exists(path)`; if the file does not exist, returns `false`.
2. Opens the file read-only.
3. Reads and validates the header:
   - `magic` must equal `0x4F424655u`.
   - `version` must be `1`.
4. Calls `init(header.capacity)` to allocate an internal array large enough for the saved data.
5. Clamps `header.count` to the current `_capacity` as a safety measure.
6. Reads that many `OfflineSample` entries directly into `_data`.
7. Sets `_size` accordingly.
8. Closes the file.
9. Removes the file via `SPIFFS.remove(path)` so it is only consumed once.

On any error during read or validation, the method returns `false` and leaves the buffer in a cleared state.

## Interaction with HTTPApi

`HTTPApi` owns a single `OfflineBuffer` instance:

- Samples are collected every `_sampleIntervalMs` (30 s) using `readSensorsIntoSample()`.
- When Wi-Fi is disconnected or the API is not yet online (`_isOnline == false`), new samples are stored via `_offlineBuffer.addSample(sample)`.
- When the device is online and there are buffered samples, `HTTPApi::handle()` first sends them via the bulk endpoint `/api/v1/sensor/bulk` using `sendBufferedReadings()`.
- Periodically (every 6 hours), if the buffer is non-empty, it is written to SPIFFS using `_offlineBuffer.saveToFlash()`.
- On boot, `HTTPApi::restoreOfflineBufferFromFlash()` calls `_offlineBuffer.loadFromFlash()` to restore pending samples and delete the backup file.

This design ensures that:

- Sensor data is not lost while offline (up to the configured RAM capacity),
- Pending data survives power loss and reboots,
- Online behaviour of the primary `/api/v1/sensor` endpoint remains unchanged when the buffer is empty.
