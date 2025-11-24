# Roometrix Tools

Python utilities for debugging and visualizing ESP32 sensor data.

**Author**: Paweł Ryfiak  
**Reviewer**: Ronalds Sauksman
**Date**: 2025-11-24

---

## Available Tools

### mic_plot.py - Real-time SPL Plotter

Visualizes sound pressure level (SPL) data from the INMP441 microphone in real-time.

**Quick Start:**

1. Install dependencies:
   ```bash
   pip install pyserial matplotlib
   ```

2. Edit `mic_plot.py` and set your COM port:
   ```python
   PORT = "COM3"  # Change to your port
   ```

3. Run the plotter:
   ```bash
   python mic_plot.py
   ```

**Full Documentation**: See **[docs/mic_plot.md](../docs/mic_plot.md)** for complete setup guide, troubleshooting, and advanced configuration.

---

## Requirements

- Python 3.7 or newer
- ESP32 connected via USB
- Firmware running with sensor output enabled

---

## See Also

- **[docs/mic_plot.md](../docs/mic_plot.md)** — Complete documentation for mic_plot.py
- **[docs/INMP441.md](../docs/INMP441.md)** — INMP441 microphone library documentation
- **[README.md](../README.md)** — Main project documentation

### ✅ Step 2: Configure Script

Edit `mic_plot.py` and set your COM port:

```python
PORT = "COM3"      # <-- Change to your COM port
```

**Optional Configuration:**

```python
BAUD = 115200      # Serial baud rate (must match ESP32)
WINDOW = 600       # Number of points on plot (10s at 60 samples/s)
ALPHA = 0.85       # Smoothing: higher = smoother (0..1)
```

### ✅ Step 3: Run the Plotter

Open terminal in the `tools/` directory and run:

```bash
python mic_plot.py
```

Or if you have multiple Python versions:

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

---

## How It Works

### ESP32 Reset Prevention

⚠️ **Important**: Opening a serial port normally resets the ESP32!

The script prevents this by:

```python
ser = serial.Serial(PORT, BAUD, timeout=0, rtscts=False, dsrdtr=False)
ser.setDTR(False)  # Disable DTR to prevent ESP32 reset
ser.setRTS(False)  # Disable RTS to prevent ESP32 reset
time.sleep(1.0)    # Wait for ESP32 to stabilize
ser.reset_input_buffer()  # Clear boot messages and garbage
```

This eliminates:
- Boot messages (e.g., `rst:0x1 (POWERON_RESET)`)
- Garbage data from ESP32 startup
- Unexpected resets during monitoring
- Corrupted lines like `load 0x3fff0030`

**Result**: The plot works immediately without waiting for ESP32 to reboot.

### Data Format

The script expects ESP32 to send SPL data in this format:

```
SPL,73.41
SPL,54.10
SPL,39.55
```

Each line must:
- Start with `SPL,`
- Be followed by a floating-point number
- End with newline (`\n`)

**ESP32 Code Example:**

```cpp
float spl;
if (mic.readSPL(spl)) {
    Serial.printf("SPL,%.2f\n", spl);
}
```

### Buffer Draining Strategy

To prevent plot lag when ESP32 sends data faster than we can process:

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

This ensures:
- No accumulating lag
- Always displaying most recent data
- Smooth 30 FPS plot updates

### EMA Smoothing

Exponential Moving Average reduces noise while maintaining responsiveness:

```python
spl_prev = ALPHA * spl_prev + (1 - ALPHA) * current_value
```

- **ALPHA = 0.85**: Moderate smoothing (recommended)
- **ALPHA = 0.95**: Heavy smoothing, slower response
- **ALPHA = 0.5**: Light smoothing, fast response

---

## Plot Features

### Display

- **Title**: "INMP441 – Sound Pressure Level (from ESP32)"
- **X-axis**: Sample number (0 to WINDOW)
- **Y-axis**: dB SPL (0 to 120 dB)
- **Line**: Blue line with EMA smoothing
- **Grid**: Enabled for easy reading
- **Legend**: Shows "dB SPL (EMA)"

### Controls

- **Zoom**: Use matplotlib toolbar zoom tools
- **Pan**: Use matplotlib toolbar pan tools
- **Stop**: Press `Ctrl+C` in terminal
- **Window Resize**: Drag window edges

---

## Troubleshooting

### ❌ Empty Plot / No Data

**Symptoms**: Plot window opens but line stays empty

**Solutions**:

1. **Check ESP32 is sending data**:
   - Open serial monitor: `pio device monitor`
   - Look for lines like `SPL,73.41`
   - If no SPL lines, check INMP441 wiring and firmware

2. **Verify data format**:
   - Script expects: `SPL,<number>`
   - Check for extra spaces or different format

3. **Check COM port**:
   - Verify correct port in script
   - Try different port if multiple devices connected

4. **Test serial connection**:
   ```python
   # Add after ser.reset_input_buffer()
   print("Waiting for data...")
   for i in range(10):
       line = ser.readline().decode("ascii", errors="ignore").strip()
       print(f"Received: {line}")
   ```

### ❌ "Serial port not found" Error

**Symptoms**: `serial.serialutil.SerialException: could not open port 'COM3'`

**Solutions**:

1. Check Device Manager for correct COM port
2. Close other programs using the serial port (Arduino IDE, PuTTY, etc.)
3. Reconnect ESP32 USB cable
4. Try different USB port on computer
5. Install/update USB-to-Serial drivers

### ❌ Plot Lags Behind Real-time

**Symptoms**: Plot updates slowly, shows old data

**Solutions**:

1. **Reduce window size**:
   ```python
   WINDOW = 300  # Instead of 600
   ```

2. **Increase EMA smoothing** (if data is very noisy):
   ```python
   ALPHA = 0.95  # Heavier smoothing
   ```

3. **Check CPU usage**: Close other applications

### ❌ ESP32 Resets When Script Starts

**Symptoms**: ESP32 reboots every time script runs

**Solutions**:

Verify these lines are present:
```python
ser.setDTR(False)
ser.setRTS(False)
```

If problem persists:
- Check for hardware auto-reset circuit on ESP32 board
- Some boards have jumpers to disable auto-reset

### ❌ Matplotlib Backend Error

**Symptoms**: `ImportError: No module named 'tkinter'` or similar

**Solutions**:

1. **Install tkinter** (if missing):
   ```bash
   # Ubuntu/Debian
   sudo apt-get install python3-tk
   
   # Windows: Reinstall Python with tkinter checked
   ```

2. **Try different backend**:
   Edit script to force Qt:
   ```python
   matplotlib.use("QtAgg")  # Instead of TkAgg
   ```

3. **Install Qt backend**:
   ```bash
   pip install PyQt5
   ```

---

## Advanced Configuration

### Custom Y-axis Range

For quieter environments:

```python
ax.set_ylim(20, 80)  # Instead of 0-120
```

### Save Plot Data to File

Add logging functionality:

```python
import csv

# After spl_buf initialization
csv_file = open("spl_log.csv", "w", newline="")
csv_writer = csv.writer(csv_file)
csv_writer.writerow(["Timestamp", "SPL_dB"])

# In main loop, after val is read
if val is not None:
    csv_writer.writerow([time.time(), val])
    csv_file.flush()

# In finally block
csv_file.close()
```

### Multiple ESP32 Devices

Modify to support multiple serial ports:

```python
PORTS = ["COM3", "COM5"]
colors = ['blue', 'red']

for i, port in enumerate(PORTS):
    ser = serial.Serial(port, BAUD, ...)
    # Create separate lines for each device
```

---

## Expected Behavior

### Normal Operation

When working correctly, you should see:

1. **Startup**:
   ```
   Starting real-time SPL plot...
   Port: COM3 @ 115200 baud
   Window: 600 samples, EMA alpha: 0.85
   Press Ctrl+C to stop
   ```

2. **Plot window** opens immediately

3. **Line starts drawing** within 1-2 seconds

4. **Smooth updates** at ~30 FPS

5. **Values** typically between 30-80 dB in quiet room

### Typical SPL Values

| Environment | Expected SPL |
|-------------|--------------|
| Complete silence | 20-30 dB |
| Quiet room | 30-40 dB |
| Normal conversation (1m) | 50-60 dB |
| Busy office | 60-70 dB |
| Loud music | 80-100 dB |
| Threshold of pain | 120 dB |

---

## Source Code Structure

```python
# 1. Imports and configuration
import serial, matplotlib, ...
PORT = "COM3"
BAUD = 115200

# 2. Serial connection setup (with reset prevention)
ser = serial.Serial(...)
ser.setDTR(False)
ser.setRTS(False)

# 3. Data structures
spl_buf = deque(maxlen=WINDOW)

# 4. Matplotlib setup
plt.ion()
fig, ax = plt.subplots()

# 5. Buffer drain function
def read_latest_spl():
    # Reads all available data, returns latest

# 6. Main loop (30 FPS)
while True:
    val = read_latest_spl()
    if val is not None:
        # Apply EMA smoothing
        # Update plot
    plt.pause(0.001)
```

---

## Integration with Firmware

### Firmware Side (ESP32)

In your `loop()` function:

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
        // Send in format expected by mic_plot.py
        Serial.printf("SPL,%.2f\n", spl);
    }
    
    // Other tasks...
}
```

### Python Side (This Script)

- Automatically reads and parses `SPL,xx.xx` lines
- Ignores other serial output
- Handles boot messages gracefully

---

## See Also

- **[INMP441.md](../docs/INMP441.md)** — INMP441 microphone library documentation
- **[README.md](../README.md)** — Main project documentation
- **[platformio.md](../docs/platformio.md)** — Build system configuration

---

## License

This tool is part of the Roometrix ESP32 firmware project.  
**Author**: Paweł Ryfiak  
**Date**: 2025-11-24

