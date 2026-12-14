#include <Arduino.h>

#include "config.h"
#include "WifiConnection.h"

static const char *TAG = "main";

static WifiConnection wifi;

#ifndef LIGHT_LED_PIN
#error "Set LIGHT_LED_PIN to the light's pin (RGB_BUILTIN for the onboard LED)"
#endif

constexpr uint8_t LIGHT_PIN = LIGHT_LED_PIN;

#if defined(LIGHT_DRIVER_RGB)

// Current light color at full brightness. stepColor() moves it around the color wheel.
uint8_t colorR = 255;
uint8_t colorG = 0;
uint8_t colorB = 0;
uint16_t hue = 0; // 0-359 degrees

// Hue degrees to advance per stepColor() call.
constexpr uint16_t HUE_STEP = 1;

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
  rgbLedWrite(LIGHT_PIN, colorR * level / 255, colorG * level / 255, colorB * level / 255);
#endif
}

// RGB: advance the hue and set the matching fully saturated color.
// PWM: a single-color light has no hue, so this does nothing.
void stepColor()
{
#if defined(LIGHT_DRIVER_RGB)
  hue = (hue + HUE_STEP) % 360;
  uint8_t rise = (hue % 60) * 255 / 60; // 0 -> 255 across each 60 degree sector
  uint8_t fall = 255 - rise;
  switch (hue / 60)
  {
  case 0: colorR = 255;  colorG = rise; colorB = 0;    break; // red -> yellow
  case 1: colorR = fall; colorG = 255;  colorB = 0;    break; // yellow -> green
  case 2: colorR = 0;    colorG = 255;  colorB = rise; break; // green -> cyan
  case 3: colorR = 0;    colorG = fall; colorB = 255;  break; // cyan -> blue
  case 4: colorR = rise; colorG = 0;    colorB = 255;  break; // blue -> magenta
  default: colorR = 255; colorG = 0;    colorB = fall; break; // magenta -> red
  }
#endif
}

// Demo: fade up and down, one step per FADE_STEP_MS. The RGB driver also
// cycles through colors. Non-blocking, so loop() keeps servicing WiFi.
constexpr uint32_t FADE_STEP_MS = 20;

void fadeLoop()
{
  static uint32_t lastStepMs = 0;
  static int level = 0;
  static int direction = 1;

  if (millis() - lastStepMs < FADE_STEP_MS)
  {
    return;
  }
  lastStepMs = millis();

  stepColor();
  setLevel(level);

  level += direction;
  if (level >= 100 || level <= 0)
  {
    direction = -direction;
  }
}

void setup()
{
  Serial.begin(115200); // ESP_LOGx output goes to this port
  delay(1000);          // give USB CDC a moment so the first lines aren't lost
  initLight();
  setLevel(0);
  ESP_LOGI(TAG, "DimmableLight started (%s driver, pin %u)", LIGHT_DRIVER_NAME, LIGHT_PIN);

  wifi.begin(WIFI_SSID, WIFI_PASSWORD);
}

void loop()
{
  wifi.loop();
  fadeLoop();
}
