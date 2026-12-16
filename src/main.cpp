#include <Arduino.h>
#include <Matter.h>

// DimmableLight as a Matter accessory over WiFi. Pair it in Apple Home (or any
// Matter controller) with the QR code or manual pairing code from the log; the
// phone hands over the WiFi network via Bluetooth. Share it from there to
// Home Assistant (multi-admin).
//
// The light driver is chosen at compile time by the PlatformIO env:
//   LIGHT_DRIVER_RGB    RgbDriver: onboard WS2812 RGB LED, a Matter color light
//   LIGHT_DRIVER_PWM    PwmDriver: PWM (LEDC) on a GPIO, a Matter dimmable light
//   LIGHT_DRIVER_ONOFF  OnOffDriver: a GPIO switched on or off, a Matter on/off light
// LIGHT_LED_PIN sets the pin for every driver.
//
// BOOT button: click toggles the light, hold 5 s to remove it from all
// controllers (decommission) so it can be paired again.

static const char *TAG = "main";

// Name the accessory shows in Matter controllers (e.g. when adding it in
// Apple Home). Without it, Apple Home shows "Accessory".
static const char *DEVICE_NAME = "DimmableLight";

// Manufacturer shown in the controller's accessory details.
static const char *VENDOR_NAME = "ML-Consulting";

#ifndef LIGHT_LED_PIN
#error "Set LIGHT_LED_PIN to the light's pin (RGB_BUILTIN for the onboard LED)"
#endif

#if defined(LIGHT_DRIVER_RGB)
#include "RgbDriver.h"
static RgbDriver driver(LIGHT_LED_PIN);
#elif defined(LIGHT_DRIVER_PWM)
#include "PwmDriver.h"
static PwmDriver driver(LIGHT_LED_PIN);
#elif defined(LIGHT_DRIVER_ONOFF)
#include "OnOffDriver.h"
static OnOffDriver driver(LIGHT_LED_PIN);
#else
#error "Define exactly one of LIGHT_DRIVER_RGB, LIGHT_DRIVER_PWM or LIGHT_DRIVER_ONOFF"
#endif

constexpr uint8_t BUTTON_PIN = BOOT_PIN;

// The rest of the firmware only uses the common LightDriver interface.
static LightDriver &light = driver;
static MatterButton button;

// Logs Matter state changes. While not paired, repeats the pairing codes
// every PAIRING_INFO_INTERVAL_MS so they show up even if the serial monitor
// was opened late.
constexpr uint32_t PAIRING_INFO_INTERVAL_MS = 60000;

void matterStatusLoop()
{
  static bool first = true;
  static bool wasCommissioned = false;
  static bool wasWifiConnected = false;
  static bool wasOnline = false;
  static uint32_t lastPairingInfoMs = 0;

  bool commissioned = Matter.isDeviceCommissioned();
  bool wifiConnected = Matter.isWiFiConnected();
  bool online = Matter.isOnline();

  if (!first && wasCommissioned && !commissioned)
  {
    // Removed from the last controller (BOOT button hold, or removed in the
    // controller's app). Restart so the device opens for pairing again.
    ESP_LOGW(TAG, "Matter: removed from all controllers, restarting");
    delay(500);
    ESP.restart();
  }

  if (!commissioned && (first || millis() - lastPairingInfoMs >= PAIRING_INFO_INTERVAL_MS))
  {
    lastPairingInfoMs = millis();
    ESP_LOGI(TAG, "Matter: not paired. Manual pairing code: %s", Matter.getManualPairingCode().c_str());
    ESP_LOGI(TAG, "Matter: QR code: %s", Matter.getOnboardingQRCodeUrl().c_str());
  }
  if (first || commissioned != wasCommissioned)
  {
    ESP_LOGI(TAG, "Matter: %s", commissioned ? "paired" : "waiting for pairing");
  }
  if (first || wifiConnected != wasWifiConnected)
  {
    ESP_LOGI(TAG, "Matter: WiFi %s", wifiConnected ? "connected" : "not connected");
  }
  if (first || online != wasOnline)
  {
    ESP_LOGI(TAG, "Matter: controller %s", online ? "connected" : "not connected");
  }

  first = false;
  wasCommissioned = commissioned;
  wasWifiConnected = wifiConnected;
  wasOnline = online;
}

// Identify: a controller asks the light to show which one it is, e.g. Apple
// Home's "Identify Accessory" or during setup. The light then blinks.
// onIdentify runs in the Matter task, so it only records the request; the
// blinking runs in loop().
struct IdentifyState
{
  bool active;
  uint32_t periodMs;   // on/off half-period
  uint32_t durationMs; // 0 = until the controller stops it
};
static volatile bool identifyChanged = false;
static IdentifyState identifyRequest = {};
static portMUX_TYPE identifyLock = portMUX_INITIALIZER_UNLOCKED;

bool onIdentify(bool active)
{
  MatterIdentifyRequest req = light.endpoint().getIdentifyRequest();
  IdentifyState state = {active, 500, 0};
  if (active && req.fromTriggerEffect)
  {
    // TriggerEffect has no stop command, so time the effect here.
    switch (req.effectId)
    {
    case MatterIdentifyRequest::OKAY:
      state = {true, 400, 400}; // one flash
      break;
    case MatterIdentifyRequest::BREATHE:
      state = {true, 800, 15000};
      break;
    case MatterIdentifyRequest::CHANNEL_CHANGE:
      state = {true, 150, 8000};
      break;
    case MatterIdentifyRequest::FINISH:
    case MatterIdentifyRequest::STOP:
      state = {false, 0, 0};
      break;
    default: // BLINK and unknown effects
      state = {true, 200, 2000};
      break;
    }
  }
  ESP_LOGI(TAG, "Identify %s (%s, effect 0x%02x)", state.active ? "start" : "stop",
           req.fromTriggerEffect ? "trigger effect" : "identify time", req.effectId);

  portENTER_CRITICAL(&identifyLock);
  identifyRequest = state;
  identifyChanged = true;
  portEXIT_CRITICAL(&identifyLock);
  return true;
}

void identifyLoop()
{
  static IdentifyState state = {};
  static uint32_t startMs = 0;
  static uint32_t lastToggleMs = 0;
  static bool blinkOn = false;

  uint32_t now = millis();
  if (identifyChanged)
  {
    portENTER_CRITICAL(&identifyLock);
    IdentifyState next = identifyRequest;
    identifyChanged = false;
    portEXIT_CRITICAL(&identifyLock);

    if (next.active)
    {
      startMs = lastToggleMs = now;
      blinkOn = true;
      light.showIdentify(true);
    }
    else if (state.active)
    {
      light.restore();
    }
    state = next;
  }
  if (!state.active)
  {
    return;
  }

  if (state.durationMs != 0 && now - startMs >= state.durationMs)
  {
    state.active = false;
    light.restore();
  }
  else if (now - lastToggleMs >= state.periodMs)
  {
    lastToggleMs = now;
    blinkOn = !blinkOn;
    light.showIdentify(blinkOn);
  }
}

void buttonLoop()
{
  matterButtonEvent_t event;
  while ((event = button.poll()) != MATTER_BUTTON_NONE)
  {
    if (event == MATTER_BUTTON_CLICK)
    {
      ESP_LOGI(TAG, "Button: toggle light");
      light.toggle();
    }
    else if (event == MATTER_BUTTON_LONG_HOLD)
    {
      ESP_LOGW(TAG, "Button: removing from all Matter controllers");
      light.turnOff();
      Matter.decommission();
    }
  }
}

void setup()
{
  Serial.begin(115200); // ESP_LOGx output goes to this port
  delay(1000);          // give USB CDC a moment so the first lines aren't lost
  ESP_LOGI(TAG, "DimmableLight started (%s driver, pin %u)", light.name(), light.pin());

  button.begin(BUTTON_PIN);
  light.begin();
  light.endpoint().onIdentify(onIdentify);

  // Identity; must be set before Matter.begin().
  Matter.setVendorName(VENDOR_NAME);
  Matter.setProductName(DEVICE_NAME);
  Matter.setDeviceName(DEVICE_NAME);

  // Last step, after all endpoints are set up. Matter starts WiFi itself:
  // with the network it got during pairing, or Bluetooth pairing if none.
  Matter.begin();
  light.update(); // apply the restored state to the light
}

void loop()
{
  matterStatusLoop();
  identifyLoop();
  buttonLoop();
}
