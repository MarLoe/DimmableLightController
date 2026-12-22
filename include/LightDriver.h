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

  // Runs the Identify blink. Call from loop().
  void loop();

  // Applies the Matter state to the light. Call after Matter.begin().
  void update();

  // Turns the light's output off, without changing the Matter or saved state.
  void blank() { showIdentify(false); }

  // Changes the light through Matter, so controllers see the change too.
  void toggle() { setOn(!isOn()); }
  void turnOff() { setOn(false); }

  // Turns the light off and sets its other values (color, brightness) back to
  // their first-boot defaults. Call after Matter.begin().
  void reset();

  // The Matter endpoint.
  MatterEndPoint &endpoint() { return _endpoint; }

protected:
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

  // Identify blink: showIdentify() turns the blink on or off; restore() puts
  // the light back to the state Matter holds.
  virtual void showIdentify(bool on) = 0;
  virtual void restore() = 0;

  // The on/off state Matter holds, and changing it through Matter. Every
  // Matter light has the On/Off cluster, so this works for all drivers.
  bool isOn();
  void setOn(bool on);

  // Saves the on/off state, for drivers to call when Matter changes the light.
  void saveOn(bool on);

private:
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
