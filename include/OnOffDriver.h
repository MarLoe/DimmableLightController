#pragma once

#if defined(LIGHT_DRIVER_ONOFF)

#include <Arduino.h>
#include <Matter.h>
#include <Preferences.h>

// Switches a light on a GPIO on or off (HIGH is on) as a Matter on/off light.
// Same interface as RgbDriver and PwmDriver; main.cpp picks one at compile time.
class OnOffDriver
{
public:
  static constexpr const char *NAME = "on/off";

  explicit OnOffDriver(uint8_t pin) : _pin(pin) {}

  // Sets up the GPIO and the Matter endpoint with the state saved in flash.
  // Call before Matter.begin().
  void begin();

  // Applies the Matter state to the light. Call after Matter.begin().
  void update() { _light.updateAccessory(); }

  // Changes the light through Matter, so controllers see the change too.
  void toggle() { _light.toggle(); }
  void turnOff() { _light = false; }

  // Identify blink: on, or off. restore() puts the light back to the state
  // Matter holds.
  void showIdentify(bool on) { write(on); }
  void restore() { write(_light.getOnOff()); }

  // The Matter endpoint, e.g. for onIdentify().
  MatterEndPoint &endpoint() { return _light; }

private:
  uint8_t _pin;
  MatterOnOffLight _light;
  Preferences _prefs;

  void write(bool on) { digitalWrite(_pin, on ? HIGH : LOW); }
  bool onChange(bool on);
};

#endif
