/**
 * record_timer.cpp
 * ------------------------------------------------------------------
 * Record interval scheduling.
 */
#include "record_timer.h"
#include "config.h"
#include "time_sync.h"

namespace {
  const int64_t MS_PER_DAY = 86400000LL;

  bool     pending        = false;  // a record is waiting for a good reading
  bool     started        = false;  // at least one record period has started
  uint32_t periodStartMs  = 0;      // millis() when the current period started
  int64_t  lastSlot       = -1;     // clock-aligned period of the last record

  int64_t intervalMs() { return (int64_t)config.recordIntervalMin * 60000LL; }

  /** Local wall-clock time in ms (PHT). */
  int64_t localNowMs() { return TimeSync::nowMs() + LOCAL_UTC_OFFSET_MIN * 60000LL; }

  /**
   * Number of the clock-aligned record period we are in now. Periods are
   * counted from local midnight, so they start on whole minutes and line
   * up the same way every day, whatever the interval.
   */
  int64_t currentSlot() {
    const int64_t local = localNowMs();
    const int64_t day   = local / MS_PER_DAY;
    const int64_t inDay = (local % MS_PER_DAY) / intervalMs();
    return day * 10000 + inDay;   // at most 1440 periods per day
  }

  /** Start a new record period. */
  void startPeriod() {
    pending       = true;
    started       = true;
    periodStartMs = millis();
  }
}

namespace RecordTimer {

bool pollDue() {
  if (TimeSync::isSynced()) {
    const int64_t slot = currentSlot();
    if (slot == lastSlot) return false;

    if (lastSlot < 0 && started &&
        (int64_t)(millis() - periodStartMs) < intervalMs()) {
      // The clock was just set and a record was made recently: carry on
      // from the next clock-aligned time without an extra record.
      lastSlot = slot;
      return false;
    }
    lastSlot = slot;
    startPeriod();
    return true;
  }

  // Clock not set: every <interval> since power-up
  if (!started || (int64_t)(millis() - periodStartMs) >= intervalMs()) {
    startPeriod();
    return true;
  }
  return false;
}

bool takeRecord(bool readingValid) {
  if (!pending || !readingValid) return false;
  pending = false;
  return true;
}

uint32_t secondsUntilNext() {
  if (pending || !started) return 0;

  int64_t remainingMs;
  if (TimeSync::isSynced() && lastSlot >= 0) {
    // Next period start, but never past midnight (a new day restarts at 00:00)
    const int64_t local     = localNowMs();
    const int64_t dayStart  = local - local % MS_PER_DAY;
    int64_t next = dayStart + ((local - dayStart) / intervalMs() + 1) * intervalMs();
    if (next > dayStart + MS_PER_DAY) next = dayStart + MS_PER_DAY;
    remainingMs = next - local;
  } else {
    remainingMs = intervalMs() - (int64_t)(millis() - periodStartMs);
  }
  return remainingMs > 0 ? (uint32_t)((remainingMs + 999) / 1000) : 0;
}

}  // namespace RecordTimer
