#include "LightDriver.h"

using namespace chip::app::Clusters;

static const char *TAG = "light";

static const char *PREF_NAMESPACE = "light";
static const char *PREF_ON = "on";

void LightDriver::begin()
{
  _prefs.begin(PREF_NAMESPACE, false);
  beginLight(_prefs.getBool(PREF_ON, true)); // first boot: on
  _endpoint.onIdentify([this](bool active)
                       { return onIdentify(active); });
}

void LightDriver::update()
{
  restore();
  ESP_LOGI(TAG, "%s light restored, %s", name(), isOn() ? "on" : "off");
}

// Off first, so the new color or brightness doesn't show.
void LightDriver::reset()
{
  turnOff();
  resetLight();
  ESP_LOGI(TAG, "%s light reset to its defaults, off", name());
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

bool LightDriver::onIdentify(bool active)
{
  MatterIdentifyRequest req = _endpoint.getIdentifyRequest();
  IdentifyState state = {active, 500, 0};
  if (active && req.fromTriggerEffect)
  {
    // TriggerEffect has no stop command, so time the effect here.
    switch (req.effectId)
    {
    case MatterIdentifyRequest::OKAY:
      state = {true, 400, 400}; // one flash
      break;
    case MatterIdentifyRequest::BREATHE:
      state = {true, 800, 15000};
      break;
    case MatterIdentifyRequest::CHANNEL_CHANGE:
      state = {true, 150, 8000};
      break;
    case MatterIdentifyRequest::FINISH:
    case MatterIdentifyRequest::STOP:
      state = {false, 0, 0};
      break;
    default: // BLINK and unknown effects
      state = {true, 200, 2000};
      break;
    }
  }
  ESP_LOGI(TAG, "Identify %s (%s, effect 0x%02x)", state.active ? "start" : "stop",
           req.fromTriggerEffect ? "trigger effect" : "identify time", req.effectId);

  portENTER_CRITICAL(&_identifyLock);
  _identifyRequest = state;
  _identifyChanged = true;
  portEXIT_CRITICAL(&_identifyLock);
  return true;
}

void LightDriver::loop()
{
  uint32_t now = millis();
  if (_identifyChanged)
  {
    portENTER_CRITICAL(&_identifyLock);
    IdentifyState next = _identifyRequest;
    _identifyChanged = false;
    portEXIT_CRITICAL(&_identifyLock);

    if (next.active)
    {
      _identifyStartMs = _identifyToggleMs = now;
      _identifyBlinkOn = true;
      showIdentify(true);
    }
    else if (_identify.active)
    {
      restore();
    }
    _identify = next;
  }
  if (!_identify.active)
  {
    return;
  }

  if (_identify.durationMs != 0 && now - _identifyStartMs >= _identify.durationMs)
  {
    _identify.active = false;
    restore();
  }
  else if (now - _identifyToggleMs >= _identify.periodMs)
  {
    _identifyToggleMs = now;
    _identifyBlinkOn = !_identifyBlinkOn;
    showIdentify(_identifyBlinkOn);
  }
}
