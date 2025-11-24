# LED_D2 — Wi-Fi Status Indicator

This document describes the small `LED_D2` helper used by the firmware to indicate Wi‑Fi/provisioning state.

Pinout
- GPIO2 (D2) — on-board LED (default). The library uses LEDC PWM channel 0 with 8-bit resolution.

Brightness
- Brightness is fixed to ~50% (value 128/255) to save power and avoid full-brightness glare.

Modes
- MODE_CONNECTED — continuous ON (device is connected to Wi‑Fi).
- MODE_DISCONNECTED — blinking 500 ms ON / 500 ms OFF (device is disconnected and attempting reconnect).
- MODE_PROVISION_FAILED — 5 quick blinks inside 1 second (5 x on/off 100 ms phases) followed by 2 seconds pause, repeated (indicates provisioning attempt failed and AP restarted).

API (C++ usage)

Include header:

```cpp
#include "LED_D2.h"
```

Basic usage:

```cpp
LED_D2 led;

void setup() {
  led.begin(); // optional: led.begin(pin) to use different pin
  led.setMode(LED_D2::MODE_DISCONNECTED);
}

void loop() {
  led.update(); // call frequently (non-blocking)
}
```

Notes
- The `update()` method is non-blocking and must be called regularly (e.g., each loop cycle) for timing-based patterns to run.
- Default pin is GPIO2; if your board uses different LED pin, pass it to `begin()`.

Implementation
- The implementation uses ESP32 LEDC PWM for dimming and simple timing with `millis()`.
- Header is available in `include/LED_D2.h` and implementation in `lib/LED_D2/LED_D2.cpp`.


