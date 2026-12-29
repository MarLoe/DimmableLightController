#include <Arduino.h>
#include <Matter.h>
#include <esp_netif.h>

#include "DeepSleep.h"
#include "HoldTimer.h"
#include "ReleaseUpdate.h"
#include "StatusLed.h"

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
// STATUS_LED_PIN sets the pin of the RGB status LED (StatusLed.h), per board. It
// may be the light's own LED: a status then covers the light until it clears.
//
// BUTTON_PIN sets the pin of the push button, per board; the button connects it to
// ground. Click toggles the light, double click sets full brightness, and holding
// dims it. Hold 10 s to remove it from all controllers (decommission) so it can be
// paired again.
//
// While not paired, the light starts off, to save power, and the board goes to
// deep sleep after UNPAIRED_SLEEP_DELAY_MS.
// Without WiFi, it sleeps for NO_WIFI_SLEEP_MS at a time and tries again in
// between. The button always wakes it up.
//
// Firmware updates over WiFi are pulled from GitHub releases (ReleaseUpdate.h).

[[maybe_unused]] static const char *TAG = "main";

// Name the accessory shows in Matter controllers (e.g. when adding it in
// Apple Home). Without it, Apple Home shows "Accessory".
static const char *DEVICE_NAME = "DimmableLight";

// Manufacturer shown in the controller's accessory details.
static const char *VENDOR_NAME = "ML-Consulting";

// How often the pairing codes are logged while not paired.
constexpr uint32_t PAIRING_INFO_INTERVAL_MS = 10000;

// How long the board stays awake while not paired and not being paired.
constexpr uint32_t UNPAIRED_SLEEP_DELAY_MS = 300000;
// How long it stays awake while showing Status::NoWiFi, and then sleeps.
constexpr uint32_t NO_WIFI_SLEEP_DELAY_MS = 30000;
constexpr uint32_t NO_WIFI_SLEEP_MS = 2 * 60 * 1000;

// How long WiFi or the IP address may be missing before it counts as an error.
// Until then the status is Status::Connecting.
constexpr uint32_t NETWORK_GRACE_MS = 15000;
// Events that are over once they happen are shown this long.
constexpr uint32_t CRASHED_SHOW_MS = 1000;
constexpr uint32_t PAIRING_FAILED_SHOW_MS = 5000;
constexpr uint32_t UPDATE_FAILED_SHOW_MS = 60000;

// Button: how long after a click a second one makes it a double click. A single
// click takes effect after this time.
constexpr uint32_t DOUBLE_CLICK_MS = 350;
// How long to hold it to start dimming, and to remove the light from all its
// controllers. Must leave time to dim from one end to the other (6 s).
constexpr uint32_t DIM_HOLD_MS = 500;
constexpr uint32_t REMOVE_HOLD_MS = 10000;

// Pause between two rounds of loop(). Lets the processor core rest, so the chip
// stays cooler; must stay well below a fade step (10 ms).
constexpr uint32_t LOOP_PAUSE_MS = 2;
// How often the chip's temperature is logged.
constexpr uint32_t TEMPERATURE_LOG_INTERVAL_MS = 60000;

#ifndef LIGHT_LED_PIN
#error "Set LIGHT_LED_PIN to the light's pin (RGB_BUILTIN for the onboard LED)"
#endif

#ifndef BUTTON_PIN
#error "Set BUTTON_PIN to the push button's pin (GPIO0-21, so it can wake the board)"
#endif

#ifndef STATUS_LED_PIN
#error "Set STATUS_LED_PIN to the board's RGB status LED (RGB_BUILTIN for the onboard LED)"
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

// The rest of the firmware only uses the common LightDriver interface.
static LightDriver &light = driver;
static MatterButton button;
static ReleaseUpdate release;
static StatusLed statusLed(STATUS_LED_PIN);
static DeepSleep deepSleep(BUTTON_PIN);

// Set by onMatterEvent() in the Matter task, read by loop().
static volatile bool pairingActive = false;
static volatile bool pairingFailed = false;

static bool updateFailed = false;

// After a timed wakeup the light stays off until WiFi is back or the button is
// clicked. Otherwise it would go on and off all through a WiFi outage.
static bool lightHeldOff = false;

void onMatterEvent(matterEvent_t event, const chip::DeviceLayer::ChipDeviceEvent *)
{
  switch (event)
  {
  case MATTER_COMMISSIONING_SESSION_STARTED:
    pairingActive = true;
    break;
  case MATTER_FAIL_SAFE_TIMER_EXPIRED: // pairing wasn't completed in time
    pairingFailed = true;
    pairingActive = false;
    break;
  case MATTER_COMMISSIONING_SESSION_STOPPED:
  case MATTER_COMMISSIONING_COMPLETE:
    pairingActive = false;
    break;
  default:
    break;
  }
}

void onUpdateEvent(ReleaseUpdate::Event event)
{
  if (event == ReleaseUpdate::Event::Installing)
  {
    statusLed.show(Status::Installing); // steady, as loop() is blocked now
  }
  else
  {
    updateFailed = true;
  }
}

// True if the last restart wasn't a normal one.
bool restartedAfterCrash()
{
  switch (esp_reset_reason())
  {
  case ESP_RST_PANIC:
  case ESP_RST_INT_WDT:
  case ESP_RST_TASK_WDT:
  case ESP_RST_WDT:
  case ESP_RST_BROWNOUT:
  case ESP_RST_PWR_GLITCH:
  case ESP_RST_CPU_LOCKUP:
    return true;
  default:
    return false;
  }
}

bool hasIpAddress()
{
  esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  esp_netif_ip_info_t info;
  return netif && esp_netif_get_ip_info(netif, &info) == ESP_OK && info.ip.addr != 0;
}

// True while a new controller can pair. That is also so on a paired light when
// pairing mode is turned on in an app, to share it with another controller.
bool isPairingWindowOpen()
{
  return esp_matter::is_started() &&
         chip::Server::GetInstance().GetCommissioningWindowManager().IsCommissioningWindowOpen();
}

// The status to show now, most important first.
Status currentStatus()
{
  static bool crashed = restartedAfterCrash();
  static HoldTimer crashedTimer, pairingFailedTimer, updateFailedTimer;
  static HoldTimer noWiFiTimer, noIpTimer;

  bool started = esp_matter::is_started();
  bool paired = started && Matter.isDeviceCommissioned();
  bool wifi = started && Matter.isWiFiConnected();

  // Every timer runs on each call, so none depends on what is shown.
  if (crashedTimer.heldFor(crashed, CRASHED_SHOW_MS))
    crashed = false;
  if (pairingFailedTimer.heldFor(pairingFailed, PAIRING_FAILED_SHOW_MS))
    pairingFailed = false;
  if (updateFailedTimer.heldFor(updateFailed, UPDATE_FAILED_SHOW_MS))
    updateFailed = false;
  bool ip = wifi && hasIpAddress();
  bool noWiFi = noWiFiTimer.heldFor(paired && !wifi, NETWORK_GRACE_MS);
  bool noIp = noIpTimer.heldFor(paired && wifi && !ip, NETWORK_GRACE_MS);

  if (!started)
    return Status::MatterFailed;
  if (crashed)
    return Status::Crashed;
  if (pairingFailed)
    return Status::PairingFailed;
  if (pairingActive)
    return Status::Pairing;
  if (!paired)
    return Status::Unpaired;
  if (noWiFi)
    return Status::NoWiFi;
  if (noIp)
    return Status::NoIpAddress;
  if (!ip)
    return Status::Connecting;
  if (isPairingWindowOpen())
    return Status::Unpaired;
  if (updateFailed)
    return Status::UpdateFailed;
  return Status::Normal;
}

void statusLoop()
{
  bool wasNormal = statusLed.status() == Status::Normal;
  statusLed.show(currentStatus());
  statusLed.loop();
  if (!wasNormal && statusLed.status() == Status::Normal && statusLed.pin() == light.pin())
  {
    light.update(); // the LED is the light's again
  }
  if (lightHeldOff && Matter.isWiFiConnected())
  {
    lightHeldOff = false;
    light.update();
  }
}

// Goes to deep sleep when the board has been unpaired and idle, or without
// WiFi, for a while. A phone that connects or pairs, and pressing the button,
// restart the wait.
void sleepLoop()
{
  static HoldTimer unpairedTimer, noWiFiTimer;

  bool unpaired = esp_matter::is_started() && !Matter.isDeviceCommissioned() &&
              !pairingActive && !pairingFailed &&
              chip::DeviceLayer::ConnectivityMgr().NumBLEConnections() == 0 &&
              !chip::Server::GetInstance().GetFailSafeContext().IsFailSafeArmed() &&
              !deepSleep.isButtonPressed();
  bool noWiFi = statusLed.status() == Status::NoWiFi && !deepSleep.isButtonPressed();

  bool sleepUnpaired = unpairedTimer.heldFor(unpaired, UNPAIRED_SLEEP_DELAY_MS);
  bool sleepNoWiFi = noWiFiTimer.heldFor(noWiFi, NO_WIFI_SLEEP_DELAY_MS);
  if (sleepUnpaired || sleepNoWiFi)
  {
    ESP_LOGW(TAG, "%s, going to sleep", sleepUnpaired ? "Not paired" : "No WiFi");
    light.blank();
    statusLed.off();
    deepSleep.enter(sleepUnpaired ? 0 : NO_WIFI_SLEEP_MS);
  }
}

// Logs Matter state changes. While not paired, repeats the pairing codes
// every PAIRING_INFO_INTERVAL_MS so they show up even if the serial monitor
// was opened late.
void matterStatusLoop()
{
  static bool first = true;
  static bool wasCommissioned = false;
  static bool wasWifiConnected = false;
  static bool wasOnline = false;
  static bool wasWindowOpen = false;
  static uint32_t lastPairingInfoMs = 0;

  bool commissioned = Matter.isDeviceCommissioned();
  bool wifiConnected = Matter.isWiFiConnected();
  bool online = Matter.isOnline();
  bool windowOpen = isPairingWindowOpen();

  if (!first && wasCommissioned && !commissioned)
  {
    // Removed from the last controller (button hold, or removed in the
    // controller's app). Restart so the device opens for pairing again.
    ESP_LOGW(TAG, "Matter: removed from all controllers, restarting");
    light.blank(); // stays off after the restart, see setup()
    delay(500);
    // A failed first pairing ends up here too; show it before restarting.
    statusLed.show(pairingFailed ? Status::PairingFailed : Status::Unpaired);
    for (uint32_t startMs = millis(); pairingFailed && millis() - startMs < PAIRING_FAILED_SHOW_MS;)
    {
      statusLed.loop();
      delay(10);
    }
    ESP.restart();
  }

  if (!first && !wasCommissioned && commissioned)
  {
    // Newly paired: don't keep the previous owner's settings. Sharing with
    // another controller doesn't get here, as the light is paired already.
    light.reset();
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
  if (first || windowOpen != wasWindowOpen)
  {
    ESP_LOGI(TAG, "Matter: pairing mode %s", windowOpen ? "on" : "off");
  }

  first = false;
  wasCommissioned = commissioned;
  wasWifiConnected = wifiConnected;
  wasOnline = online;
  wasWindowOpen = windowOpen;
}

// After a timed wakeup the light is off whatever Matter says. Makes that so in
// Matter too, before the button changes the light.
void endHeldOff()
{
  if (lightHeldOff)
  {
    lightHeldOff = false;
    light.turnOff(false);
  }
}

void buttonLoop()
{
  static bool started = false;
  static bool holding = false;
  static uint32_t holdStartMs = 0;

  if (!started)
  {
    // A press from before the start, to wake the board or to remove it from its
    // controllers, must not change the light: wait until it is released.
    if (digitalRead(BUTTON_PIN) == LOW)
    {
      return;
    }
    started = button.begin(BUTTON_PIN);
  }

  matterButtonEvent_t event;
  while ((event = button.poll()) != MATTER_BUTTON_NONE)
  {
    if (event == MATTER_BUTTON_CLICK)
    {
      ESP_LOGI(TAG, "Button: toggle light");
      endHeldOff();
      light.toggle();
    }
    else if (event == MATTER_BUTTON_DOUBLE_CLICK)
    {
      ESP_LOGI(TAG, "Button: full brightness");
      endHeldOff();
      light.turnOnFull();
    }
    else if (event == MATTER_BUTTON_LONG_HOLD)
    {
      ESP_LOGI(TAG, "Button: dim light");
      endHeldOff();
      light.startDimming();
      holding = true;
      holdStartMs = millis();
    }
  }

  if (holding && !button.isPressed())
  {
    holding = false;
    light.stopDimming();
  }
  else if (holding && millis() - holdStartMs >= REMOVE_HOLD_MS - DIM_HOLD_MS)
  {
    holding = false;
    ESP_LOGW(TAG, "Button: removing from all Matter controllers");
    light.stopDimming();
    light.turnOff();
    Matter.decommission();
  }
}

// Only logs, so it's left out when info messages aren't logged.
#if ARDUHAL_LOG_LEVEL >= ARDUHAL_LOG_LEVEL_INFO
// Logs the temperature inside the chip, which is higher than on its surface.
void temperatureLoop()
{
  static uint32_t lastLogMs = 0;
  if (millis() - lastLogMs >= TEMPERATURE_LOG_INTERVAL_MS)
  {
    lastLogMs = millis();
    ESP_LOGI(TAG, "Chip temperature %.1f C", temperatureRead());
  }
}
#endif

void setup()
{
  Serial.begin(115200); // ESP_LOGx output goes to this port
  delay(1000);          // give USB CDC a moment so the first lines aren't lost
  ESP_LOGI(TAG, "DimmableLight %s started (%s driver, pin %u)", FIRMWARE_VERSION, light.name(), light.pin());
  if (deepSleep.wokeByButton())
  {
    ESP_LOGI(TAG, "Woken up by the button");
  }
  else if (deepSleep.wokeByTimer())
  {
    ESP_LOGI(TAG, "Woken up to try WiFi again");
    lightHeldOff = true;
  }

  pinMode(BUTTON_PIN, INPUT_PULLUP); // buttonLoop() starts the button
  button.setDoubleClickGapMs(DOUBLE_CLICK_MS);
  button.setLongHoldMs(DIM_HOLD_MS);
  statusLed.begin();
  light.begin();
  release.onEvent(onUpdateEvent);
  Matter.onEvent(onMatterEvent);

  // Identity; must be set before Matter.begin().
  Matter.setVendorName(VENDOR_NAME);
  Matter.setProductName(DEVICE_NAME);
  Matter.setDeviceName(DEVICE_NAME);

  // Last step, after all endpoints are set up. Matter starts WiFi itself:
  // with the network it got during pairing, or Bluetooth pairing if none.
  Matter.begin();
  if (esp_matter::is_started() && !Matter.isDeviceCommissioned())
  {
    light.turnOff(false); // pairing mode: save power
  }
  else if (!lightHeldOff)
  {
    light.update(); // apply the restored state to the light
  }
}

void loop()
{
#if ARDUHAL_LOG_LEVEL >= ARDUHAL_LOG_LEVEL_INFO
  temperatureLoop();
#endif

  matterStatusLoop();
  light.loop(); // fade, dimming, Identify blink
  release.loop();
  buttonLoop();
  statusLoop(); // last, so it has the final say on a shared LED
  sleepLoop();

  delay(LOOP_PAUSE_MS);
}
