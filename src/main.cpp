#include <Arduino.h>

// PWM output pin for the dimmable light (change to the GPIO you wire up).
constexpr uint8_t LIGHT_PIN = 1;
constexpr uint32_t PWM_FREQ_HZ = 5000;
constexpr uint8_t PWM_RESOLUTION_BITS = 10;
constexpr uint32_t PWM_MAX = (1u << PWM_RESOLUTION_BITS) - 1;

void setLevel(uint8_t percent) {
  percent = min<uint8_t>(percent, 100);
  ledcWrite(LIGHT_PIN, PWM_MAX * percent / 100);
}

void setup() {
  Serial.begin(115200);
  ledcAttach(LIGHT_PIN, PWM_FREQ_HZ, PWM_RESOLUTION_BITS);
  setLevel(0);
  Serial.println("DimmableLight started");
}

void loop() {
  // Demo: fade up and down.
  for (int p = 0; p <= 100; p++) { setLevel(p); delay(20); }
  for (int p = 100; p >= 0; p--) { setLevel(p); delay(20); }
}
