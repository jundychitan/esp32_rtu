/**
 * auth.cpp
 * ------------------------------------------------------------------
 * Password check, session tokens and login lockout.
 */
#include "auth.h"
#include "config.h"

#if __has_include(<esp_random.h>)
  #include <esp_random.h>   // ESP32 core 3.x
#else
  #include <esp_system.h>   // ESP32 core 2.x
#endif

namespace {
  struct Session {
    String   token;        // empty = free slot
    uint32_t lastUsedMs;
  };

  Session  sessions[MAX_SESSIONS];
  uint8_t  failedLogins   = 0;
  uint32_t lockoutUntilMs = 0;
  bool     lockedOut      = false;

  /** 32 hex characters from the hardware random number generator. */
  String newToken() {
    String token;
    for (int i = 0; i < 4; i++) {
      char part[9];
      snprintf(part, sizeof(part), "%08lx", (unsigned long)esp_random());
      token += part;
    }
    return token;
  }

  /**
   * Compare two strings in constant time, so the response time does not
   * reveal how many leading characters of a guess were right.
   */
  bool safeEquals(const String& a, const String& b) {
    uint8_t diff = a.length() != b.length();
    const size_t n = max(a.length(), b.length());
    for (size_t i = 0; i < n; i++) {
      const char ca = i < a.length() ? a[i] : 0;
      const char cb = i < b.length() ? b[i] : 0;
      diff |= ca ^ cb;
    }
    return diff == 0;
  }

  bool expired(const Session& s) {
    return s.token.isEmpty() || millis() - s.lastUsedMs > SESSION_TIMEOUT_MS;
  }

  void updateLockout() {
    if (lockedOut && (int32_t)(millis() - lockoutUntilMs) >= 0) {
      lockedOut    = false;
      failedLogins = 0;
    }
  }
}

namespace Auth {

bool checkPassword(const String& password) {
  return safeEquals(password, config.adminPassword);
}

LoginResult login(const String& password, String& tokenOut) {
  updateLockout();
  if (lockedOut) return LoginResult::LockedOut;

  if (!checkPassword(password)) {
    if (++failedLogins >= MAX_FAILED_LOGINS) {
      lockedOut      = true;
      lockoutUntilMs = millis() + LOCKOUT_MS;
      Serial.println("[AUTH] Too many failed logins - locked for 60 s");
      return LoginResult::LockedOut;
    }
    Serial.printf("[AUTH] Wrong password (%u/%u)\n", failedLogins, MAX_FAILED_LOGINS);
    return LoginResult::WrongPassword;
  }

  failedLogins = 0;

  // Use a free/expired slot, otherwise replace the least recently used one
  Session* slot = &sessions[0];
  for (Session& s : sessions) {
    if (expired(s)) { slot = &s; break; }
    if (s.lastUsedMs < slot->lastUsedMs) slot = &s;
  }
  slot->token      = newToken();
  slot->lastUsedMs = millis();
  tokenOut = slot->token;

  Serial.println("[AUTH] Login OK");
  return LoginResult::Ok;
}

bool isValidSession(const String& token) {
  if (token.isEmpty()) return false;
  for (Session& s : sessions) {
    if (!expired(s) && safeEquals(s.token, token)) {
      s.lastUsedMs = millis();   // sliding expiry
      return true;
    }
  }
  return false;
}

void logout(const String& token) {
  for (Session& s : sessions) {
    if (!s.token.isEmpty() && safeEquals(s.token, token)) s.token = "";
  }
}

void logoutOthers(const String& keepToken) {
  for (Session& s : sessions) {
    if (!s.token.isEmpty() && !safeEquals(s.token, keepToken)) s.token = "";
  }
}

uint32_t lockoutRemainingSec() {
  updateLockout();
  return lockedOut ? (lockoutUntilMs - millis()) / 1000 + 1 : 0;
}

}  // namespace Auth
