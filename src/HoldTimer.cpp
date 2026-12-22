#include "HoldTimer.h"

bool HoldTimer::heldFor(bool condition, uint32_t ms)
{
  if (!condition)
  {
    _running = false;
    return false;
  }
  if (!_running)
  {
    _running = true;
    _startMs = millis();
  }
  return millis() - _startMs >= ms;
}
