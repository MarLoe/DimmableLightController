#pragma once

#include <Arduino.h>

// What the status LED can show. StatusLed.cpp has the color and blink of each.
enum class Status
{
  Normal,        // off
  Unpaired,      // blue, blinking: waiting for pairing
  Pairing,       // blue, blinking fast: pairing in progress
  PairingClosed, // blue, short flash: not paired, and pairing has timed out
  PairingFailed, // red, blinking fast
  NoWiFi,        // red, blinking: can't connect to WiFi
  MatterFailed,  // red, steady: Matter didn't start
  NoIpAddress,   // yellow, blinking: on WiFi, but no IPv4 address
  Installing,    // purple, steady: installing an update
  UpdateFailed,  // purple, blinking
  Crashed,       // white, blinking fast: restarted after a crash or power dip
};

// A WS2812 RGB LED that shows the device's status.
class StatusLed
{
public:
  explicit StatusLed(uint8_t pin) : _pin(pin) {}

  uint8_t pin() const { return _pin; }
  Status status() const { return _status; }

  // Turns the LED off.
  void begin() { write(false); }

  // Changes the status, and the LED with it.
  void show(Status status);

  // Runs the blink. Call from loop(). Leaves the LED alone when the status is
  // Normal, so another driver can use the same LED then.
  void loop();

private:
  const uint8_t _pin;
  Status _status = Status::Normal;
  uint32_t _startMs = 0;
  uint32_t _writeMs = 0;

  void write(bool on);
};
