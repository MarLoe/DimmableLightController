#pragma once

#include <Arduino.h>
#include <functional>

// Pulls new firmware from the project's GitHub releases.
//
// A release (made by .github/workflows/release.yml for a tag like v1.2.0) has:
//   version.txt              the release's tag
//   DimmableLight-<env>.bin  the firmware for each PlatformIO env, e.g.
//                            DimmableLight-matter_light_controller_pwm.bin
//
// Once WiFi is up, and then once a day, the board reads version.txt from the
// latest release. If it is newer than the running firmware, it downloads the
// firmware for its own variant into the other app partition and restarts.
//
// Only release builds update themselves: firmware whose version isn't an
// exact tag (a development build, e.g. "v1.2.0-3-gabc1234-dirty") never
// checks, so it isn't replaced behind your back.
//
// It also confirms new firmware (from here or flashed over USB): ESP-IDF
// rollback is on, and the firmware is only marked as good once it has WiFi.
// If it crashes or restarts before that, the board goes back to the previous
// firmware.
class ReleaseUpdate
{
public:
  enum class Event
  {
    Installing, // about to download and install; loop() blocks until it's done
    Failed,     // the download or installation failed
  };

  // Sets a function to call when an installation starts or fails.
  void onEvent(std::function<void(Event)> callback) { _onEvent = callback; }

  // Checks for and installs updates when it's time. Call from loop().
  void loop();

private:
  bool _confirmed = false;
  bool _wifiSeen = false;
  uint32_t _nextCheckMs = 0;
  std::function<void(Event)> _onEvent;

  void confirmFirmware();
  void check();
  void notify(Event event);
};
