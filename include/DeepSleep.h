#pragma once

#include <Arduino.h>

// Deep sleep that ends when a button is pressed or, if wanted, after a set
// time. The button connects the pin
// to ground and must be on an RTC GPIO (GPIO0-21 on the ESP32-S3).
class DeepSleep
{
public:
  explicit DeepSleep(uint8_t buttonPin) : _buttonPin(buttonPin) {}

  // True if this start was a wakeup from deep sleep by the button.
  bool wokeByButton() const;

  // True if this start was a wakeup because the sleep time was over.
  bool wokeByTimer() const;

  // True while the button is pressed; sleeping would then end at once.
  bool isButtonPressed() const { return digitalRead(_buttonPin) == LOW; }

  // Goes to sleep until the button is pressed, or for at most maxMs if it
  // isn't 0. Doesn't return: waking up restarts the firmware.
  [[noreturn]] void enter(uint32_t maxMs = 0);

private:
  const uint8_t _buttonPin;
};
