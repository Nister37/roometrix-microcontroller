#ifndef LED_D2_H
#define LED_D2_H

#include <Arduino.h>

/**
 * @file LED_D2.h
 * @brief Simple LED status driver using ESP32 LEDC PWM on a single GPIO (default D2/GPIO2).
 *
 * The LED_D2 class implements non-blocking LED patterns to indicate device
 * states such as connected, disconnected, and provisioning failure. Patterns
 * are driven by `update()` which must be called regularly from the main loop.
 */
class LED_D2 {
public:
    /**
     * @brief Available LED modes used to represent device states.
     */
    enum Mode {
        MODE_OFF = 0,           /**< LED off */
        MODE_CONNECTED,         /**< steady on -> connected */
        MODE_DISCONNECTED,      /**< blink 500ms on/off -> disconnected */
        MODE_PROVISION_FAILED   /**< pattern: 5 quick blinks + pause -> provisioning failed */
    };

    /**
     * @brief Construct LED controller instance.
     *
     * The constructor initializes internal state; call begin(pin) to attach the
     * LED pin to the LEDC driver before use.
     */
    LED_D2();

    /**
     * @brief Initialize LEDC PWM and attach `pin` to the internal channel.
     * @param pin GPIO pin number to use for the status LED (default 2)
     *
     * This method configures LEDC with pre-defined frequency and resolution
     * and sets a default brightness. It does not block and is safe to call
     * from setup().
     */
    void begin(uint8_t pin = 2);

    /**
     * @brief Set the LED display mode.
     * @param m Mode value from the Mode enum
     *
     * Changing mode takes immediate effect for steady states. For animated
     * patterns the internal state is reset so the pattern starts from its
     * beginning.
     */
    void setMode(Mode m);

    /**
     * @brief Update LED state; must be called frequently from loop().
     *
     * This method implements non-blocking timing using millis(). Keep the
     * call frequency reasonable (e.g., every loop iteration) to maintain
     * precise patterns.
     */
    void update();

private:
    uint8_t _pin;             /**< GPIO pin attached to LED */
    uint8_t _channel;         /**< LEDC channel used */
    uint8_t _brightness;      /**< 0-255 brightness value */
    Mode _mode;               /**< current mode */
    unsigned long _lastMillis;/**< last timestamp for timing patterns */

    // For disconnected blink (500ms on/off)
    // For provision-failed pattern
    int _phaseIndex;          /**< counts phases in provision sequence */
    unsigned long _pauseUntil;/**< timestamp until which the burst pause is active */
    bool _isOn;               /**< current output state cached */

    /**
     * @brief Low-level output helper that writes PWM value to LED.
     * @param on true to set brightness, false to turn off
     */
    void _setOutput(bool on);
};

#endif // LED_D2_H
