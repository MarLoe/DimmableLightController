#pragma once

#if defined(LIGHT_DRIVER_PWM)

#include "LightDriver.h"

// Dims a light on a GPIO with PWM (LEDC) as a Matter dimmable light.
class PwmDriver : public LightDriver
{
public:
  explicit PwmDriver(uint8_t pin) : LightDriver(pin, _light) {}

  const char *name() const override { return "PWM"; }

protected:
  // Identify blink: full brightness, or off.
  void showIdentify(bool on) override;
  void show(uint16_t scale) override { write(scale, _light.getBrightness()); }

  void beginLight(bool on) override;
  void resetLight() override;
  void saveLight() override;

private:
  MatterDimmableLight _light;

  void write(uint16_t scale, uint8_t brightness);
  bool onChange(bool on, uint8_t brightness);
};

#endif
