/**
 * wifi_manager.h
 * ------------------------------------------------------------------
 * Wi-Fi handling in AP + Station mode (WIFI_AP_STA):
 *   - The soft-AP (SSID = MAC address) is on for 5 minutes after boot.
 *     After that it switches off if "AP auto-off" is enabled and the
 *     station is connected; it comes back if the station is down for 60 s.
 *     While it is on, the pages can be reached at http://192.168.4.1
 *   - If a station network is stored, the device joins it at boot and
 *     reconnects automatically whenever the link drops.
 *   - mDNS: the pages can be opened as http://<deviceId>.local, and an
 *     _http._tcp service is announced (TXT: name, location, mac, fw).
 *   - Station IP: DHCP (default) or static address, mask, gateway, DNS.
 *   - Asynchronous network scanning for the configuration page.
 */
#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

namespace WifiMgr {
  /** Start the soft-AP and (if configured) connect to the saved network. */
  void begin();

  /** Call from loop(): monitors the station link and reconnects. */
  void loop();

  /** Ask for a reconnect with the (new) station credentials in `config`. */
  void requestStaReconnect();

  bool   staConnected();
  String staIp();
  String apIp();          // "" while the AP is switched off

  /** True while the Access Point is on (see the AP window in wifi_manager.cpp). */
  bool   apIsActive();

  /** The mDNS address of the web pages, e.g. "http://rtu-345678.local". */
  String mdnsUrl();

  /** Re-announce mDNS (e.g. after the sensor name or location changed). */
  void   refreshMdns();

  /**
   * Current station addressing: mode ("dhcp" / "static"), ip, mask, gw,
   * dns1, dns2 (empty strings while not connected).
   */
  void   fillIpInfo(JsonObject obj);

  /**
   * Validate static IP settings (same rules as the Modbus relay controller).
   * Returns nullptr if fine, otherwise a ?msg= error code for the web page.
   */
  const char* checkStaticIp(const String& ip, const String& mask, const String& gw,
                            const String& dns1, const String& dns2);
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
