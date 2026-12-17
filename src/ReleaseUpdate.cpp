#include "ReleaseUpdate.h"

#include <HTTPClient.h>
#include <HTTPUpdate.h>
#include <Matter.h>
#include <NetworkClientSecure.h>
#include <esp_ota_ops.h>

static const char *TAG = "release";

#ifndef FIRMWARE_VERSION
#define FIRMWARE_VERSION "unknown"
#endif
#ifndef FIRMWARE_ENV
#error "FIRMWARE_ENV is set by scripts/firmware_version.py (extra_scripts in platformio.ini)"
#endif
#ifndef RELEASE_REPO_URL
#error "Set RELEASE_REPO_URL in platformio.ini"
#endif

// First check this long after WiFi comes up, then every CHECK_INTERVAL_MS.
constexpr uint32_t FIRST_CHECK_DELAY_MS = 60UL * 1000;
constexpr uint32_t CHECK_INTERVAL_MS = 24UL * 60 * 60 * 1000;

// Tells the Arduino core not to mark new firmware as good at startup;
// confirmFirmware() does that once WiFi is up.
bool verifyRollbackLater() { return true; }

// A release version: "vMAJOR.MINOR.PATCH" and nothing else.
struct Version
{
  int major, minor, patch;
};

// Parses a run of digits; false if there is none.
static bool parseNumber(const char *&p, int &value)
{
  if (!isdigit((unsigned char)*p))
  {
    return false;
  }
  value = 0;
  while (isdigit((unsigned char)*p))
  {
    value = value * 10 + (*p++ - '0');
  }
  return true;
}

// Hand-written instead of sscanf, which would add ~16 KB of firmware.
static bool parseVersion(const String &text, Version &version)
{
  const char *p = text.c_str();
  return *p++ == 'v' &&
         parseNumber(p, version.major) && *p++ == '.' &&
         parseNumber(p, version.minor) && *p++ == '.' &&
         parseNumber(p, version.patch) && *p == '\0';
}

static bool isNewer(const Version &a, const Version &b)
{
  if (a.major != b.major)
    return a.major > b.major;
  if (a.minor != b.minor)
    return a.minor > b.minor;
  return a.patch > b.patch;
}

void ReleaseUpdate::loop()
{
  if (!Matter.isWiFiConnected())
  {
    return;
  }
  if (!_confirmed)
  {
    confirmFirmware();
  }
  if (!_wifiSeen)
  {
    _wifiSeen = true;
    _nextCheckMs = millis() + FIRST_CHECK_DELAY_MS;
    return;
  }
  if ((int32_t)(millis() - _nextCheckMs) >= 0)
  {
    _nextCheckMs = millis() + CHECK_INTERVAL_MS;
    check();
  }
}

void ReleaseUpdate::confirmFirmware()
{
  _confirmed = true;
  esp_ota_img_states_t state;
  if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
      state == ESP_OTA_IMG_PENDING_VERIFY)
  {
    esp_ota_mark_app_valid_cancel_rollback();
    ESP_LOGW(TAG, "New firmware %s is on WiFi; marked as good", FIRMWARE_VERSION);
  }
}

void ReleaseUpdate::check()
{
  Version current;
  if (!parseVersion(FIRMWARE_VERSION, current))
  {
    ESP_LOGI(TAG, "Firmware %s isn't a release build; not checking for updates", FIRMWARE_VERSION);
    _nextCheckMs = millis() + CHECK_INTERVAL_MS; // keeps it quiet
    return;
  }

  NetworkClientSecure client;
  client.useBuiltinCACertBundle(); // check GitHub's certificate

  // The latest release's tag. GitHub redirects /latest/download/ to the
  // newest release that isn't a pre-release.
  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  String latestText;
  if (!http.begin(client, RELEASE_REPO_URL "/releases/latest/download/version.txt"))
  {
    ESP_LOGE(TAG, "Update check failed: bad URL");
    return;
  }
  int status = http.GET();
  if (status == HTTP_CODE_OK)
  {
    latestText = http.getString();
    latestText.trim();
  }
  http.end();
  if (status != HTTP_CODE_OK)
  {
    ESP_LOGE(TAG, "Update check failed: HTTP %d", status);
    return;
  }

  Version latest;
  if (!parseVersion(latestText, latest))
  {
    ESP_LOGE(TAG, "Update check failed: latest version is \"%s\"", latestText.c_str());
    return;
  }
  if (!isNewer(latest, current))
  {
    ESP_LOGI(TAG, "Firmware %s is up to date (latest %s)", FIRMWARE_VERSION, latestText.c_str());
    return;
  }

  String url = String(RELEASE_REPO_URL "/releases/download/") + latestText + "/DimmableLight-" FIRMWARE_ENV ".bin";
  ESP_LOGW(TAG, "Updating %s -> %s from %s (free heap %u bytes)", FIRMWARE_VERSION, latestText.c_str(),
           url.c_str(), ESP.getFreeHeap());

  httpUpdate.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  httpUpdate.onProgress([](int done, int total)
                        {
                          static int lastTenth = -1;
                          int tenth = total > 0 ? done * 10 / total : 0;
                          if (tenth != lastTenth)
                          {
                            lastTenth = tenth;
                            ESP_LOGI(TAG, "Download %d%%", tenth * 10);
                          } });
  // Restarts into the new firmware when the download succeeds.
  t_httpUpdate_return result = httpUpdate.update(client, url, FIRMWARE_VERSION);
  if (result == HTTP_UPDATE_FAILED)
  {
    ESP_LOGE(TAG, "Update failed: %s", httpUpdate.getLastErrorString().c_str());
  }
  else if (result == HTTP_UPDATE_NO_UPDATES)
  {
    ESP_LOGI(TAG, "Server says no update");
  }
}
