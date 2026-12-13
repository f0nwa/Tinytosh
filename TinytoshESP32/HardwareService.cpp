#include "HardwareService.h"
#include <Arduino.h>

HardwareService::HardwareService(ButtonCallback onClick, ButtonCallback onDoubleClick, ButtonCallback onLongPress)
    : onClickCb(onClick), onDoubleClickCb(onDoubleClick), onLongPressCb(onLongPress) {}

void HardwareService::validatePins(Config& config) {
    bool used_pins[MAX_GPIO_PIN + 1] = {false};

    auto claimPin = [&](int &pin, int default_pin) {

        if (!isSafeGpioPin(pin)) {
            pin = default_pin;
        }

        if (used_pins[pin]) {
            pin = default_pin;

            if (used_pins[pin]) {
                for (int i = MIN_GPIO_PIN; i <= MAX_GPIO_PIN; i++) {
                    if (isSafeGpioPin(i) && !used_pins[i]) {
                        pin = i;
                        break;
                    }
                }
            }
        }

        used_pins[pin] = true;
    };

    claimPin(config.sda_pin, DEFAULT_SDA_PIN);
    claimPin(config.scl_pin, DEFAULT_SCL_PIN);
    claimPin(config.button_pin, DEFAULT_BUTTON_PIN);
}

void HardwareService::begin(Config& config) {
    validatePins(config);

    if (config.button_type == "switch") {
        button.setup(config.button_pin, INPUT_PULLUP, true);
    } else {
        button.setup(config.button_pin, INPUT_PULLDOWN, false);
    }
    button.attachClick(onClickCb);
    button.attachDoubleClick(onDoubleClickCb);
    button.attachLongPressStart(onLongPressCb);
    button.setDebounceMs(50);
    button.setClickMs(150);
    button.setPressMs(500);
    button.reset();

    Serial.printf("Hardware Configured: SDA=%d, SCL=%d, BUTTON=%d (%s)\n", config.sda_pin, config.scl_pin, config.button_pin, config.button_type.c_str());
}

void HardwareService::tick() {
    button.tick();
}

bool HardwareService::isButtonPressed(const Config& config) {
    if (!isSafeGpioPin(config.button_pin)) return false;
    int level = digitalRead(config.button_pin);
    return (config.button_type == "switch") ? (level == LOW) : (level == HIGH);
}

bool HardwareService::detectRecoveryBootGesture(const Config& config) {
    if (!isButtonPressed(config)) return false;

    const unsigned long holdRequiredMs = 1500;
    const unsigned long releaseWindowMs = 4000;
    const unsigned long startMs = millis();

    // Step 1: Must remain continuously pressed for holdRequiredMs
    while (millis() - startMs < holdRequiredMs) {
        if (!isButtonPressed(config)) {
            return false;
        }
        delay(20);
    }

    // Step 2: Must be released within releaseWindowMs (guards against stuck/always-high input)
    const unsigned long releaseStartMs = millis();
    while (millis() - releaseStartMs < releaseWindowMs) {
        if (!isButtonPressed(config)) {
            delay(50);  // debounce
            if (!isButtonPressed(config)) {
                return true;
            }
        }
        delay(20);
    }

    return false;
}
