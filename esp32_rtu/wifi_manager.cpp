/**
 * wifi_manager.cpp
 * ------------------------------------------------------------------
 * Wi-Fi AP + Station management.
 */
#include "wifi_manager.h"
#include "config.h"

#include <WiFi.h>
#include <ArduinoJson.h>

namespace {
  uint32_t lastStaAttemptMs   = 0;
  bool     reconnectRequested = false;
  uint32_t reconnectAtMs      = 0;
  bool     wasConnected       = false;

  /** Start the soft-AP with the configured credentials. */
  void startAccessPoint() {
    bool ok = WiFi.softAP(config.apSsid.c_str(), config.apPassword.c_str());
    if (!ok) {
      // Invalid stored password (e.g. too short): fall back to the default
      Serial.println("[WIFI] softAP failed with stored credentials, using defaults");
      config.apPassword = DEFAULT_AP_PASSWORD;
      ok = WiFi.softAP(config.apSsid.c_str(), config.apPassword.c_str());
    }
    Serial.printf("[WIFI] AP '%s' %s, IP %s\n", config.apSsid.c_str(),
                  ok ? "started" : "FAILED", WiFi.softAPIP().toString().c_str());
  }

  /** Begin connecting to the stored station network (non-blocking). */
  void beginStation() {
    if (config.staSsid.isEmpty()) return;
    Serial.printf("[WIFI] Connecting to '%s'...\n", config.staSsid.c_str());
    WiFi.disconnect(false, false);  // drop any old STA link, keep the AP running
    WiFi.begin(config.staSsid.c_str(), config.staPassword.c_str());
    lastStaAttemptMs = millis();
  }

  bool scanRunning() { return WiFi.scanComplete() == WIFI_SCAN_RUNNING; }
}

namespace WifiMgr {

void begin() {
  WiFi.persistent(false);       // credentials are stored by ConfigStore, not the SDK
  WiFi.mode(WIFI_AP_STA);
  WiFi.setAutoReconnect(true);

  startAccessPoint();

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
      Serial.printf("[WIFI] Connected, IP %s\n", WiFi.localIP().toString().c_str());
    } else {
      Serial.println("[WIFI] Station link lost");
    }
  }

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
String apIp()         { return WiFi.softAPIP().toString(); }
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
