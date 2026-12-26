#pragma once

#if defined(LIGHT_DRIVER_RGB)

#include "LightDriver.h"

// Drives a WS2812 RGB LED (e.g. the onboard LED, RGB_BUILTIN) as a Matter
// color light.
class RgbDriver : public LightDriver
{
public:
  explicit RgbDriver(uint8_t pin) : LightDriver(pin, _light) {}

  const char *name() const override { return "RGB"; }

protected:
  // Identify blink: bright white, or off.
  void showIdentify(bool on) override;
  void show(uint16_t scale) override { write(scale, _light.getColorHSV()); }

  void beginLight(bool on) override;
  void resetLight() override;
  void saveLight() override;

private:
  MatterColorLight _light;

  void write(uint16_t scale, espHsvColor_t hsv);
  bool onChange(bool on, espHsvColor_t hsv);
};

#endif
