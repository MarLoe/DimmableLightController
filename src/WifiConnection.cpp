#include "WifiConnection.h"

#include <algorithm>
#include <esp_mac.h>
#include <esp_wifi.h>

static const char *TAG = "wifi";

static const uint32_t SCAN_INTERVAL_MS = 10000;

static const char *statusName(wl_status_t s)
{
  switch (s)
  {
  case WL_CONNECTED:
    return "connected";
  case WL_NO_SSID_AVAIL:
    return "SSID not found";
  case WL_CONNECT_FAILED:
    return "connect failed (wrong password?)";
  case WL_CONNECTION_LOST:
    return "connection lost";
  case WL_DISCONNECTED:
    return "disconnected";
  case WL_IDLE_STATUS:
    return "idle";
  default:
    return "unknown";
  }
}

static const char *authName(wifi_auth_mode_t mode)
{
  switch (mode)
  {
  case WIFI_AUTH_OPEN:
    return "open";
  case WIFI_AUTH_WEP:
    return "WEP";
  case WIFI_AUTH_WPA_PSK:
    return "WPA";
  case WIFI_AUTH_WPA2_PSK:
    return "WPA2";
  case WIFI_AUTH_WPA_WPA2_PSK:
    return "WPA/WPA2";
  case WIFI_AUTH_WPA2_ENTERPRISE:
    return "WPA2-Enterprise";
  case WIFI_AUTH_WPA3_PSK:
    return "WPA3";
  case WIFI_AUTH_WPA2_WPA3_PSK:
    return "WPA2/WPA3";
  default:
    return "other";
  }
}

// Logs why the connection failed or dropped (e.g. NO_AP_FOUND, AUTH_FAIL).
// Runs on the WiFi event task.
static void onDisconnected(arduino_event_id_t event, arduino_event_info_t info)
{
  uint8_t reason = info.wifi_sta_disconnected.reason;
  ESP_LOGW(TAG, "Disconnect reason %u: %s", reason,
                WiFi.disconnectReasonName((wifi_err_reason_t)reason));
}

// The WiFi library saves the network passed to WiFi.begin(ssid, password) in
// flash (WiFi.persistent() is on by default). Read it back; WiFi must be started.
static bool readSavedCredentials(String &ssid, String &password)
{
  wifi_config_t conf;
  if (esp_wifi_get_config(WIFI_IF_STA, &conf) != ESP_OK)
  {
    return false;
  }
  // Not necessarily NUL-terminated when the field is full.
  char buffer[sizeof(conf.sta.password) + 1];
  memcpy(buffer, conf.sta.ssid, sizeof(conf.sta.ssid));
  buffer[sizeof(conf.sta.ssid)] = '\0';
  ssid = buffer;
  memcpy(buffer, conf.sta.password, sizeof(conf.sta.password));
  buffer[sizeof(conf.sta.password)] = '\0';
  password = buffer;
  return !ssid.isEmpty();
}

void WifiConnection::begin(const char *defaultSsid, const char *defaultPassword)
{
  WiFi.onEvent(onDisconnected, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.mode(WIFI_STA);

  String ssid, password;
  if (readSavedCredentials(ssid, password))
  {
    ESP_LOGI(TAG, "Using saved network '%s'", ssid.c_str());
  }
  else if (defaultSsid != nullptr && defaultSsid[0] != '\0')
  {
    ssid = defaultSsid;
    password = defaultPassword;
    ESP_LOGI(TAG, "No saved network, using default '%s'", ssid.c_str());
  }
  _ssid = ssid;

  // Read from the chip: WiFi.macAddress() returns zeros until the
  // interface has started.
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  ESP_LOGI(TAG, "Board MAC %02X:%02X:%02X:%02X:%02X:%02X",
                mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

  // Scan all channels and join the strongest AP with our SSID. The default
  // (fast scan) joins the first AP it finds, which may be far away.
  // Set before any WiFi.begin(), including a later one from connect().
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
  WiFi.setAutoReconnect(true); // the core reconnects by itself after a drop

  if (!configured())
  {
    // Production builds have no default network: wait for connect().
    ESP_LOGW(TAG, "No WiFi network configured, waiting for connect()");
    return;
  }

  scanLog();

  // Passing the credentials (even saved ones) applies the scan settings above
  // and saves them again.
  WiFi.begin(ssid.c_str(), password.c_str());

#ifdef WIFI_TX_POWER
  // Set per board in platformio.ini. Some ESP32-C3 0.42" OLED boards have a
  // poorly matched antenna and only connect at reduced TX power.
  WiFi.setTxPower(WIFI_TX_POWER);
#endif
  // getTxPower() is in units of 0.25 dBm.
  ESP_LOGI(TAG, "TX power %.1f dBm", (int)WiFi.getTxPower() / 4.0f);

  ESP_LOGI(TAG, "Connecting to '%s'", ssid.c_str());
}

void WifiConnection::connect(const String &ssid, const String &password)
{
  ESP_LOGI(TAG, "Switching to '%s'", ssid.c_str());
  _ssid = ssid;

  // A running scan blocks connecting; abort it; the next one starts on schedule.
  if (_scanRunning)
  {
    esp_wifi_scan_stop();
    WiFi.scanDelete();
    _scanRunning = false;
    _lastScanEndMs = millis();
  }

  WiFi.disconnect(false, false); // keep the radio on, don't erase stored config
  WiFi.begin(ssid.c_str(), password.c_str());
#ifdef WIFI_TX_POWER
  WiFi.setTxPower(WIFI_TX_POWER);
#endif
}

void WifiConnection::loop()
{
  wl_status_t status = WiFi.status();
  if (status != _lastStatus)
  {
    _lastStatus = status;

    if (status == WL_CONNECTED)
    {
      ESP_LOGI(TAG, "Connected to '%s', IP %s, AP %s, channel %d, RSSI %d dBm",
               _ssid.c_str(), WiFi.localIP().toString().c_str(),
               WiFi.BSSIDstr().c_str(), WiFi.channel(), WiFi.RSSI());
    }
    else if (status == WL_IDLE_STATUS || status == WL_DISCONNECTED)
    {
      ESP_LOGD(TAG, "%s", statusName(status));
    }
    else
    {
      ESP_LOGW(TAG, "%s", statusName(status));
    }
  }

  scanLoop();
}

void WifiConnection::startScan()
{
  if (_scanning)
  {
    return;
  }
  ESP_LOGD(TAG, "Scan started");
  _scanning = true;
  _lastScanEndMs = millis() - SCAN_INTERVAL_MS; // first scan right away
  notifyListeners(WifiEvent::ScanStarted);
}

void WifiConnection::stopScan()
{
  if (!_scanning)
  {
    return;
  }
  ESP_LOGD(TAG, "Scan stopped");
  _scanning = false;
  if (_scanRunning)
  {
    esp_wifi_scan_stop();
    WiFi.scanDelete();
    _scanRunning = false;
  }
  notifyListeners(WifiEvent::ScanStopped);
}

// Runs async scans while scanning is on. Polling scanComplete() keeps all
// of this on the loop task.
void WifiConnection::scanLoop()
{
  if (_scanRunning)
  {
    int16_t result = WiFi.scanComplete();
    if (result == WIFI_SCAN_RUNNING)
    {
      return;
    }

    _scanRunning = false;
    _lastScanEndMs = millis();
    if (result < 0)
    {
      // Typically while the station is busy connecting; retried on schedule.
      ESP_LOGW(TAG, "Scan failed, retrying in %u s", (unsigned)(SCAN_INTERVAL_MS / 1000));
      return;
    }

    collectScanResults(result);
    WiFi.scanDelete();
    ESP_LOGD(TAG, "Scan done: %u networks", (unsigned)_networks.size());
    notifyListeners(WifiEvent::NetworksUpdated);
    return;
  }

  if (!_scanning || millis() - _lastScanEndMs < SCAN_INTERVAL_MS)
  {
    return;
  }

  if (WiFi.scanNetworks(true /* async */, false /* show hidden */) == WIFI_SCAN_FAILED)
  {
    _lastScanEndMs = millis();
    ESP_LOGW(TAG, "Could not start scan, retrying in %u s", (unsigned)(SCAN_INTERVAL_MS / 1000));
    return;
  }
  _scanRunning = true;
}

// One entry per SSID (the strongest AP), hidden networks skipped, strongest first.
void WifiConnection::collectScanResults(int count)
{
  _networks.clear();
  for (int i = 0; i < count; i++)
  {
    String ssid = WiFi.SSID(i);
    if (ssid.isEmpty())
    {
      continue;
    }

    WifiNetwork network;
    network.ssid = ssid;
    network.rssi = WiFi.RSSI(i);
    network.channel = WiFi.channel(i);
    network.auth = WiFi.encryptionType(i);

    auto existing = std::find_if(_networks.begin(), _networks.end(),
                                 [&](const WifiNetwork &n)
                                 { return n.ssid == ssid; });
    if (existing == _networks.end())
    {
      _networks.push_back(network);
    }
    else if (network.rssi > existing->rssi)
    {
      *existing = network;
    }
  }

  std::sort(_networks.begin(), _networks.end(),
            [](const WifiNetwork &a, const WifiNetwork &b)
            { return a.rssi > b.rssi; });

  for (const WifiNetwork &n : _networks)
  {
    ESP_LOGV(TAG, "%-32s %4d dBm  channel %2u  %s", n.ssid.c_str(), (int)n.rssi,
             n.channel, authName(n.auth));
  }
}

void WifiConnection::notifyListeners(WifiEvent event)
{
  for (auto &listener : _listeners)
  {
    listener(event, _networks);
  }
}

// Diagnostics: list every access point broadcasting our SSID, strongest first.
// Blocks for a few seconds at startup.
void WifiConnection::scanLog()
{
  ESP_LOGI(TAG, "Scanning for '%s'...", _ssid.c_str());
  int count = WiFi.scanNetworks();
  if (count < 0)
  {
    ESP_LOGE(TAG, "Scan failed");
    return;
  }

  int matches = 0;
  for (int i = 0; i < count; i++) // results are sorted by RSSI, strongest first
  {
    if (WiFi.SSID(i) != _ssid)
    {
      continue;
    }
    matches++;
    ESP_LOGI(TAG, "AP %s  RSSI %4d dBm  channel %2d  %s",
                  WiFi.BSSIDstr(i).c_str(), WiFi.RSSI(i), WiFi.channel(i),
                  authName(WiFi.encryptionType(i)));
  }
  ESP_LOGI(TAG, "%d AP(s) with our SSID, %d networks in total", matches, count);
  WiFi.scanDelete();
}
