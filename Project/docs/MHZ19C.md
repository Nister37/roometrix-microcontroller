# MH-Z19C CO2 Sensor - Pin Layout for ESP32

## Overview

The MH-Z19C is a **dedicated CO2 sensor** that uses **NDIR (Non-Dispersive Infrared)** technology to measure carbon dioxide concentration in the air. Unlike the ENS160 air quality sensor (which estimates eCO2 based on TVOC and other air quality indicators), the MH-Z19C directly measures actual CO2 molecules using infrared light absorption.

### Why use MH-Z19C instead of ENS160 + AHT2x for CO2?

**MH-Z19C advantages:**
- **Direct measurement**: Uses NDIR optical sensor to measure real CO2 concentration
- **High accuracy**: ±(50ppm + 5% of reading), calibrated for actual CO2
- **Wide range**: 0-5000 ppm, suitable for indoor air quality monitoring
- **Independent**: CO2 reading is not affected by other gases or air quality factors
- **Reliable**: Industry-standard sensor used in professional HVAC and air quality systems

**ENS160 limitations for CO2:**
- **Estimated eCO2**: Calculates equivalent CO2 (eCO2) based on TVOC and algorithm, not actual measurement
- **Less accurate**: eCO2 is an approximation that may not reflect true CO2 levels
- **TVOC-dependent**: Readings affected by volatile organic compounds, not just CO2
- **Best for**: General air quality monitoring, not precise CO2 measurement

**Recommendation**: Use **MH-Z19C for accurate CO2 monitoring** (ventilation control, IAQ compliance, CO2 logging) and ENS160 for broader air quality assessment (TVOC, general pollution).

## Wiring Diagram

```
MH-Z19C (9-pin connector)          ESP32
═══════════════════════════════════════════
Pin: TXD (data out)        -->  GPIO16 (RX2)
Pin: RXD (data in)         <--  GPIO17 (TX2)
Pin: VIN (power)           -->  5V
Pin: GND (ground)          -->  GND
```

## Technical Notes

### Power
- Voltage: 5V DC (4.5V - 5.5V)
- Current consumption: ~150mA (peak during warm-up)
- Important: MH-Z19C requires a stable 5V supply (hence it takes current from the breadboard, not ESP32)!

### UART Communication
- Baud rate: 9600
- Format: 8N1 (8 data bits, no parity, 1 stop bit)
- Port: Serial2 on ESP32 (GPIO16/GPIO17)

### Warm-up Time
- Required time: 3 minutes (180 seconds)
- During this period readings may be inaccurate
- The code automatically detects warm-up period

### Measurement Specification
- Range: 0 - 5000 ppm CO2
- Resolution: 1 ppm
- Accuracy: ±(50ppm + 5% of reading)
- Response time: < 120 seconds

### CO2 Levels (interpretation)
- < 400 ppm: Very low (possible sensor error)
- 400-1000 ppm: Excellent air quality
- 1000-2000 ppm: Good air quality
- 2000-5000 ppm: Moderate - ventilation recommended
- > 5000 ppm: Poor quality - immediate ventilation required

## Auto-Calibration

The sensor has auto-baseline calibration (ABC) enabled by default:
- It assumes the sensor is exposed to fresh air (~400 ppm) at least once per day
- It recalibrates the baseline automatically every 24 hours

To disable auto-calibration (for special environments):
```cpp
mhz19c.setAutoCalibration(false);
```

## Zero Calibration (manual)

If you need manual calibration:
1. Expose the sensor to fresh outdoor air for 20+ minutes
2. Call: `mhz19c.calibrateZero();`

## Troubleshooting

### Sensor returns -1 (read error)
- Check TX/RX wiring (may be swapped)
- Check 5V power supply
- Make sure the sensor has warmed up (3 minutes)

### Readings are unstable
- Wait for full warm-up (180 seconds)
- Check power supply stability
- Avoid sudden temperature changes

### Values stuck around ~400 ppm
- The sensor may be in calibration mode
- Check UART communication
