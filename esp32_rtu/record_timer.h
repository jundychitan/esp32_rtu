/**
 * record_timer.h
 * ------------------------------------------------------------------
 * Decides which readings the server should SAVE to its database.
 *
 * Every reading is published over MQTT (for live display). Once per
 * "record interval" (Program Settings, in minutes) a reading is taken and
 * marked with "record": true; the server saves those to the database and
 * only displays the others ("record": false).
 *
 * Timing:
 *  - Clock set (see time_sync.h): records fall exactly on the minute of
 *    the local clock, counted from midnight PHT. A 5-minute interval
 *    records at 16:00:00, 16:05:00, 16:10:00 ...
 *  - Clock not set: records every <interval> minutes counted from
 *    power-up (the first reading after boot is recorded).
 *  - If the sensor fails at record time, the next good reading is
 *    recorded instead.
 */
#pragma once

#include <Arduino.h>

namespace RecordTimer {
  /**
   * Call from loop(). Returns true once at the start of each record
   * period; the caller should then take a reading right away.
   */
  bool pollDue();

  /**
   * Call once per reading. Returns true if a record is pending and this
   * reading is valid; the pending record is then cleared.
   */
  bool takeRecord(bool readingValid);

  /** Seconds until the next record time (0 = a record is pending). */
  uint32_t secondsUntilNext();
}
