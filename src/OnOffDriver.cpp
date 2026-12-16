#if defined(LIGHT_DRIVER_ONOFF)

#include "OnOffDriver.h"

static const char *TAG = "onoff";

// The last light state is kept in flash, so the light comes back the same
// after a power cut.
static const char *PREF_NAMESPACE = "light";
static const char *PREF_ON = "on";

void OnOffDriver::begin()
{
  pinMode(_pin, OUTPUT);
  write(false);

  _prefs.begin(PREF_NAMESPACE, false);
  bool on = _prefs.getBool(PREF_ON, true); // first boot: on

  _light.begin(on);
  _light.onChange([this](bool on) { return onChange(on); });
}

// Called by Matter when a controller changes the light, and by update().
bool OnOffDriver::onChange(bool on)
{
  write(on);
  ESP_LOGI(TAG, "Light %s", on ? "on" : "off");

  _prefs.putBool(PREF_ON, on);
  return true; // tells Matter the change was applied
}

#endif
