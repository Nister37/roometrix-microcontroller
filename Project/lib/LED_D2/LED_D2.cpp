/**
 * @file LED_D2.cpp
 * @brief LED driver for a status indicator on GPIO (default D2/GPIO2) using ESP32 LEDC PWM.
 *
 * This file implements the LED_D2 class which provides non-blocking LED patterns
 * for common device states: OFF, CONNECTED (steady on), DISCONNECTED (blink),
 * and PROVISION_FAILED (pattern of blinks with pause).
 *
 * External libraries used:
 * - <Arduino.h>: for ledcSetup/ledcAttachPin/ledcWrite, millis(), and timing
 *
 * Notes for maintainers:
 * - Patterns are implemented in `update()` and are non-blocking; call this from
 *   the main loop regularly.
 */

#include "LED_D2.h"
#include <Arduino.h>

// PWM parameters
static const int LEDC_CHANNEL = 0;
static const int LEDC_FREQ = 5000;
static const int LEDC_RESOLUTION = 8; // 8-bit resolution (0-255)

LED_D2::LED_D2()
    : _pin(2), _channel(LEDC_CHANNEL), _brightness(128), _mode(MODE_OFF), _lastMillis(0), _phaseIndex(0), _pauseUntil(0), _isOn(false) {
}

void LED_D2::begin(uint8_t pin) {
    _pin = pin;
    _channel = LEDC_CHANNEL;
    // Setup LEDC PWM
    ledcSetup(_channel, LEDC_FREQ, LEDC_RESOLUTION);
    ledcAttachPin(_pin, _channel);
    // default brightness 50%
    _brightness = 128; // 50% of 255
    _mode = MODE_OFF;
    _lastMillis = millis();
    _phaseIndex = 0;
    _pauseUntil = 0;
    _isOn = false;
    _setOutput(false);
}

void LED_D2::_setOutput(bool on) {
    if (on) {
        ledcWrite(_channel, _brightness);
        _isOn = true;
    } else {
        ledcWrite(_channel, 0);
        _isOn = false;
    }
}

void LED_D2::setMode(Mode m) {
    if (_mode == m) return;
    _mode = m;
    _lastMillis = millis();
    _phaseIndex = 0;
    _pauseUntil = 0;
    // immediate effect for some modes
    switch (_mode) {
        case MODE_OFF:
            _setOutput(false);
            break;
        case MODE_CONNECTED:
            _setOutput(true);
            break;
        case MODE_DISCONNECTED:
            _setOutput(false);
            break;
        case MODE_PROVISION_FAILED:
            _setOutput(false);
            break;
    }
}

void LED_D2::update() {
    unsigned long now = millis();
    switch (_mode) {
        case MODE_OFF:
            // nothing
            break;
        case MODE_CONNECTED:
            if (!_isOn) _setOutput(true);
            break;
        case MODE_DISCONNECTED: {
            const unsigned long interval = 500; // 500ms on/off
            if (now - _lastMillis >= interval) {
                _lastMillis = now;
                _setOutput(!_isOn);
            }
            break;
        }
        case MODE_PROVISION_FAILED: {
            // 5 blinks in 1s: implement as 5 on/off pairs each 100ms on + 100ms off -> 10 phases = 1000ms
            // then 2000ms pause
            const unsigned long phaseDuration = 100; // ms per phase
            const int phasesPerBurst = 10; // 5 blinks -> 10 phases (on/off)
            const unsigned long pauseMs = 2000; // pause after burst

            if (_pauseUntil != 0 && now < _pauseUntil) {
                // in pause period: ensure LED is off
                if (_isOn) _setOutput(false);
                return;
            }

            if (_pauseUntil != 0 && now >= _pauseUntil) {
                // pause finished
                _pauseUntil = 0;
                _phaseIndex = 0;
                _lastMillis = now;
                return;
            }

            if (now - _lastMillis >= phaseDuration) {
                _lastMillis = now;
                // Determine whether this phase should be ON or OFF
                bool shouldOn = (_phaseIndex % 2) == 0; // even phases -> ON, odd -> OFF
                _setOutput(shouldOn);
                _phaseIndex++;
                if (_phaseIndex >= phasesPerBurst) {
                    // start pause
                    _pauseUntil = now + pauseMs;
                    _phaseIndex = 0;
                }
            }
            break;
        }
    }
}
