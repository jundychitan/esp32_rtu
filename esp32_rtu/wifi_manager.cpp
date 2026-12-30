/**
 * wifi_manager.cpp
 * ------------------------------------------------------------------
 * Wi-Fi AP + Station management.
 */
#include "wifi_manager.h"
#include "config.h"

#include <WiFi.h>
#include <ESPmDNS.h>
#include <ArduinoJson.h>

namespace {
  uint32_t lastStaAttemptMs   = 0;
  bool     reconnectRequested = false;
  uint32_t reconnectAtMs      = 0;
  bool     wasConnected       = false;
  bool     apActive           = false;
  uint32_t disconnectedSinceMs = 0;   // when the station link was lost
  uint32_t lastApFailMs       = 0;    // last failed AP start (retry at most every 10 s)
  bool     apFailed           = false;

  /** Start the soft-AP (SSID = MAC address) if it is not running. */
  void startAccessPoint() {
    if (apActive) return;
    if (apFailed && millis() - lastApFailMs < 10000) return;
    WiFi.mode(WIFI_AP_STA);
    bool ok = WiFi.softAP(config.apSsid.c_str(), config.apPassword.c_str());
    if (!ok) {
      // Invalid stored password (e.g. too short): fall back to the default
      Serial.println("[WIFI] softAP failed with stored credentials, using defaults");
      config.apPassword = DEFAULT_AP_PASSWORD;
      ok = WiFi.softAP(config.apSsid.c_str(), config.apPassword.c_str());
    }
    apActive = ok;
    apFailed = !ok;
    if (!ok) lastApFailMs = millis();
    Serial.printf("[WIFI] AP '%s' %s, IP %s\n", config.apSsid.c_str(),
                  ok ? "started" : "FAILED", WiFi.softAPIP().toString().c_str());
  }

  /** Switch the soft-AP off and keep only the station link. */
  void stopAccessPoint() {
    if (!apActive) return;
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    apActive = false;
    Serial.println("[WIFI] AP disabled (station connected, AP auto-off enabled)");
  }

  /**
   * Access Point window (same behaviour as the Modbus relay controller):
   *  - The AP is on for AP_ACTIVE_WINDOW_MS (5 min) after boot.
   *  - After that it is switched off, but only if "AP auto-off" is enabled
   *    AND the station is connected to the Wi-Fi network.
   *  - Fail-safe: if the station has been disconnected for AP_FAILSAFE_MS
   *    (60 s), or no network is configured, the AP comes back, so the
   *    device can never become unreachable.
   */
  void handleApWindow(uint32_t now, bool connected) {
    const bool windowOver = now > AP_ACTIVE_WINDOW_MS;
    if (windowOver && config.apAutoOff && connected) {
      stopAccessPoint();
    } else if (!apActive && !connected &&
               (config.staSsid.isEmpty() || now - disconnectedSinceMs > AP_FAILSAFE_MS)) {
      Serial.println("[WIFI] Station down - bringing the AP back");
      startAccessPoint();
    } else if (!apActive && !config.apAutoOff) {
      startAccessPoint();   // auto-off was switched off on the web page
    }
  }

  bool mdnsUp = false;

  /**
   * Start (or restart) mDNS so the device can be opened as
   * http://<deviceId>.local, on the AP and on the Wi-Fi network. An
   * _http._tcp service record is announced too, with the sensor name,
   * location, MAC and firmware version as TXT entries.
   */
  void startMdns() {
    if (mdnsUp) MDNS.end();
    if (!MDNS.begin(config.deviceId.c_str())) {
      Serial.println("[MDNS] Failed to start");
      mdnsUp = false;
      return;
    }
    MDNS.addService("http", "tcp", HTTP_PORT);
    MDNS.addServiceTxt("http", "tcp", "name",     config.sensorName.c_str());
    MDNS.addServiceTxt("http", "tcp", "location", config.location.c_str());
    MDNS.addServiceTxt("http", "tcp", "mac",      ConfigStore::macAddress().c_str());
    MDNS.addServiceTxt("http", "tcp", "fw",       FW_VERSION);
    mdnsUp = true;
    Serial.printf("[MDNS] http://%s.local\n", config.deviceId.c_str());
  }

  /**
   * Static IP (if configured) must be set before every WiFi.begin();
   * DHCP needs nothing. DNS 1 defaults to the gateway.
   */
  void applyIpConfig() {
    if (!config.staticIp) return;
    IPAddress ip, mask, gw, d1, d2;
    if (!ip.fromString(config.ipAddr) || !mask.fromString(config.ipMask) ||
        !gw.fromString(config.ipGateway)) {
      Serial.println("[WIFI] Static IP settings incomplete - using DHCP");
      return;
    }
    if (!d1.fromString(config.ipDns1)) d1 = gw;
    if (!d2.fromString(config.ipDns2)) d2 = IPAddress(0, 0, 0, 0);
    if (WiFi.config(ip, gw, mask, d1, d2)) {
      Serial.printf("[WIFI] Static IP %s mask %s gw %s dns %s\n", config.ipAddr.c_str(),
                    config.ipMask.c_str(), config.ipGateway.c_str(), d1.toString().c_str());
    } else {
      Serial.println("[WIFI] WiFi.config() failed - using DHCP");
    }
  }

  /** Begin connecting to the stored station network (non-blocking). */
  void beginStation() {
    if (config.staSsid.isEmpty()) return;
    Serial.printf("[WIFI] Connecting to '%s'...\n", config.staSsid.c_str());
    WiFi.disconnect(false, false);  // drop any old STA link, keep the AP running
    applyIpConfig();
    WiFi.begin(config.staSsid.c_str(), config.staPassword.c_str());
    lastStaAttemptMs = millis();
  }

  bool scanRunning() { return WiFi.scanComplete() == WIFI_SCAN_RUNNING; }
}

namespace WifiMgr {

void begin() {
  WiFi.persistent(false);       // credentials are stored by ConfigStore, not the SDK
  WiFi.setHostname(config.deviceId.c_str());   // DHCP host name (before WiFi.mode)
  WiFi.mode(WIFI_AP_STA);
  WiFi.setAutoReconnect(true);

  startAccessPoint();

  startMdns();                  // reachable as <id>.local on the AP side too

  if (config.staSsid.isEmpty()) {
    Serial.println("[WIFI] No station network configured - AP only");
    return;
  }

  // A network is stored: try to join it before starting the main program
  beginStation();
  const uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < STA_CONNECT_TIMEOUT_MS) {
    delay(250);
    Serial.print('.');
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    wasConnected = true;
    Serial.printf("[WIFI] Connected to '%s', IP %s\n",
                  config.staSsid.c_str(), WiFi.localIP().toString().c_str());
    startMdns();                // announce on the Wi-Fi network as well
  } else {
    Serial.println("[WIFI] Could not connect yet - will keep retrying in background");
  }
}

void loop() {
  const uint32_t now = millis();

  // Apply new credentials shortly after they were saved (gives the web
  // server time to deliver its response first)
  if (reconnectRequested && (int32_t)(now - reconnectAtMs) >= 0) {
    reconnectRequested = false;
    if (config.staSsid.isEmpty()) {
      Serial.println("[WIFI] Station network removed");
      WiFi.disconnect(false, true);
    } else {
      beginStation();
    }
    return;
  }

  const bool connected = WiFi.status() == WL_CONNECTED;

  // Log connection state changes
  if (connected != wasConnected) {
    wasConnected = connected;
    if (connected) {
      Serial.printf("[WIFI] Connected (%s), IP %s mask %s gw %s\n",
                    config.staticIp ? "static" : "DHCP", WiFi.localIP().toString().c_str(),
                    WiFi.subnetMask().toString().c_str(), WiFi.gatewayIP().toString().c_str());
      startMdns();              // re-announce on the new connection
    } else {
      Serial.println("[WIFI] Station link lost");
      disconnectedSinceMs = now;
    }
  }

  handleApWindow(now, connected);

  // Periodically retry the saved network while disconnected.
  // Skipped during a scan because both use the same radio.
  if (!connected && !config.staSsid.isEmpty() && !scanRunning() &&
      now - lastStaAttemptMs >= STA_RETRY_INTERVAL_MS) {
    beginStation();
  }
}

void requestStaReconnect() {
  reconnectRequested = true;
  reconnectAtMs      = millis() + 1000;
}

bool   staConnected() { return WiFi.status() == WL_CONNECTED; }
String staIp()        { return staConnected() ? WiFi.localIP().toString() : String(""); }
String apIp()         { return apActive ? WiFi.softAPIP().toString() : String(""); }
bool   apIsActive()   { return apActive; }
String mdnsUrl()      { return "http://" + config.deviceId + ".local"; }
void   refreshMdns()  { startMdns(); }

void fillIpInfo(JsonObject obj) {
  const bool c = staConnected();
  auto q = [c](IPAddress a) {
    return (c && a != IPAddress(0, 0, 0, 0)) ? a.toString() : String("");
  };
  obj["mode"] = config.staticIp ? "static" : "dhcp";
  obj["ip"]   = q(WiFi.localIP());
  obj["mask"] = q(WiFi.subnetMask());
  obj["gw"]   = q(WiFi.gatewayIP());
  obj["dns1"] = q(WiFi.dnsIP(0));
  obj["dns2"] = q(WiFi.dnsIP(1));
}

namespace {
  uint32_t ipU32(const IPAddress& a) {
    return ((uint32_t)a[0] << 24) | ((uint32_t)a[1] << 16) | ((uint32_t)a[2] << 8) | a[3];
  }
}

const char* checkStaticIp(const String& sIp, const String& sMask, const String& sGw,
                          const String& sD1, const String& sD2) {
  IPAddress ip, mask, gw, d;
  if (!ip.fromString(sIp))                 return "err_ip_addr";
  if (!mask.fromString(sMask))             return "err_ip_mask";
  if (!gw.fromString(sGw))                 return "err_ip_gw";
  if (sD1.length() && !d.fromString(sD1))  return "err_ip_dns";
  if (sD2.length() && !d.fromString(sD2))  return "err_ip_dns";
  const uint32_t i = ipU32(ip), m = ipU32(mask), g = ipU32(gw), inv = ~m;
  if (m == 0 || (inv & (inv + 1)) != 0 || inv < 3)  return "err_ip_mask";   // contiguous, /30 at most
  if ((i & m) != (g & m))                           return "err_ip_subnet";
  if ((i & inv) == 0 || (i & inv) == inv)           return "err_ip_netbc";
  if ((g & inv) == 0 || (g & inv) == inv)           return "err_gw_netbc";
  if (i == g)                                       return "err_ip_same";
  if ((i >> 24) == 0 || (i >> 24) == 127 || (i >> 24) >= 224) return "err_ip_unusable";
  return nullptr;
}
int    staRssi()      { return staConnected() ? WiFi.RSSI() : 0; }

void startScan() {
  if (scanRunning()) return;
  WiFi.scanDelete();               // free the previous results
  WiFi.scanNetworks(true, false);  // async = true, show hidden = false
  Serial.println("[WIFI] Scan started");
}

String scanResultsJson() {
  JsonDocument doc;
  const int16_t n = WiFi.scanComplete();

  if (n == WIFI_SCAN_RUNNING) {
    doc["status"] = "scanning";
  } else if (n < 0) {
    doc["status"] = "idle";        // no scan started yet (or it failed)
  } else {
    doc["status"] = "done";
    JsonArray list = doc["networks"].to<JsonArray>();
    for (int16_t i = 0; i < n; i++) {
      const String ssid = WiFi.SSID(i);
      if (ssid.isEmpty()) continue;

      // Several access points can share one SSID: keep the strongest
      bool duplicate = false;
      for (JsonObject net : list) {
        if (ssid == net["ssid"].as<const char*>()) {
          if (WiFi.RSSI(i) > net["rssi"].as<int>()) net["rssi"] = WiFi.RSSI(i);
          duplicate = true;
          break;
        }
      }
      if (duplicate) continue;

      JsonObject net = list.add<JsonObject>();
      net["ssid"]   = ssid;
      net["rssi"]   = WiFi.RSSI(i);
      net["secure"] = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
    }
  }

  String out;
  serializeJson(doc, out);
  return out;
}

}  // namespace WifiMgr
