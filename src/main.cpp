#include <Arduino.h>

#ifndef LIGHT_LED_PIN
#error "Set LIGHT_LED_PIN to the light's pin (RGB_BUILTIN for the onboard LED)"
#endif

constexpr uint8_t LIGHT_PIN = LIGHT_LED_PIN;

#if defined(LIGHT_DRIVER_RGB)

// Light color at full brightness (white).
constexpr uint8_t COLOR_R = 255;
constexpr uint8_t COLOR_G = 255;
constexpr uint8_t COLOR_B = 255;

constexpr const char *LIGHT_DRIVER_NAME = "RGB";

#elif defined(LIGHT_DRIVER_PWM)

constexpr uint32_t PWM_FREQ_HZ = 5000;
constexpr uint8_t PWM_RESOLUTION_BITS = 10;
constexpr uint32_t PWM_MAX = (1u << PWM_RESOLUTION_BITS) - 1;

constexpr const char *LIGHT_DRIVER_NAME = "PWM";

#else
#error "Define exactly one of LIGHT_DRIVER_RGB or LIGHT_DRIVER_PWM"
#endif

void initLight()
{
#if defined(LIGHT_DRIVER_PWM)
  ledcAttach(LIGHT_PIN, PWM_FREQ_HZ, PWM_RESOLUTION_BITS);
#endif
}

void setLevel(uint8_t percent)
{
  percent = min<uint8_t>(percent, 100);
#if defined(LIGHT_DRIVER_PWM)
  ledcWrite(LIGHT_PIN, PWM_MAX * percent / 100);
#else
  uint16_t level = 255 * percent / 100;
  rgbLedWrite(LIGHT_PIN, COLOR_R * level / 255, COLOR_G * level / 255, COLOR_B * level / 255);
#endif
}

void setup()
{
  Serial.begin(115200);
  initLight();
  setLevel(0);
  Serial.printf("DimmableLight started (%s driver, pin %u)\n", LIGHT_DRIVER_NAME, LIGHT_PIN);
}

void loop()
{
  // Demo: fade up and down.
  for (int p = 0; p <= 100; p++)
  {
    setLevel(p);
    delay(20);
  }
  for (int p = 100; p >= 0; p--)
  {
    setLevel(p);
    delay(20);
  }
}
