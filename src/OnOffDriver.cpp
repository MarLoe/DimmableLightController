#if defined(LIGHT_DRIVER_ONOFF)

#include "OnOffDriver.h"

static const char *TAG = "onoff";

void OnOffDriver::beginLight(bool on)
{
  pinMode(_pin, OUTPUT);
  write(false);

  _light.begin(on);
  _light.onChange([this](bool on)
                  { return onChange(on); });
}

// Called by Matter when a controller changes the light.
bool OnOffDriver::onChange(bool on)
{
  write(on);
  ESP_LOGI(TAG, "Light %s", on ? "on" : "off");

  saveOn(on);
  return true; // tells Matter the change was applied
}

#endif
