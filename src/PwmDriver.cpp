#if defined(LIGHT_DRIVER_PWM)

#include "PwmDriver.h"

[[maybe_unused]] static const char *TAG = "pwm";

static const char *PREF_BRIGHTNESS = "brightness";

constexpr uint32_t PWM_FREQ_HZ = 5000;
constexpr uint8_t PWM_RESOLUTION_BITS = 10;
constexpr uint32_t PWM_MAX = (1u << PWM_RESOLUTION_BITS) - 1;

// First boot and new pairing: full brightness (254 is Matter's highest).
constexpr uint8_t DEFAULT_BRIGHTNESS = 254;

void PwmDriver::beginLight(bool on)
{
  ledcAttach(_pin, PWM_FREQ_HZ, PWM_RESOLUTION_BITS);
  ledcWrite(_pin, 0);

  uint8_t brightness = _prefs.getUChar(PREF_BRIGHTNESS, DEFAULT_BRIGHTNESS);

  _light.begin(on, brightness);
  _light.onChange([this](bool on, uint8_t brightness)
                  { return onChange(on, brightness); });
}

void PwmDriver::resetLight() { _light.setBrightness(DEFAULT_BRIGHTNESS); }

void PwmDriver::saveLight()
{
  uint8_t brightness = _light.getBrightness();
  _prefs.putUChar(PREF_BRIGHTNESS, brightness);
  ESP_LOGI(TAG, "Brightness %u", brightness);
}

void PwmDriver::showIdentify(bool on) { ledcWrite(_pin, on ? PWM_MAX : 0); }

// Matter brightness is 0-255.
void PwmDriver::write(uint16_t scale, uint8_t brightness)
{
  ledcWrite(_pin, PWM_MAX * brightness / MatterDimmableLight::MAX_BRIGHTNESS * scale / SCALE_ON);
}

// Called by Matter when a controller changes the light.
bool PwmDriver::onChange(bool on, uint8_t brightness)
{
  write(changed(on), brightness);
  return true; // tells Matter the change was applied
}

#endif
