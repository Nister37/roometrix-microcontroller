# INMP441 Real-time SPL Plotter

A Python tool for visualizing sound pressure level (SPL) data from the INMP441 microphone connected to ESP32 in real-time.

## Overview

`mic_plot.py` is a diagnostic and visualization tool that:
- Reads SPL data from ESP32 via serial (USB)
- Applies exponential moving average (EMA) smoothing
- Displays real-time plot with ~30 FPS update rate
- Handles ESP32 reset prevention and boot message filtering

**Author**: Paweł Ryfiak
**Date**: 2025-11-24  
**Project**: Roometrix ESP32 Firmware  
**Location**: `tools/mic_plot.py`

---

## Requirements

### Hardware
- ESP32 development board with INMP441 microphone connected
- USB cable (data + power capable)
- Windows PC with available COM port

### Software
- Python 3.7 or newer
- Required Python packages:
  ```bash
  pip install pyserial matplotlib
  ```

---

## Setup Guide

### ✅ Step 1: Connect ESP32 and Find COM Port

**Windows:**

1. Open **Device Manager** → **Ports (COM & LPT)**
2. Connect ESP32 via USB
3. Note which COM port appears (e.g., `COM3`, `COM5`, `COM7`)
4. If no port appears:
   - Try different USB cable (some are power-only)
   - Install CP2102 or CH340 USB-to-Serial drivers
   - Check cable connection

**Example:**
```
Device Manager
└── Ports (COM & LPT)
    ├── COM1 (Communications Port)
    ├── COM3 (Silicon Labs CP210x USB to UART Bridge)  <-- This one!
    └── COM5 (Prolific USB-to-Serial Comm Port)
```

Edit `tools/mic_plot.py` and set your port:

```python
PORT = "COM3"      # <-- Change to your COM port (COM5, COM7, etc.)
```

**Linux:**
- Check `/dev/ttyUSB0` or `/dev/ttyACM0`
- Add user to dialout group: `sudo usermod -a -G dialout $USER`
- May need to logout/login after adding to group

**macOS:**
- Check `/dev/cu.usbserial-*` or `/dev/cu.SLAB_USBtoUART`

### ✅ Step 2: Run mic_plot.py from Terminal

Navigate to the `tools/` folder where the file is located and run:

```bash
python mic_plot.py
```

Or if you have multiple Python versions installed:

```bash
python3 mic_plot.py
```

**Expected Output:**
```
Starting real-time SPL plot...
Port: COM3 @ 115200 baud
Window: 600 samples, EMA alpha: 0.85
Press Ctrl+C to stop
```

A matplotlib window will appear showing the real-time SPL plot.

### ✅ Step 3: Important - ESP32 Resets When Opening Serial Port

⚠️ **The most important thing**: ESP32 resets when you open a serial port!

Your script handles this automatically:

```python
ser = serial.Serial(PORT, BAUD, timeout=1, rtscts=False, dsrdtr=False)
ser.setDTR(False)  # Disable DTR - prevents ESP32 reset
ser.setRTS(False)  # Disable RTS - prevents ESP32 reset
time.sleep(1.2)    # Wait for ESP32 to stabilize
ser.reset_input_buffer()  # Clear boot messages and garbage
```

**This removes:**
- Boot logs
- Garbage data
- Reset messages
- Corrupted lines like:
  ```
  rst:0x1 (POWERON_RESET)
  load 0x3fff0030
  configsip: 0, SPIWP:0xee
  ```

**Result**: The plot works immediately without waiting for ESP32 to reboot.

### ✅ Step 4: mic_plot.py Opens Plot Automatically

If everything works correctly, you will see:

✅ **Plot window** displaying:
- Y-axis: **0 to 120 dB** scale
- X-axis: Sample number (0 to 600)
- Blue line with EMA smoothing
- Grid for easy reading

✅ **Updates** at approximately **30 times per second** (~30 FPS)

✅ **SPL values** from ESP32 in format:
```
SPL,73.41
SPL,54.10
SPL,39.55
```

The plot line will start drawing within 1-2 seconds of opening.

---

## 🔧 If Plot is Empty...

### Check: Is Your ESP32 Sending Data in the Correct Format?

Your current C++ code sends:
```cpp
SPL,73.41
SPL,54.10
SPL,39.55
```

**The Python script expects EXACTLY this format:**
- Line starts with `SPL,`
- Followed by a floating-point number
- Ends with newline (`\n`)

**To verify ESP32 is sending data:**

1. Open PlatformIO serial monitor:
   ```bash
   pio device monitor
   ```

2. Look for lines like `SPL,XX.XX`

3. If you see these lines, the format is correct

4. If you DON'T see these lines:
   - Check INMP441 wiring (SDA, SCL, power)
   - Verify INMP441 initialization in firmware
   - Check `mic.readSPL(spl)` is being called in loop
   - Make sure `Serial.printf("SPL,%.2f\n", spl)` is present

**Example ESP32 code that works:**

```cpp
#include "INMP441.h"

INMP441 mic;

void setup() {
    Serial.begin(115200);
    mic.begin();
}

void loop() {
    float spl;
    if (mic.readSPL(spl)) {
        Serial.printf("SPL,%.2f\n", spl);  // EXACTLY this format
    }
    // Other code...
}
```

---

## Configuration Options

Edit `tools/mic_plot.py` to customize:

```python
PORT = "COM3"      # Your COM port
BAUD = 115200      # Serial baud rate (must match ESP32)
WINDOW = 600       # Number of points on plot (10s at 60 samples/s)
ALPHA = 0.85       # Smoothing: higher = smoother (0..1)
```

### Smoothing (ALPHA)

- **ALPHA = 0.85**: Moderate smoothing (recommended)
- **ALPHA = 0.95**: Heavy smoothing, slower response to changes
- **ALPHA = 0.70**: Light smoothing, faster response, more noise
- **ALPHA = 0.50**: Minimal smoothing, very responsive, noisy

### Window Size (WINDOW)

- **WINDOW = 600**: ~10 seconds of history at 60 Hz
- **WINDOW = 300**: ~5 seconds (faster redraw)
- **WINDOW = 1200**: ~20 seconds (more history)

---

## How It Works

### EMA Smoothing

Exponential Moving Average reduces noise while maintaining responsiveness:

```python
spl_prev = ALPHA * spl_prev + (1 - ALPHA) * current_value
```

This creates a smooth line that still responds to changes quickly.

### Buffer Draining

To prevent plot lag when ESP32 sends data faster than we process:

```python
def read_latest_spl():
    """Drain the serial buffer and return only the LAST value"""
    last = None
    t_end = time.time() + 0.01   # Max 10ms per frame
    while ser.in_waiting and time.time() < t_end:
        line = ser.readline().decode("ascii", errors="ignore").strip()
        if line.startswith("SPL,"):
            _, v = line.split(",", 1)
            last = float(v)
    return last
```

This ensures smooth 30 FPS updates without lag accumulation.

---

## Troubleshooting

### ❌ "Serial port not found" Error

**Symptoms**: `serial.serialutil.SerialException: could not open port 'COM3'`

**Solutions**:

1. Check Device Manager for correct COM port
2. Close other programs using the serial port:
   - Arduino IDE
   - PuTTY
   - Other serial monitors
3. Reconnect ESP32 USB cable
4. Try different USB port on computer
5. Install/update USB-to-Serial drivers:
   - CP2102: [Silicon Labs drivers](https://www.silabs.com/developers/usb-to-uart-bridge-vcp-drivers)
   - CH340: Search "CH340 driver download"

### ❌ Plot Window Opens But Line is Empty

**Symptoms**: Window appears, axis visible, but no data line

**Solutions**:

1. **Verify ESP32 is sending data**:
   ```bash
   pio device monitor
   # Look for: SPL,73.41
   ```

2. **Check format is EXACTLY**: `SPL,<number>`
   - No extra spaces
   - Comma separator
   - Float number

3. **Check COM port** in script matches Device Manager

4. **Test with debug prints**:
   ```python
   # Add after ser.reset_input_buffer()
   print("Waiting for data...")
   for i in range(10):
       line = ser.readline().decode("ascii", errors="ignore").strip()
       print(f"Received: '{line}'")
   ```

### ❌ Plot Lags or Updates Slowly

**Symptoms**: Plot shows old data, doesn't keep up with real-time

**Solutions**:

1. **Reduce window size**:
   ```python
   WINDOW = 300  # Instead of 600
   ```

2. **Increase smoothing** (if data is very noisy):
   ```python
   ALPHA = 0.95
   ```

3. **Close other applications** (reduce CPU load)

4. **Check USB cable quality** (poor cable = data loss)

### ❌ ESP32 Resets Every Time Script Runs

**Symptoms**: ESP32 reboots when starting mic_plot.py

**Solutions**:

Verify these lines are present in script:
```python
ser.setDTR(False)
ser.setRTS(False)
```

If still resetting:
- Some boards have hardware auto-reset (check for jumpers)
- Try adding longer delay: `time.sleep(2.0)`

### ❌ Matplotlib Backend Error

**Symptoms**: `ImportError: No module named 'tkinter'` or GUI errors

**Solutions**:

1. **Install tkinter**:
   ```bash
   # Ubuntu/Debian
   sudo apt-get install python3-tk
   
   # Fedora
   sudo dnf install python3-tkinter
   ```

2. **Windows**: Reinstall Python with tkinter checked

3. **Try Qt backend**:
   ```bash
   pip install PyQt5
   ```
   
   Edit script:
   ```python
   matplotlib.use("QtAgg")  # Instead of TkAgg
   ```

---

## Expected SPL Values

| Environment | Typical SPL |
|-------------|-------------|
| Complete silence | 20-30 dB |
| Quiet room | 30-40 dB |
| Library | 35-45 dB |
| Normal conversation (1m) | 50-60 dB |
| Busy office | 60-70 dB |
| Vacuum cleaner | 70-80 dB |
| Loud music | 80-100 dB |
| Rock concert | 100-115 dB |
| Threshold of pain | 120 dB |

If your readings are consistently outside these ranges, check INMP441 calibration in firmware.

---

## Advanced Usage

### Save Data to CSV File

Add logging to save all readings:

```python
import csv

# After imports
csv_file = open("spl_log.csv", "w", newline="")
csv_writer = csv.writer(csv_file)
csv_writer.writerow(["Timestamp", "SPL_dB"])

# In main loop, when val is not None
if val is not None:
    csv_writer.writerow([time.time(), val])
    csv_file.flush()  # Write immediately

# In finally block
csv_file.close()
```

### Custom Y-axis Range

For quieter environments:

```python
ax.set_ylim(20, 80)  # Instead of 0-120
```

For louder environments:

```python
ax.set_ylim(40, 100)
```

### Multiple ESP32 Devices

To plot from multiple boards simultaneously, duplicate the serial connection and line plotting code with different ports and colors.

---

## Integration with Firmware

### Required Firmware Code

Your ESP32 must send data in this format:

```cpp
void loop() {
    float spl;
    if (mic.readSPL(spl)) {
        // CRITICAL: Use this exact format
        Serial.printf("SPL,%.2f\n", spl);
    }
}
```

**Key points:**
- `Serial.printf()` not `Serial.println()`
- Format string: `"SPL,%.2f\n"`
- Use `.2f` for 2 decimal places (e.g., 73.41)
- Always ends with `\n` newline

---

## See Also

- **[INMP441.md](INMP441.md)** — INMP441 microphone library documentation with technical glossary
- **[platformio.md](platformio.md)** — Build system configuration
- **[README.md](../README.md)** — Main project documentation

---
