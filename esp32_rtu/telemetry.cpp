/**
 * telemetry.cpp
 * ------------------------------------------------------------------
 * JSON payload construction.
 */
#include "telemetry.h"
#include "config.h"
#include "sensor_aht25.h"
#include "wifi_manager.h"
#include "time_sync.h"

namespace Telemetry {

void fill(JsonDocument& doc) {
  const SensorReading& r = Sensor::latest();

  // Sensor identity for the backend (enrollment / lookup). The MAC is the
  // factory-programmed, unique address of the chip and never changes.
  doc["mac"]      = ConfigStore::macAddress();
  doc["device"]   = ConfigStore::macId();
  doc["hostname"] = config.deviceId;     // mDNS: http://<hostname>.local

  // IP address on the station network (null while not connected). This is
  // the address the backend can use to open the device's web page.
  const String ip = WifiMgr::staIp();
  if (ip.isEmpty()) doc["ip"] = nullptr;
  else              doc["ip"] = ip;
  doc["name"]     = config.sensorName;   // friendly name (Program Settings)
  doc["location"] = config.location;

  // Device local time (PHT) of this message; null until synced from the server
  if (TimeSync::isSynced()) doc["time"] = TimeSync::isoLocal();
  else                      doc["time"] = nullptr;

  // Mark generated test data so it cannot be mistaken for real readings
  if (Sensor::isSimulated()) doc["simulated"] = true;

  if (r.valid) {
    // serialized() keeps exactly two decimals in the JSON output
    doc["temperature"]        = serialized(String(r.temperature, 2));
    doc["humidity"]           = serialized(String(r.humidity, 2));
    doc["temperature_status"] = evaluateLimit(r.temperature, config.tempLow, config.tempHigh);
    doc["humidity_status"]    = evaluateLimit(r.humidity,    config.humLow,  config.humHigh);
  } else {
    doc["temperature"]        = nullptr;
    doc["humidity"]           = nullptr;
    doc["temperature_status"] = "SENSOR_ERROR";
    doc["humidity_status"]    = "SENSOR_ERROR";
  }

  JsonObject limits = doc["limits"].to<JsonObject>();
  limits["temperature"]["low"]  = config.tempLow;
  limits["temperature"]["high"] = config.tempHigh;
  limits["humidity"]["low"]     = config.humLow;
  limits["humidity"]["high"]    = config.humHigh;

  doc["interval_s"]          = config.readIntervalSec;
  doc["record_interval_min"] = config.recordIntervalMin;
  doc["rssi"]       = WifiMgr::staRssi();
  doc["ap"]         = WifiMgr::apIsActive();   // Access Point on/off
  doc["uptime_s"]   = millis() / 1000;
}

String toJson() {
  JsonDocument doc;
  fill(doc);
  String out;
  serializeJson(doc, out);
  return out;
}

}  // namespace Telemetry
