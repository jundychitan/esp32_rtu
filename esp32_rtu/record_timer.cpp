/**
 * record_timer.cpp
 * ------------------------------------------------------------------
 * Record interval scheduling.
 */
#include "record_timer.h"
#include "config.h"
#include "time_sync.h"

namespace {
  bool     everRecorded   = false;
  uint32_t lastRecordMs   = 0;    // millis() of the last record
  int64_t  lastSlot       = -1;   // clock-aligned period of the last record

  int64_t intervalMs() { return (int64_t)config.recordIntervalMin * 60000LL; }

  /** Local wall-clock time in ms (PHT), used to align records to the clock. */
  int64_t localNowMs() { return TimeSync::nowMs() + LOCAL_UTC_OFFSET_MIN * 60000LL; }

  /** Number of the clock-aligned record period we are in now. */
  int64_t currentSlot() { return localNowMs() / intervalMs(); }
}

namespace RecordTimer {

bool takeIfDue(bool readingValid) {
  if (!readingValid) return false;   // never record a failed reading
  bool due;

  if (TimeSync::isSynced()) {
    const int64_t slot = currentSlot();
    if (lastSlot < 0 && everRecorded &&
        (int64_t)(millis() - lastRecordMs) < intervalMs()) {
      // Clock was just synced and we recorded recently: continue from here
      // without an extra record.
      lastSlot = slot;
      due = false;
    } else {
      due = (slot != lastSlot);
    }
    if (due) lastSlot = slot;
  } else {
    due = !everRecorded || (int64_t)(millis() - lastRecordMs) >= intervalMs();
  }

  if (due) {
    everRecorded = true;
    lastRecordMs = millis();
  }
  return due;
}

uint32_t secondsUntilNext() {
  int64_t remainingMs;
  if (TimeSync::isSynced() && lastSlot >= 0) {
    remainingMs = (lastSlot + 1) * intervalMs() - localNowMs();
  } else if (everRecorded) {
    remainingMs = intervalMs() - (int64_t)(millis() - lastRecordMs);
  } else {
    remainingMs = 0;
  }
  return remainingMs > 0 ? (uint32_t)((remainingMs + 999) / 1000) : 0;
}

}  // namespace RecordTimer
