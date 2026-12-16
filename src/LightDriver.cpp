#include "LightDriver.h"

using namespace chip::app::Clusters;

static const char *TAG = "light";

static const char *PREF_NAMESPACE = "light";
static const char *PREF_ON = "on";

void LightDriver::begin()
{
  _prefs.begin(PREF_NAMESPACE, false);
  beginLight(_prefs.getBool(PREF_ON, true)); // first boot: on
}

void LightDriver::update()
{
  restore();
  ESP_LOGI(TAG, "%s light restored, %s", name(), isOn() ? "on" : "off");
}

bool LightDriver::isOn()
{
  esp_matter_attr_val_t val = esp_matter_invalid(nullptr);
  return endpoint().getAttributeVal(OnOff::Id, OnOff::Attributes::OnOff::Id, &val) && val.val.b;
}

// Updating the attribute goes through the Matter light's change callback, like
// a controller's command: the driver switches the light and saves the state.
void LightDriver::setOn(bool on)
{
  if (on == isOn())
  {
    return;
  }
  esp_matter_attr_val_t val = esp_matter_bool(on);
  endpoint().updateAttributeVal(OnOff::Id, OnOff::Attributes::OnOff::Id, &val);
}

void LightDriver::saveOn(bool on) { _prefs.putBool(PREF_ON, on); }
