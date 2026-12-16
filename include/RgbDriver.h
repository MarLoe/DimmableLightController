#pragma once

#if defined(LIGHT_DRIVER_RGB)

#include <Arduino.h>
#include <Matter.h>
#include <Preferences.h>

// Drives a WS2812 RGB LED (e.g. the onboard LED, RGB_BUILTIN) as a Matter
// color light. Same interface as PwmDriver; main.cpp picks one at compile time.
class RgbDriver
{
public:
  static constexpr const char *NAME = "RGB";

  explicit RgbDriver(uint8_t pin) : _pin(pin) {}

  // Sets up the LED and the Matter endpoint with the state saved in flash.
  // Call before Matter.begin().
  void begin();

  // Applies the Matter state to the LED. Call after Matter.begin().
  void update() { _light.updateAccessory(); }

  // Changes the light through Matter, so controllers see the change too.
  void toggle() { _light.toggle(); }
  void turnOff() { _light = false; }

  // Identify blink: bright white, or off. restore() puts the LED back to the
  // state Matter holds.
  void showIdentify(bool on);
  void restore() { write(_light.getOnOff(), _light.getColorHSV()); }

  // The Matter endpoint, e.g. for onIdentify().
  MatterEndPoint &endpoint() { return _light; }

private:
  uint8_t _pin;
  MatterColorLight _light;
  Preferences _prefs;

  void write(bool on, espHsvColor_t hsv);
  bool onChange(bool on, espHsvColor_t hsv);
};

#endif
