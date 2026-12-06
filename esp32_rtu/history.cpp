/**
 * history.cpp
 * ------------------------------------------------------------------
 * Fixed-size ring buffer of readings.
 */
#include "history.h"
#include "time_sync.h"

namespace {
  // Compact entry: values are stored in hundredths (24.31 °C -> 2431)
  struct Entry {
    uint32_t uptimeSec;
    int16_t  temp100;   // INT16_MIN marks a failed reading
    int16_t  hum100;
  };

  const int16_t NO_VALUE = INT16_MIN;

  Entry  buffer[HISTORY_SIZE];
  size_t head  = 0;   // next slot to write
  size_t count = 0;   // number of valid entries

  void appendValue(String& out, int16_t v100) {
    if (v100 == NO_VALUE) {
      out += F("null");
    } else {
      char buf[12];
      snprintf(buf, sizeof(buf), "%.2f", v100 / 100.0f);
      out += buf;
    }
  }
}

namespace History {

void add(const SensorReading& r) {
  Entry& e = buffer[head];
  e.uptimeSec = millis() / 1000;
  if (r.valid) {
    e.temp100 = (int16_t)constrain(lroundf(r.temperature * 100.0f), -32000L, 32000L);
    e.hum100  = (int16_t)constrain(lroundf(r.humidity    * 100.0f), 0L, 10000L);
  } else {
    e.temp100 = NO_VALUE;
    e.hum100  = NO_VALUE;
  }
  head = (head + 1) % HISTORY_SIZE;
  if (count < HISTORY_SIZE) count++;
}

String toJson() {
  String out;
  out.reserve(32 + count * 26);
  out += F("{\"now\":");
  out += String(millis() / 1000);
  if (TimeSync::isSynced()) {            // device clock, to label the time axis
    out += F(",\"now_ms\":");
    char buf[24];
    snprintf(buf, sizeof(buf), "%lld", (long long)TimeSync::nowMs());
    out += buf;
  }
  out += F(",\"points\":[");

  // Oldest entry first
  const size_t start = (head + HISTORY_SIZE - count) % HISTORY_SIZE;
  for (size_t i = 0; i < count; i++) {
    const Entry& e = buffer[(start + i) % HISTORY_SIZE];
    if (i) out += ',';
    out += '[';
    out += String(e.uptimeSec);
    out += ',';
    appendValue(out, e.temp100);
    out += ',';
    appendValue(out, e.hum100);
    out += ']';
  }
  out += F("]}");
  return out;
}

}  // namespace History
