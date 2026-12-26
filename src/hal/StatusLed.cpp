#include "hal/StatusLed.h"

#include <Arduino.h>

namespace hal {

void StatusLed::begin(int pin, bool activeHigh) {
  this->pin = pin;
  this->activeHigh = activeHigh;
  mode = Mode::Off;
  intervalMs = 250;
  lastToggle = millis();
  if (pin >= 0) {
    pinMode(pin, OUTPUT);
  }
  write(false);
}

void StatusLed::write(bool on) {
  this->on = on;
  if (pin >= 0) {
    digitalWrite(pin, on == activeHigh ? HIGH : LOW);
  }
}

void StatusLed::setMode(Mode mode, uint32_t intervalMs) {
  // Avoid a zero interval while allowing callers to select any positive interval.
  intervalMs = intervalMs == 0 ? 1 : intervalMs;
  if (this->mode == mode && (mode != Mode::Blink || this->intervalMs == intervalMs)) {
    return;
  }
  this->mode = mode;
  this->intervalMs = intervalMs;
  lastToggle = millis();
  write(mode != Mode::Off);
}

void StatusLed::loop() {
  if (mode != Mode::Blink) {
    return;
  }
  const uint32_t elapsed = uint32_t(millis() - lastToggle);
  const uint32_t phases = elapsed / intervalMs;
  if (phases != 0) {
    lastToggle += phases * intervalMs;
    if (phases % 2 != 0) {
      write(!on);
    }
  }
}

}  // namespace hal
