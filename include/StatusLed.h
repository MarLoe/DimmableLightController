#pragma once

#include <Arduino.h>

// What the status LED can show. StatusLed.cpp has the color and blink of each.
enum class Status
{
  Normal,        // off
  Unpaired,      // blue, blinking: waiting for pairing, or for sharing
  Pairing,       // blue, blinking fast: pairing in progress
  PairingFailed, // red, blinking fast
  Connecting,    // green, blinking fast: paired, connecting to the network
  NoWiFi,        // red, blinking: can't connect to WiFi
  MatterFailed,  // red, steady: Matter didn't start
  NoIpAddress,   // yellow, blinking: on WiFi, but no IPv4 address
  Installing,    // purple, steady: installing an update
  UpdateFailed,  // purple, blinking
  Crashed,       // white, steady: restarted after a crash or power dip
};

// A WS2812 RGB LED that shows the device's status.
class StatusLed
{
public:
  explicit StatusLed(uint8_t pin) : _pin(pin) {}

  uint8_t pin() const { return _pin; }
  Status status() const { return _status; }

  // Sets up the LED, turned off.
  void begin() { off(); }

  // Turns the LED off. A status other than Normal turns it on again in loop().
  void off() { write(false); }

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
