/**
 * record_timer.h
 * ------------------------------------------------------------------
 * Decides which readings the server should SAVE to its database.
 *
 * Every reading is published over MQTT (for live display). Once per
 * "record interval" (Program Settings, in minutes) a reading is marked
 * with "record": true; the server saves those to the database and only
 * displays the others ("record": false).
 *
 * Timing:
 *  - Clock synced (see time_sync.h): records line up with the local clock,
 *    e.g. a 5-minute interval records the first reading at or after
 *    16:00, 16:05, 16:10 ... PHT.
 *  - Clock not synced yet: records every <interval> minutes counted from
 *    the first reading after power-up.
 *  - A failed sensor reading is never marked for recording; the record
 *    moves to the next good reading.
 */
#pragma once

#include <Arduino.h>

namespace RecordTimer {
  /**
   * Call once per reading. Returns true if this reading should be recorded
   * (and starts the next record period).
   */
  bool takeIfDue(bool readingValid);

  /** Seconds until the next record is due (0 = due with the next reading). */
  uint32_t secondsUntilNext();
}
