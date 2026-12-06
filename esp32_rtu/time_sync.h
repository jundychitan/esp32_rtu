/**
 * time_sync.h
 * ------------------------------------------------------------------
 * Keeps the device clock in step with the time the MQTT server
 * broadcasts on TIME_SYNC_TOPIC ("server_data/timeSync").
 *
 * Whenever a time message arrives, it is compared with the device clock.
 * If the clock has never been set, or differs by more than
 * TIME_SYNC_THRESHOLD_MS (5 s), the device clock is set to the server time.
 *
 * The device clock counts UTC internally; it is shown and reported in the
 * local time zone, Philippine Standard Time (PST/PHT, UTC+8, see config.h).
 *
 * Accepted message formats:
 *   1765010000                      Unix time in seconds
 *   1765010000123                   Unix time in milliseconds
 *   2026-12-06 16:30:00             no zone given -> local time (PHT, UTC+8)
 *   2026-12-06T16:30:00 PHT         PHT or PST label -> UTC+8
 *   2026-12-06T16:30:00.250+08:00   ISO 8601 with UTC offset
 *   2026-12-06T08:30:00Z            ISO 8601, UTC (also "UTC" / "GMT" label)
 *   {"time": <any of the above>}    JSON; the field may also be named
 *                                   timestamp, epoch, datetime, ts, unix,
 *                                   serverTime or server_time
 */
#pragma once

#include <Arduino.h>

#define TIME_SYNC_TOPIC         "server_data/timeSync"
#define TIME_SYNC_THRESHOLD_MS  5000

namespace TimeSync {
  /** Handle a message received on TIME_SYNC_TOPIC. */
  void handleMessage(const uint8_t* payload, unsigned int length);

  /** True once the clock has been set from the server at least once. */
  bool isSynced();

  /** Current device time in milliseconds since 1970-01-01 UTC. */
  int64_t nowMs();

  /** Current device time as local ISO 8601, e.g. "2026-12-06T16:30:00+08:00" ("" if not synced). */
  String isoLocal();

  /** Seconds since the last time message was received (-1 = never). */
  int32_t secondsSinceLastMessage();

  /** Difference found at the last message: server minus device, in ms. */
  int64_t lastDifferenceMs();
}
