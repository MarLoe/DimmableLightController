#include "LightDriver.h"

#include <app/CommandHandler.h>
#include <app/reporting/reporting.h>

// First boot and new pairing: fade time in tenths of a second.
#ifndef DEFAULT_FADE_TIME
#error "Set DEFAULT_FADE_TIME in platformio.ini"
#endif

using namespace chip::app::Clusters;

[[maybe_unused]] static const char *TAG = "light";

static const char *PREF_NAMESPACE = "light";
static const char *PREF_ON = "on";
static const char *PREF_FADE_TIME = "fade";

// Time between two steps of a fade.
constexpr uint32_t FADE_STEP_MS = 10;
// How often to check whether a controller changed the fade time.
constexpr uint32_t FADE_TIME_CHECK_MS = 1000;
// Color and brightness are saved this long after a change, when the Matter
// library has the new values in place.
constexpr uint32_t SAVE_DELAY_MS = 50;

// Dimming with the button: the range, in Matter's brightness (1-254), and the
// time from one end to the other. Below the lowest the light turns off.
constexpr uint8_t DIM_MIN_LEVEL = 1;
constexpr uint8_t DIM_MAX_LEVEL = 254;
constexpr uint32_t DIM_RANGE_MS = 6000;
// Time between two steps. Must be below SAVE_DELAY_MS, so only the end is saved.
constexpr uint32_t DIM_STEP_MS = 20;
// Controllers get the new brightness this often while dimming, and at the end.
// Matter's own dimming reports once a second, but then apps lag behind. A
// controller can ask for fewer reports; Matter then skips some.
constexpr uint32_t DIM_REPORT_MS = 250;

// The light onCommand() is for; Matter's command callbacks take no argument.
static LightDriver *fadingLight = nullptr;

void LightDriver::begin()
{
  _prefs.begin(PREF_NAMESPACE, false);
  _on = _prefs.getBool(PREF_ON, false); // first boot: off
  _scale = _on ? SCALE_ON : 0;
  beginLight(_on);
  beginFadeTime();
  _endpoint.onIdentify([this](bool active)
                       { return onIdentify(active); });
}

void LightDriver::update()
{
  restore();
  ESP_LOGI(TAG, "%s light restored, %s", name(), isOn() ? "on" : "off");
}

void LightDriver::turnOff(bool fade)
{
  if (!fade)
  {
    // Set first, so the light doesn't light up or fade on the way.
    _on = false;
    _scale = 0;
  }
  setOn(false);
  if (!fade)
  {
    restore(); // setOn() does nothing if Matter has the light off already
  }
}

void LightDriver::turnOnFull()
{
  if (!_hasFadeTime)
  {
    setOn(true); // no brightness
  }
  else if (isOn())
  {
    dimTo(DIM_MAX_LEVEL, _fadeTime * 100);
  }
  else
  {
    _dimming = false;
    setLevel(DIM_MAX_LEVEL);
    reportLevel();
    setOn(true);
  }
}

void LightDriver::startDimming()
{
  if (!_hasFadeTime)
  {
    return; // no brightness
  }
  if (!isOn())
  {
    setLevel(DIM_MIN_LEVEL); // before it is on, so the old brightness doesn't show
    setOn(true);
    _dimUp = true;
  }
  else if (level() <= DIM_MIN_LEVEL)
  {
    _dimUp = true;
  }
  else if (level() >= DIM_MAX_LEVEL)
  {
    _dimUp = false;
  }
  else
  {
    _dimUp = !_dimUp;
  }
  dimTo(_dimUp ? DIM_MAX_LEVEL : DIM_MIN_LEVEL, DIM_RANGE_MS);
}

void LightDriver::stopDimming()
{
  if (_dimming)
  {
    _dimming = false;
    reportLevel();
  }
}

// The brightness Matter holds.
uint8_t LightDriver::level()
{
  esp_matter_attr_val_t val = esp_matter_invalid(nullptr);
  endpoint().getAttributeVal(LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id, &val);
  return val.val.u8;
}

// Goes through the Matter light's change callback, like setOn(), but doesn't
// tell the controllers: dimming would send them a message for every step.
void LightDriver::setLevel(uint8_t newLevel)
{
  esp_matter::lock::ScopedChipStackLock lock(portMAX_DELAY);
  if (newLevel != level())
  {
    esp_matter_attr_val_t val = esp_matter_nullable_uint8(newLevel);
    endpoint().setAttributeVal(LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id, &val);
  }
}

void LightDriver::reportLevel()
{
  esp_matter::lock::ScopedChipStackLock lock(portMAX_DELAY);
  MatterReportingAttributeChangeCallback(endpoint().getEndPointId(), LevelControl::Id,
                                         LevelControl::Attributes::CurrentLevel::Id);
}

void LightDriver::dimTo(uint8_t newLevel, uint32_t rangeMs)
{
  _dimFrom = level();
  _dimTo = newLevel;
  _dimRangeMs = rangeMs;
  _dimStartMs = _dimStepMs = _dimReportMs = millis();
  _dimming = true;
}

void LightDriver::dimLoop()
{
  uint32_t now = millis();
  if (!_dimming || now - _dimStepMs < DIM_STEP_MS)
  {
    return;
  }
  _dimStepMs = now;
  if (!isOn())
  {
    stopDimming(); // turned off meanwhile
    return;
  }

  uint32_t distance = abs(_dimTo - _dimFrom);
  uint32_t elapsedMs = now - _dimStartMs;
  uint32_t moved = elapsedMs < _dimRangeMs ? DIM_MAX_LEVEL * elapsedMs / _dimRangeMs : distance;
  if (moved >= distance)
  {
    if (_dimTo == DIM_MIN_LEVEL)
    {
      // Dimmed to off. Keeps the brightness from before, so the light doesn't
      // come back almost dark when it is turned on.
      turnOff(false);
      setLevel(_dimFrom);
    }
    else
    {
      setLevel(_dimTo);
    }
    stopDimming();
    return;
  }
  setLevel(_dimTo > _dimFrom ? _dimFrom + moved : _dimFrom - moved);
  if (now - _dimReportMs >= DIM_REPORT_MS)
  {
    _dimReportMs = now;
    reportLevel();
  }
}

// Off first, so the new color or brightness doesn't show.
void LightDriver::reset()
{
  turnOff(false);
  resetLight();
  if (_hasFadeTime)
  {
    esp_matter_attr_val_t val = esp_matter_uint16(DEFAULT_FADE_TIME);
    endpoint().updateAttributeVal(LevelControl::Id, LevelControl::Attributes::OnOffTransitionTime::Id, &val);
  }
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

// Tells Matter that the light's data is new. A controller that reconnects, such
// as a restarted app, names the data version it has and only gets newer data.
// esp-matter 1.5 doesn't raise the version when a dimming or color command
// changes the light, so the app would keep showing the old state, e.g. "Off".
// Fixed in later esp-matter versions; raising it twice does no harm.
//
// Runs in Matter's change callback, which holds the Matter lock.
void LightDriver::raiseDataVersion()
{
  for (uint32_t id : {OnOff::Id, LevelControl::Id, ColorControl::Id})
  {
    esp_matter::cluster_t *cluster = esp_matter::cluster::get(endpoint().getEndPointId(), id);
    if (cluster) // not every light has all of them
    {
      esp_matter::cluster::increase_data_version(cluster);
    }
  }
}

uint16_t LightDriver::changed(bool on)
{
  raiseDataVersion();
  _prefs.putBool(PREF_ON, on); // does nothing if it is saved already
  _on = on;
  if (!_hasFadeTime || _fadeTime == 0)
  {
    _scale = on ? SCALE_ON : 0;
  }
  _changedMs = millis();
  _unsaved = true;
  return _scale;
}

// Adds the fade time to a light with brightness, and takes over the commands
// that fade. The Matter library doesn't keep the fade time over a restart, so it
// is saved here.
void LightDriver::beginFadeTime()
{
  esp_matter::endpoint_t *ep = esp_matter::endpoint::get(esp_matter::node::get(), endpoint().getEndPointId());
  esp_matter::cluster_t *level = esp_matter::cluster::get(ep, LevelControl::Id);
  if (!level)
  {
    return;
  }
  _fadeTime = _prefs.getUShort(PREF_FADE_TIME, DEFAULT_FADE_TIME);
  _hasFadeTime = esp_matter::cluster::level_control::attribute::create_on_off_transition_time(level, _fadeTime);

  fadingLight = this;
  esp_matter::cluster_t *onOff = esp_matter::cluster::get(ep, OnOff::Id);
  for (uint32_t id : {OnOff::Commands::On::Id, OnOff::Commands::Off::Id, OnOff::Commands::Toggle::Id,
                      OnOff::Commands::OffWithEffect::Id})
  {
    esp_matter::command_t *command = esp_matter::command::get(onOff, id, esp_matter::COMMAND_FLAG_ACCEPTED);
    if (command)
    {
      esp_matter::command::set_user_callback(command, onCommand);
    }
  }
}

// Runs in the Matter task before Matter's own handling of an on/off command,
// which it replaces: that would fade the brightness.
esp_err_t LightDriver::onCommand(const chip::app::ConcreteCommandPath &path, chip::TLV::TLVReader &, void *handler)
{
  bool on = path.mCommandId == OnOff::Commands::On::Id ||
            (path.mCommandId == OnOff::Commands::Toggle::Id && !fadingLight->isOn());
  fadingLight->setOn(on);
  static_cast<chip::app::CommandHandler *>(handler)->AddStatus(path, chip::Protocols::InteractionModel::Status::Success);
  return ESP_FAIL; // answered above; this only skips Matter's own handling
}

void LightDriver::updateFadeTime()
{
  esp_matter_attr_val_t val = esp_matter_invalid(nullptr);
  if (_hasFadeTime &&
      endpoint().getAttributeVal(LevelControl::Id, LevelControl::Attributes::OnOffTransitionTime::Id, &val) &&
      val.val.u16 != _fadeTime)
  {
    _fadeTime = val.val.u16;
    _prefs.putUShort(PREF_FADE_TIME, _fadeTime);
    ESP_LOGI(TAG, "Fade time saved, %u.%u s", _fadeTime / 10, _fadeTime % 10);
  }
}

// True while Matter changes the brightness step by step, as a controller asked
// for a slow change.
bool LightDriver::isLevelMoving()
{
  esp_matter_attr_val_t val = esp_matter_invalid(nullptr);
  return _hasFadeTime &&
         endpoint().getAttributeVal(LevelControl::Id, LevelControl::Attributes::RemainingTime::Id, &val) &&
         val.val.u16 != 0;
}

// Moves the light's output towards on or off, over the fade time.
void LightDriver::fadeLoop()
{
  uint16_t target = _on ? SCALE_ON : 0;
  uint16_t scale = _scale;
  if (scale == target)
  {
    _fadeStepMs = millis();
    return;
  }
  uint32_t elapsedMs = millis() - _fadeStepMs;
  if (elapsedMs < FADE_STEP_MS)
  {
    return;
  }
  uint32_t fadeMs = _fadeTime * 100;
  uint32_t step = elapsedMs < fadeMs ? SCALE_ON * elapsedMs / fadeMs : SCALE_ON;
  if (step == 0)
  {
    return; // a very slow fade; wait for a whole step
  }
  _fadeStepMs = millis();
  if (target > scale)
  {
    scale = min<uint32_t>(target, scale + step);
  }
  else
  {
    scale = scale > step ? scale - step : 0;
  }
  _scale = scale;
  if (!_identify.active)
  {
    restore();
  }
}

// Saves the color and brightness. During a slow change by Matter it waits for
// the end instead of saving each step; the on/off state is saved by changed().
void LightDriver::saveLoop()
{
  // millis() is read after the flag: the Matter task may set it any time.
  if (_unsaved && millis() - _changedMs >= SAVE_DELAY_MS && !isLevelMoving())
  {
    _unsaved = false; // first, so a change while saving is saved next time
    ESP_LOGI(TAG, "%s light %s", name(), _on ? "on" : "off");
    saveLight();
  }
}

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
  fadeLoop();
  dimLoop();
  saveLoop();
  if (millis() - _fadeTimeCheckMs >= FADE_TIME_CHECK_MS)
  {
    _fadeTimeCheckMs = millis();
    updateFadeTime();
  }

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
