#if defined(LIGHT_DRIVER_RGB)

#include "RgbDriver.h"

[[maybe_unused]] static const char *TAG = "rgb";

// Color order of the LED (platformio.ini). The usual WS2812 order is GRB.
#ifndef LIGHT_RGB_ORDER
#define LIGHT_RGB_ORDER LED_COLOR_ORDER_GRB
#endif

static const char *PREF_HSV = "hsv";

// First boot and new pairing: white (no saturation) at full brightness
// (254 is Matter's highest).
constexpr espHsvColor_t DEFAULT_COLOR = {0, 0, 254};

static uint32_t packHsv(espHsvColor_t hsv) { return (uint32_t)hsv.h << 16 | hsv.s << 8 | hsv.v; }
static espHsvColor_t unpackHsv(uint32_t value) { return {uint16_t(value >> 16), uint8_t(value >> 8), uint8_t(value)}; }

void RgbDriver::beginLight(bool on)
{
  espHsvColor_t hsv = unpackHsv(_prefs.getUInt(PREF_HSV, packHsv(DEFAULT_COLOR)));

  _light.begin(on, hsv);
  _light.onChange([this](bool on, espHsvColor_t hsv)
                  { return onChange(on, hsv); });
}

void RgbDriver::resetLight() { _light.setColorHSV(DEFAULT_COLOR); }

void RgbDriver::saveLight()
{
  espHsvColor_t hsv = _light.getColorHSV();
  _prefs.putUInt(PREF_HSV, packHsv(hsv));
  ESP_LOGI(TAG, "HSV (%u, %u, %u)", hsv.h, hsv.s, hsv.v);
}

void RgbDriver::showIdentify(bool on)
{
  uint8_t level = on ? 255 : 0;
  rgbLedWriteOrdered(_pin, LIGHT_RGB_ORDER, level, level, level);
}

void RgbDriver::write(uint16_t scale, espHsvColor_t hsv)
{
  espRgbColor_t rgb = espHsvColorToRgbColor(hsv);
  rgbLedWriteOrdered(_pin, LIGHT_RGB_ORDER, rgb.r * scale / SCALE_ON, rgb.g * scale / SCALE_ON,
                     rgb.b * scale / SCALE_ON);
}

// Called by Matter when a controller changes the light.
bool RgbDriver::onChange(bool on, espHsvColor_t hsv)
{
  write(changed(on), hsv);
  return true; // tells Matter the change was applied
}

#endif
