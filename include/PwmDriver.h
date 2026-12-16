#pragma once

#if defined(LIGHT_DRIVER_PWM)

#include <Arduino.h>
#include <Matter.h>
#include <Preferences.h>

// Dims a light on a GPIO with PWM (LEDC) as a Matter dimmable light. Same
// interface as RgbDriver; main.cpp picks one at compile time.
class PwmDriver
{
public:
  static constexpr const char *NAME = "PWM";

  explicit PwmDriver(uint8_t pin) : _pin(pin) {}

  // Sets up PWM and the Matter endpoint with the state saved in flash.
  // Call before Matter.begin().
  void begin();

  // Applies the Matter state to the light. Call after Matter.begin().
  void update() { _light.updateAccessory(); }

  // Changes the light through Matter, so controllers see the change too.
  void toggle() { _light.toggle(); }
  void turnOff() { _light = false; }

  // Identify blink: full brightness, or off. restore() puts the light back to
  // the state Matter holds.
  void showIdentify(bool on);
  void restore() { write(_light.getOnOff(), _light.getBrightness()); }

  // The Matter endpoint, e.g. for onIdentify().
  MatterEndPoint &endpoint() { return _light; }

private:
  uint8_t _pin;
  MatterDimmableLight _light;
  Preferences _prefs;

  void write(bool on, uint8_t brightness);
  bool onChange(bool on, uint8_t brightness);
};

#endif
