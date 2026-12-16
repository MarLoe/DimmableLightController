#if defined(LIGHT_DRIVER_RGB)

#include "RgbDriver.h"

static const char *TAG = "rgb";

// Color order of the LED (platformio.ini). The usual WS2812 order is GRB.
#ifndef LIGHT_RGB_ORDER
#define LIGHT_RGB_ORDER LED_COLOR_ORDER_GRB
#endif

// The last light state is kept in flash, so the light comes back the same
// after a power cut.
static const char *PREF_NAMESPACE = "light";
static const char *PREF_ON = "on";
static const char *PREF_HSV = "hsv";

// First boot: on, white (no saturation) at half brightness.
constexpr espHsvColor_t DEFAULT_COLOR = {0, 0, 128};

static uint32_t packHsv(espHsvColor_t hsv) { return (uint32_t)hsv.h << 16 | hsv.s << 8 | hsv.v; }
static espHsvColor_t unpackHsv(uint32_t value) { return {uint16_t(value >> 16), uint8_t(value >> 8), uint8_t(value)}; }

void RgbDriver::begin()
{
  _prefs.begin(PREF_NAMESPACE, false);
  bool on = _prefs.getBool(PREF_ON, true);
  espHsvColor_t hsv = unpackHsv(_prefs.getUInt(PREF_HSV, packHsv(DEFAULT_COLOR)));

  _light.begin(on, hsv);
  _light.onChange([this](bool on, espHsvColor_t hsv) { return onChange(on, hsv); });
}

void RgbDriver::showIdentify(bool on)
{
  uint8_t level = on ? 255 : 0;
  rgbLedWriteOrdered(_pin, LIGHT_RGB_ORDER, level, level, level);
}

void RgbDriver::write(bool on, espHsvColor_t hsv)
{
  espRgbColor_t rgb = on ? espHsvColorToRgbColor(hsv) : espRgbColor_t{0, 0, 0};
  rgbLedWriteOrdered(_pin, LIGHT_RGB_ORDER, rgb.r, rgb.g, rgb.b);
}

// Called by Matter when a controller changes the light, and by update().
bool RgbDriver::onChange(bool on, espHsvColor_t hsv)
{
  write(on, hsv);
  ESP_LOGI(TAG, "Light %s, HSV (%u, %u, %u)", on ? "on" : "off", hsv.h, hsv.s, hsv.v);

  _prefs.putBool(PREF_ON, on);
  _prefs.putUInt(PREF_HSV, packHsv(hsv));
  return true; // tells Matter the change was applied
}

#endif
