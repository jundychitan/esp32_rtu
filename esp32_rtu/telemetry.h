/**
 * telemetry.h
 * ------------------------------------------------------------------
 * Builds the JSON document describing the latest reading. The same
 * JSON is published over MQTT and used by the web page.
 *
 * Example:
 * {
 *   "mac": "A4:CF:12:34:56:78",     // unique sensor identity (factory MAC)
 *   "device": "A4CF12345678",       // same MAC without separators
 *   "hostname": "rtu-345678",       // Device ID, http://rtu-345678.local
 *   "ip": "192.168.1.50",           // station IP (null if not connected)
 *   "name": "Freezer 1",            // sensor name, set on the Settings page
 *   "location": "Server room 2",    // set on the Settings page
 *   "time": "2026-12-06T16:30:00+08:00", // device time, PHT (null until synced)
 *   "simulated": true,              // only present when SIMULATE_SENSOR = 1
 *   "temperature": 24.31,
 *   "humidity": 51.20,
 *   "temperature_status": "OK",     // "LOW" | "HIGH" | "OK"
 *   "humidity_status": "OK",
 *   "limits": {
 *     "temperature": {"low": 10, "high": 35},
 *     "humidity":    {"low": 20, "high": 80}
 *   },
 *   "interval_s": 10,
 *   "record_interval_min": 5,
 *   "record": true,                 // MQTT only: true = save to database
 *   "rssi": -61,
 *   "ap": false,                    // Access Point on (true) or switched off
 *   "uptime_s": 1234
 * }
 */
#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

namespace Telemetry {
  /** Fill `doc` with the latest reading, alarm states and limits. */
  void fill(JsonDocument& doc);

  /** The same data serialised to a String. */
  String toJson();
}
