#pragma once

#include <Arduino.h>

// Measures how long a condition has been true without a break.
class HoldTimer
{
public:
  // Call regularly with the condition. True once it has held for ms.
  bool heldFor(bool condition, uint32_t ms);

private:
  bool _running = false;
  uint32_t _startMs = 0;
};
