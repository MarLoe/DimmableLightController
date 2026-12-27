#pragma once

#include <Arduino.h>
#include <Matter.h>
#include <Preferences.h>

// Base class for the light drivers (RgbDriver, PwmDriver, OnOffDriver). It
// holds what they share: the pin, the state saved in flash, and switching the
// light through Matter. A driver adds its Matter light type and how it drives
// the hardware.
class LightDriver
{
public:
  // `endpoint` is the driver's Matter light. The base class only keeps a
  // reference to it, so it may be a driver member that isn't built yet.
  LightDriver(uint8_t pin, MatterEndPoint &endpoint) : _pin(pin), _endpoint(endpoint) {}
  virtual ~LightDriver() = default;

  // Driver name for the log, e.g. "RGB".
  virtual const char *name() const = 0;
  uint8_t pin() const { return _pin; }

  // Opens the saved state and sets up the light and its Matter endpoint with
  // it. Call before Matter.begin().
  void begin();

  // Runs the fade, the dimming and the Identify blink.
  void loop();

  // Applies the Matter state to the light. Call after Matter.begin().
  void update();

  // Turns the light's output off, without changing the Matter or saved state.
  void blank() { showIdentify(false); }

  // Changes the light through Matter, so controllers see the change too.
  void toggle() { setOn(!isOn()); }
  // Without `fade` the light goes off at once.
  void turnOff(bool fade = true);

  // Turns the light on at full brightness.
  void turnOnFull();

  // Dims the light until stopDimming() or the end of the range: full brightness,
  // or off. Goes the other way each time; a light that is off starts at the
  // bottom and goes up. Does nothing on a light without brightness.
  void startDimming();
  void stopDimming();

  // Turns the light off and sets its other values (color, brightness, fade
  // time) back to their first-boot defaults. Call after Matter.begin().
  void reset();

  // The Matter endpoint.
  MatterEndPoint &endpoint() { return _endpoint; }

protected:
  static constexpr uint16_t SCALE_ON = 4096;

  const uint8_t _pin;
  MatterEndPoint &_endpoint;

  // The last light state is kept in flash, so the light comes back the same
  // after a power cut. Drivers save their own extra values (color,
  // brightness) here too.
  Preferences _prefs;

  // Sets up the hardware and the Matter endpoint. `on` is the saved on/off
  // state; a driver reads its other saved values from _prefs.
  virtual void beginLight(bool on) = 0;

  // Sets the driver's extra values back to their defaults through Matter;
  // reset() has already turned the light off.
  virtual void resetLight() = 0;

  // Writes the color and brightness Matter holds to the light, scaled by
  // scale / SCALE_ON: 0 is off, and values in between are used while fading.
  virtual void show(uint16_t scale) = 0;

  // Identify blink: turns the blink on or off.
  virtual void showIdentify(bool on) = 0;

  // The on/off state Matter holds, and changing it through Matter. Every
  // Matter light has the On/Off cluster, so this works for all drivers.
  bool isOn();
  void setOn(bool on);

  // For drivers to call when Matter changes the light. Saves the on/off state
  // and starts the fade. Returns the scale to write the new color or brightness
  // with now; loop() does the rest of the fade.
  uint16_t changed(bool on);

  // Saves the driver's extra values. A driver with only on/off has none.
  virtual void saveLight() = 0;

private:
  // Set by changed(), usually in the Matter task.
  volatile bool _on = false;
  volatile uint16_t _scale = 0; // what the light shows now
  volatile bool _unsaved = false;
  volatile uint32_t _changedMs = 0;

  uint32_t _fadeStepMs = 0;

  // Fade time: Matter's OnOffTransitionTime, in tenths of a second. Lights
  // without brightness have none.
  //
  // Matter could do the fading, but it moves the light's brightness step by step
  // and only reports "off" at the end. The fade is done here instead: Matter
  // holds the new state from the start, so it can be saved, and turned around
  // halfway, and only the light's output fades.
  bool _hasFadeTime = false;
  uint16_t _fadeTime = 0;
  uint32_t _fadeTimeCheckMs = 0;

  // Dimming with the button, moving Matter's brightness.
  bool _dimming = false;
  bool _dimUp = true;
  uint8_t _dimFrom = 0;
  uint8_t _dimTo = 0;
  uint32_t _dimRangeMs = 0; // time for the whole range
  uint32_t _dimStartMs = 0;
  uint32_t _dimStepMs = 0;
  uint32_t _dimReportMs = 0;

  uint8_t level();
  void setLevel(uint8_t level);
  void reportLevel();
  void dimTo(uint8_t level, uint32_t rangeMs);
  void dimLoop();

  void raiseDataVersion();
  void beginFadeTime();
  void updateFadeTime();
  bool isLevelMoving();
  void fadeLoop();
  void saveLoop();
  void restore() { show(_scale); }
  static esp_err_t onCommand(const chip::app::ConcreteCommandPath &path, chip::TLV::TLVReader &data, void *handler);

  // Identify: a controller asks the light to show which one it is, e.g. Apple
  // Home's "Identify Accessory". The light then blinks. onIdentify() runs in
  // the Matter task, so it only records the request; loop() blinks.
  struct IdentifyState
  {
    bool active;
    uint32_t periodMs;   // on/off half-period
    uint32_t durationMs; // 0 = until the controller stops it
  };

  // Request from the Matter task, guarded by _identifyLock.
  volatile bool _identifyChanged = false;
  IdentifyState _identifyRequest = {};
  portMUX_TYPE _identifyLock = portMUX_INITIALIZER_UNLOCKED;

  // Blink state, used only by loop().
  IdentifyState _identify = {};
  uint32_t _identifyStartMs = 0;
  uint32_t _identifyToggleMs = 0;
  bool _identifyBlinkOn = false;

  bool onIdentify(bool active);
};
