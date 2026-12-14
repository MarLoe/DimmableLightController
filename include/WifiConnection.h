// WiFi station connection: scans, joins the strongest AP with the given SSID,
// reconnects automatically and logs status changes (ESP_LOGx, tag "wifi").
//
// The network is saved by the WiFi library itself (WiFi.persistent(), on by
// default), so a network chosen with connect() is used again after a reboot.
// Also scans for networks on request (e.g. for a WiFi settings screen).
#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <functional>
#include <vector>

struct WifiNetwork
{
  String ssid;
  int32_t rssi = 0; // dBm, strongest AP with this SSID
  uint8_t channel = 0;
  wifi_auth_mode_t auth = WIFI_AUTH_OPEN;

  bool open() const { return auth == WIFI_AUTH_OPEN; }
};

enum class WifiEvent
{
  ScanStarted,
  NetworksUpdated, // networks() holds the result of a finished scan
  ScanStopped
};

class WifiConnection
{
public:
  // Called from loop() (never from another task).
  using Listener = std::function<void(WifiEvent event, const std::vector<WifiNetwork> &networks)>;

  void onEvent(Listener listener) { _listeners.push_back(listener); }

  // Start connecting to the saved network, or to defaultSsid/defaultPassword
  // when none is saved yet (first boot, erased flash). With neither (an empty
  // default, as in production) it doesn't connect and waits for connect().
  // Returns immediately; call loop() to follow progress.
  void begin(const char *defaultSsid, const char *defaultPassword);

  // Call from loop(): logs status changes and drives scanning.
  void loop();

  bool connected() const { return WiFi.status() == WL_CONNECTED; }
  const String &ssid() const { return _ssid; }

  // False until a network is known (saved, default or via connect()).
  bool configured() const { return !_ssid.isEmpty(); }

  // Drop the current network and join another one. The WiFi library saves
  // it (even if the password turns out to be wrong); the next boot uses it.
  void connect(const String &ssid, const String &password);

  // Scan for networks every 10 s until stopScan(). Each finished scan
  // notifies listeners with NetworksUpdated.
  void startScan();
  void stopScan();
  bool scanning() const { return _scanning; }

  // Result of the last finished scan: one entry per SSID, strongest first.
  const std::vector<WifiNetwork> &networks() const { return _networks; }

private:
  void scanLog();
  void scanLoop();
  void collectScanResults(int count);
  void notifyListeners(WifiEvent event);

  String _ssid;
  wl_status_t _lastStatus = WL_IDLE_STATUS;

  bool _scanning = false;      // startScan() called, not yet stopped
  bool _scanRunning = false;   // an async scan is in progress
  uint32_t _lastScanEndMs = 0; // when the last scan finished (or failed)
  std::vector<WifiNetwork> _networks;
  std::vector<Listener> _listeners;
};
