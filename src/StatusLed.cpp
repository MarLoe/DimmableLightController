#include "StatusLed.h"

[[maybe_unused]] static const char *TAG = "status";

// Color order of the LED (platformio.ini). The usual WS2812 order is GRB.
#ifndef STATUS_LED_RGB_ORDER
#define STATUS_LED_RGB_ORDER LED_COLOR_ORDER_GRB
#endif

// How often the LED is written, even if unchanged: on an LED shared with the
// light, this covers changes a controller makes to the light meanwhile.
constexpr uint32_t REFRESH_MS = 50;

struct Pattern
{
  const char *name;
  uint8_t r, g, b;
  uint16_t onMs, offMs; // offMs 0 = steady
};

static Pattern patternOf(Status status)
{
  switch (status)
  {
  case Status::Unpaired:
    return {"waiting for pairing", 0, 0, 64, 500, 500};
  case Status::Pairing:
    return {"pairing", 0, 0, 64, 100, 100};
  case Status::PairingFailed:
    return {"pairing failed", 64, 0, 0, 100, 100};
  case Status::Connecting:
    return {"connecting to the network", 0, 64, 0, 100, 100};
  case Status::NoWiFi:
    return {"no WiFi connection", 64, 0, 0, 500, 500};
  case Status::MatterFailed:
    return {"Matter didn't start", 64, 0, 0, 1000, 0};
  case Status::NoIpAddress:
    return {"no IP address", 64, 40, 0, 500, 500};
  case Status::Installing:
    return {"installing update", 40, 0, 64, 1000, 0};
  case Status::UpdateFailed:
    return {"update failed", 40, 0, 64, 500, 500};
  case Status::Crashed:
    return {"restarted after a crash or power dip", 40, 40, 40, 1000, 0};
  case Status::Normal:
    break;
  }
  return {"normal", 0, 0, 0, 1000, 0};
}

void StatusLed::show(Status status)
{
  if (status == _status)
  {
    return;
  }
  _status = status;
  _startMs = _writeMs = millis();
  ESP_LOGI(TAG, "Status: %s", patternOf(status).name);
  write(true);
}

void StatusLed::loop()
{
  uint32_t now = millis();
  if (_status == Status::Normal || now - _writeMs < REFRESH_MS)
  {
    return;
  }
  _writeMs = now;
  Pattern pattern = patternOf(_status);
  write((now - _startMs) % (pattern.onMs + pattern.offMs) < pattern.onMs);
}

void StatusLed::write(bool on)
{
  Pattern pattern = patternOf(_status);
  rgbLedWriteOrdered(_pin, STATUS_LED_RGB_ORDER, on ? pattern.r : 0, on ? pattern.g : 0, on ? pattern.b : 0);
}
