#include "OfflineBuffer.h"

#include <SPIFFS.h>
#include <Arduino.h>

struct OfflineBufferHeader {
    uint32_t magic;      // 'OBFU'
    uint16_t version;    // 1
    uint16_t reserved;
    uint32_t capacity;
    uint32_t count;
};

static const uint32_t OFFLINE_BUFFER_MAGIC   = 0x4F424655u; // 'OBFU'
static const uint16_t OFFLINE_BUFFER_VERSION = 1;

OfflineBuffer::OfflineBuffer()
    : _data(nullptr), _capacity(0), _size(0) {}

OfflineBuffer::~OfflineBuffer() {
    deinit();
}

bool OfflineBuffer::init(size_t capacity) {
    deinit();
    if (capacity == 0) {
        return false;
    }
    _data = new (std::nothrow) OfflineSample[capacity];
    if (!_data) {
        _capacity = 0;
        _size = 0;
        return false;
    }
    _capacity = capacity;
    _size = 0;
    return true;
}

void OfflineBuffer::deinit() {
    if (_data) {
        delete[] _data;
        _data = nullptr;
    }
    _capacity = 0;
    _size = 0;
}

void OfflineBuffer::addSample(const OfflineSample& sample) {
    if (!_data || _capacity == 0) {
        return;
    }

    if (_size < _capacity) {
        // shift [0.._size-1] to [1.._size]
        for (size_t i = _size; i > 0; --i) {
            _data[i] = _data[i - 1];
        }
        _data[0] = sample;
        ++_size;
    } else {
        // buffer full: drop oldest (at index _capacity-1)
        // shift [0.._capacity-2] to [1.._capacity-1]
        for (size_t i = _capacity - 1; i > 0; --i) {
            _data[i] = _data[i - 1];
        }
        _data[0] = sample;
    }
}

void OfflineBuffer::clear() {
    _size = 0;
}

const OfflineSample* OfflineBuffer::getSample(size_t index) const {
    if (!_data || index >= _size) {
        return nullptr;
    }
    return &_data[index];
}

bool OfflineBuffer::saveToFlash(const char* path) const {
    if (!_data || _capacity == 0) {
        return false;
    }

    File f = SPIFFS.open(path, FILE_WRITE);
    if (!f) {
        Serial.println("OfflineBuffer: Failed to open file for writing");
        return false;
    }

    OfflineBufferHeader hdr;
    hdr.magic    = OFFLINE_BUFFER_MAGIC;
    hdr.version  = OFFLINE_BUFFER_VERSION;
    hdr.reserved = 0;
    hdr.capacity = static_cast<uint32_t>(_capacity);
    hdr.count    = static_cast<uint32_t>(_size);

    size_t written = f.write(reinterpret_cast<const uint8_t*>(&hdr), sizeof(hdr));
    if (written != sizeof(hdr)) {
        Serial.println("OfflineBuffer: Failed to write header");
        f.close();
        return false;
    }

    if (_size > 0) {
        size_t bytesToWrite = _size * sizeof(OfflineSample);
        written = f.write(reinterpret_cast<const uint8_t*>(_data), bytesToWrite);
        if (written != bytesToWrite) {
            Serial.println("OfflineBuffer: Failed to write data");
            f.close();
            return false;
        }
    }

    f.close();
    return true;
}

bool OfflineBuffer::loadFromFlash(const char* path) {
    if (!SPIFFS.exists(path)) {
        return false;
    }

    File f = SPIFFS.open(path, FILE_READ);
    if (!f) {
        Serial.println("OfflineBuffer: Failed to open file for reading");
        return false;
    }

    OfflineBufferHeader hdr;
    size_t readBytes = f.read(reinterpret_cast<uint8_t*>(&hdr), sizeof(hdr));
    if (readBytes != sizeof(hdr)) {
        Serial.println("OfflineBuffer: Failed to read header");
        f.close();
        return false;
    }

    if (hdr.magic != OFFLINE_BUFFER_MAGIC || hdr.version != OFFLINE_BUFFER_VERSION) {
        Serial.println("OfflineBuffer: Header magic/version mismatch");
        f.close();
        return false;
    }

    if (!init(hdr.capacity)) {
        Serial.println("OfflineBuffer: Failed to allocate buffer");
        f.close();
        return false;
    }

    uint32_t count = hdr.count;
    if (count > _capacity) {
        count = static_cast<uint32_t>(_capacity);
    }

    if (count > 0) {
        size_t bytesToRead = count * sizeof(OfflineSample);
        readBytes = f.read(reinterpret_cast<uint8_t*>(_data), bytesToRead);
        if (readBytes != bytesToRead) {
            Serial.println("OfflineBuffer: Failed to read data");
            f.close();
            return false;
        }
    }

    _size = count;

    f.close();

    // Remove file after successful load so it's only consumed once
    SPIFFS.remove(path);

    return true;
}

