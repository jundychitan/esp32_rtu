/**
 * wifi_manager.h
 * ------------------------------------------------------------------
 * Wi-Fi handling in AP + Station mode (WIFI_AP_STA):
 *   - The soft-AP is always on, so the configuration pages can always
 *     be reached at http://192.168.4.1
 *   - If a station network is stored, the device joins it at boot and
 *     reconnects automatically whenever the link drops.
 *   - Asynchronous network scanning for the configuration page.
 */
#pragma once

#include <Arduino.h>

namespace WifiMgr {
  /** Start the soft-AP and (if configured) connect to the saved network. */
  void begin();

  /** Call from loop(): monitors the station link and reconnects. */
  void loop();

  /** Ask for a reconnect with the (new) station credentials in `config`. */
  void requestStaReconnect();

  bool   staConnected();
  String staIp();
  String apIp();
  int    staRssi();

  /** Start an asynchronous scan (ignored if one is running). */
  void startScan();

  /**
   * Scan status / results as JSON:
   *   {"status":"idle"} | {"status":"scanning"} |
   *   {"status":"done","networks":[{"ssid":"..","rssi":-50,"secure":true},..]}
   */
  String scanResultsJson();
}
