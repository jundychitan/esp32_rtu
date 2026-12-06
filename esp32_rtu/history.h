/**
 * history.h
 * ------------------------------------------------------------------
 * In-memory ring buffer of recent readings for the trend charts on
 * the Monitor page. The history is kept in RAM only, so it starts
 * empty after every restart.
 *
 * With the default 10 s read interval, HISTORY_SIZE = 360 covers the
 * last hour. Each entry uses 8 bytes, so 360 entries need about 3 KB.
 */
#pragma once

#include <Arduino.h>
#include "sensor_aht25.h"

#define HISTORY_SIZE  360

namespace History {
  /** Append a reading. Failed readings are stored as gaps in the chart. */
  void add(const SensorReading& reading);

  /**
   * The stored readings, oldest first, as JSON:
   *   {"now":1234,"points":[[t,temp,hum],...]}
   * `now` and `t` are device uptime in seconds; temp/hum are null for
   * failed readings.
   */
  String toJson();
}
