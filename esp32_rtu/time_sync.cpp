/**
 * time_sync.cpp
 * ------------------------------------------------------------------
 * Parsing of the server time message and setting of the device clock.
 */
#include "time_sync.h"
#include "config.h"

#include <ArduinoJson.h>
#include <sys/time.h>
#include <time.h>

namespace {
  bool     synced          = false;
  bool     messageReceived = false;
  uint32_t lastMessageMs   = 0;
  int64_t  lastDiffMs      = 0;

  // Accept only plausible dates (protects against garbage messages)
  const int64_t MIN_EPOCH_MS = 1577836800000LL;   // 2020-01-01
  const int64_t MAX_EPOCH_MS = 4102444800000LL;   // 2100-01-01

  /** Days since 1970-01-01 for a calendar date (proleptic Gregorian). */
  int64_t daysFromCivil(int y, int m, int d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const int yoe = y - era * 400;
    const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (int64_t)era * 146097 + doe - 719468;
  }

  /** Read exactly two digits. */
  bool twoDigits(const char*& p, int& out) {
    if (!isdigit((unsigned char)p[0]) || !isdigit((unsigned char)p[1])) return false;
    out = (p[0] - '0') * 10 + (p[1] - '0');
    p += 2;
    return true;
  }

  /** Case-insensitive check for a zone label at p (e.g. "PHT"). */
  bool zoneLabel(const char*& p, const char* label) {
    const size_t n = strlen(label);
    if (strncasecmp(p, label, n) != 0 || isalpha((unsigned char)p[n])) return false;
    p += n;
    return true;
  }

  /**
   * Parse "YYYY-MM-DD[T ]HH:MM:SS[.fff][zone]" into epoch ms.
   * zone: Z | +HH:MM | +HHMM | +HH | PHT | PST | none (= local time, PHT)
   */
  bool parseIso8601(const char* s, int64_t& epochMs) {
    int Y, M, D, h, m, sec, consumed = 0;
    if (sscanf(s, "%4d-%2d-%2d%*1[T ]%2d:%2d:%2d%n", &Y, &M, &D, &h, &m, &sec, &consumed) != 6 ||
        consumed == 0) {
      return false;
    }
    if (M < 1 || M > 12 || D < 1 || D > 31 || h > 23 || m > 59 || sec > 60) return false;

    const char* p = s + consumed;

    // Optional fraction of a second (keep milliseconds)
    int ms = 0;
    if (*p == '.') {
      p++;
      int digits = 0;
      while (isdigit((unsigned char)*p)) {
        if (digits < 3) { ms = ms * 10 + (*p - '0'); digits++; }
        p++;
      }
      while (digits++ < 3) ms *= 10;
    }

    // Optional zone. No zone = the local time zone (PHT, UTC+8), which is
    // what the server sends.
    int offsetMin = LOCAL_UTC_OFFSET_MIN;
    while (*p == ' ') p++;
    if (zoneLabel(p, "PHT") || zoneLabel(p, "PST")) {
      offsetMin = 480;                       // Philippine Standard Time
    } else if (zoneLabel(p, "UTC") || zoneLabel(p, "GMT")) {
      offsetMin = 0;
    } else if (*p == 'Z' || *p == 'z') {
      offsetMin = 0;
      p++;
    } else if (*p == '+' || *p == '-') {
      const int sign = (*p == '-') ? -1 : 1;
      p++;
      int oh = 0, om = 0;
      if (!twoDigits(p, oh)) return false;
      if (*p == ':') p++;
      if (isdigit((unsigned char)*p) && !twoDigits(p, om)) return false;
      offsetMin = sign * (oh * 60 + om);
    }
    while (*p == ' ') p++;
    if (*p != '\0') return false;   // unexpected trailing text

    const int64_t secs = daysFromCivil(Y, M, D) * 86400LL + h * 3600LL + m * 60LL + sec
                         - offsetMin * 60LL;
    epochMs = secs * 1000LL + ms;
    return true;
  }

  /** Parse a number: seconds if it looks like seconds, otherwise milliseconds. */
  bool numberToEpochMs(double value, int64_t& epochMs) {
    if (value <= 0) return false;
    epochMs = (value < 1e11) ? (int64_t)(value * 1000.0) : (int64_t)value;
    return true;
  }

  /** True if the text is a plain (possibly decimal) number. */
  bool isNumeric(const String& s) {
    if (s.isEmpty()) return false;
    bool dot = false;
    for (size_t i = 0; i < s.length(); i++) {
      if (s[i] == '.' && !dot) { dot = true; continue; }
      if (!isdigit((unsigned char)s[i])) return false;
    }
    return true;
  }

  /** Any supported text form -> epoch ms. */
  bool parseText(const String& text, int64_t& epochMs) {
    if (isNumeric(text)) return numberToEpochMs(atof(text.c_str()), epochMs);
    return parseIso8601(text.c_str(), epochMs);
  }

  /** JSON object form: look for a known field name. */
  bool parseJson(const String& text, int64_t& epochMs) {
    JsonDocument doc;
    if (deserializeJson(doc, text) != DeserializationError::Ok) return false;

    const char* FIELDS[] = {"time", "timestamp", "epoch", "datetime", "ts",
                            "unix", "serverTime", "server_time"};
    for (const char* field : FIELDS) {
      JsonVariant v = doc[field];
      if (v.isNull()) continue;
      if (v.is<double>())      return numberToEpochMs(v.as<double>(), epochMs);
      if (v.is<const char*>()) return parseText(String(v.as<const char*>()), epochMs);
    }
    return false;
  }

  /** Format epoch ms as local ISO 8601, e.g. "2026-12-06T16:30:00+08:00". */
  String isoLocalFrom(int64_t epochMs) {
    // Shift to local time, then format the shifted value as if it were UTC
    const time_t t = (time_t)(epochMs / 1000 + LOCAL_UTC_OFFSET_MIN * 60);
    struct tm tmLocal;
    gmtime_r(&t, &tmLocal);
    char buf[20];
    strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S", &tmLocal);

    const int off = abs(LOCAL_UTC_OFFSET_MIN);
    char zone[8];
    snprintf(zone, sizeof(zone), "%c%02d:%02d",
             LOCAL_UTC_OFFSET_MIN < 0 ? '-' : '+', off / 60, off % 60);
    return String(buf) + zone;
  }

  void setDeviceClock(int64_t epochMs) {
    struct timeval tv;
    tv.tv_sec  = (time_t)(epochMs / 1000);
    tv.tv_usec = (suseconds_t)((epochMs % 1000) * 1000);
    settimeofday(&tv, nullptr);
  }
}

namespace TimeSync {

int64_t nowMs() {
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  return (int64_t)tv.tv_sec * 1000LL + tv.tv_usec / 1000;
}

void handleMessage(const uint8_t* payload, unsigned int length) {
  String text;
  text.reserve(length);
  for (unsigned int i = 0; i < length; i++) text += (char)payload[i];
  text.trim();
  // Accept a quoted string too, e.g. "2026-12-06T08:30:00Z" sent as JSON text
  if (text.length() >= 2 && text[0] == '"' && text[text.length() - 1] == '"') {
    text = text.substring(1, text.length() - 1);
  }

  int64_t serverMs = 0;
  const bool ok = text.startsWith("{") ? parseJson(text, serverMs) : parseText(text, serverMs);
  if (!ok || serverMs < MIN_EPOCH_MS || serverMs > MAX_EPOCH_MS) {
    Serial.printf("[TIME] Ignored unrecognised time message: '%s'\n", text.c_str());
    return;
  }

  messageReceived = true;
  lastMessageMs   = millis();
  lastDiffMs      = serverMs - nowMs();

  // Only correct the clock when it is off by more than the threshold
  if (!synced || llabs(lastDiffMs) > TIME_SYNC_THRESHOLD_MS) {
    setDeviceClock(serverMs);
    Serial.printf("[TIME] Clock %s (difference was %lld ms) -> %s\n",
                  synced ? "corrected" : "set", (long long)lastDiffMs, isoLocalFrom(serverMs).c_str());
    synced = true;
  } else {
    Serial.printf("[TIME] In sync (difference %lld ms)\n", (long long)lastDiffMs);
  }
}

bool isSynced() { return synced; }

String isoLocal() { return synced ? isoLocalFrom(nowMs()) : String(""); }

int32_t secondsSinceLastMessage() {
  return messageReceived ? (int32_t)((millis() - lastMessageMs) / 1000) : -1;
}

int64_t lastDifferenceMs() { return lastDiffMs; }

}  // namespace TimeSync
