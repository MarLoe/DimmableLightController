#if defined(LIGHT_DRIVER_PWM)

#include "PwmDriver.h"

static const char *TAG = "pwm";

// The last light state is kept in flash, so the light comes back the same
// after a power cut.
static const char *PREF_NAMESPACE = "light";
static const char *PREF_ON = "on";
static const char *PREF_BRIGHTNESS = "brightness";

constexpr uint32_t PWM_FREQ_HZ = 5000;
constexpr uint8_t PWM_RESOLUTION_BITS = 10;
constexpr uint32_t PWM_MAX = (1u << PWM_RESOLUTION_BITS) - 1;

// First boot: on at half brightness.
constexpr uint8_t DEFAULT_BRIGHTNESS = 128;

void PwmDriver::begin()
{
  ledcAttach(_pin, PWM_FREQ_HZ, PWM_RESOLUTION_BITS);
  ledcWrite(_pin, 0);

  _prefs.begin(PREF_NAMESPACE, false);
  bool on = _prefs.getBool(PREF_ON, true);
  uint8_t brightness = _prefs.getUChar(PREF_BRIGHTNESS, DEFAULT_BRIGHTNESS);

  _light.begin(on, brightness);
  _light.onChange([this](bool on, uint8_t brightness) { return onChange(on, brightness); });
}

void PwmDriver::showIdentify(bool on) { ledcWrite(_pin, on ? PWM_MAX : 0); }

// Matter brightness is 0-255.
void PwmDriver::write(bool on, uint8_t brightness)
{
  ledcWrite(_pin, on ? PWM_MAX * brightness / MatterDimmableLight::MAX_BRIGHTNESS : 0);
}

// Called by Matter when a controller changes the light, and by update().
bool PwmDriver::onChange(bool on, uint8_t brightness)
{
  write(on, brightness);
  ESP_LOGI(TAG, "Light %s, brightness %u", on ? "on" : "off", brightness);

  _prefs.putBool(PREF_ON, on);
  _prefs.putUChar(PREF_BRIGHTNESS, brightness);
  return true; // tells Matter the change was applied
}

#endif
