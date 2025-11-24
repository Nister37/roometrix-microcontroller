"""
INMP441 Real-time SPL Plotter
Reads sound pressure level data from ESP32 via serial and plots it in real-time.

Author: Paweł Ryfiak
Date: 2025-11-24
"""

import serial
import time
import matplotlib
try:
    matplotlib.use("TkAgg")
    import matplotlib.pyplot as plt
except Exception:
    matplotlib.use("QtAgg")
    import matplotlib.pyplot as plt
from collections import deque

# Configuration
PORT = "COM3"      # <-- Set your COM port (e.g., COM3, COM5, COM7)
BAUD = 115200      # Serial baud rate (must match ESP32 monitor_speed)
WINDOW = 600       # Number of data points displayed on the plot
ALPHA = 0.85       # EMA smoothing factor (0..1, higher = smoother)

# Open serial connection with proper settings to prevent ESP32 reset
ser = serial.Serial(PORT, BAUD, timeout=0, rtscts=False, dsrdtr=False)
ser.setDTR(False)  # Disable DTR to prevent ESP32 reset
ser.setRTS(False)  # Disable RTS to prevent ESP32 reset
time.sleep(1.0)    # Wait for ESP32 to stabilize after connection
ser.reset_input_buffer()  # Clear boot messages and garbage data

# Initialize data buffer and smoothing
spl_buf = deque(maxlen=WINDOW)
spl_prev = None

# Setup matplotlib for real-time plotting
plt.ion()
fig, ax = plt.subplots()
line, = ax.plot([], [], label="dB SPL (EMA)")
ax.set_title("INMP441 – Sound Pressure Level (from ESP32)")
ax.set_xlabel("Samples")
ax.set_ylabel("dB SPL")
ax.grid(True)
ax.legend()
ax.set_ylim(0, 120)
plt.show(block=False)

def read_latest_spl():
    """
    Drain the serial port buffer and return the LAST SPL value from 'SPL,<value>' lines.

    This function reads all available data from the serial port and extracts only the
    most recent SPL reading, discarding older buffered values. This prevents plot lag
    when serial data arrives faster than we can process it.

    Returns:
        float: Latest SPL value in dB, or None if no valid data found
    """
    last = None
    t_end = time.time() + 0.01   # Max ~10 ms buffer drain per frame
    while ser.in_waiting and time.time() < t_end:
        line = ser.readline().decode("ascii", errors="ignore").strip()
        if line.startswith("SPL,"):
            try:
                _, v = line.split(",", 1)
                last = float(v)
            except:
                pass  # Ignore malformed lines
    return last

# Main plotting loop
target_fps = 30.0
frame_dt = 1.0 / target_fps
next_t = time.time()

print(f"Starting real-time SPL plot...")
print(f"Port: {PORT} @ {BAUD} baud")
print(f"Window: {WINDOW} samples, EMA alpha: {ALPHA}")
print(f"Press Ctrl+C to stop\n")

try:
    while True:
        # Read latest SPL value from serial
        val = read_latest_spl()

        if val is not None:
            # Apply exponential moving average for smoothing
            spl_prev = val if spl_prev is None else (ALPHA * spl_prev + (1-ALPHA) * val)

            # Add to buffer and update plot
            spl_buf.append(spl_prev)
            line.set_data(range(len(spl_buf)), list(spl_buf))
            ax.set_xlim(0, max(len(spl_buf), 10))

        # Frame rate control (~30 FPS)
        now = time.time()
        if next_t > now:
            time.sleep(next_t - now)
        next_t += frame_dt

        # Update plot (non-blocking)
        plt.pause(0.001)

except KeyboardInterrupt:
    print("\nStopping plotter...")
finally:
    ser.close()
    print("Serial port closed.")
