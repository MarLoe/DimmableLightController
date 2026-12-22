#pragma once

#if defined(LIGHT_DRIVER_ONOFF)

#include "LightDriver.h"

// Switches a light on a GPIO on or off (HIGH is on) as a Matter on/off light.
class OnOffDriver : public LightDriver
{
public:
  explicit OnOffDriver(uint8_t pin) : LightDriver(pin, _light) {}

  const char *name() const override { return "on/off"; }

protected:
  // Identify blink: on, or off.
  void showIdentify(bool on) override { write(on); }
  void restore() override { write(_light.getOnOff()); }

  void beginLight(bool on) override;
  void resetLight() override {} // only has on/off, which reset() handles

private:
  MatterOnOffLight _light;

  void write(bool on) { digitalWrite(_pin, on ? HIGH : LOW); }
  bool onChange(bool on);
};

#endif
