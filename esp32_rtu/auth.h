/**
 * auth.h
 * ------------------------------------------------------------------
 * Admin password and login sessions for the protected web pages
 * (Device Configuration and Program Settings).
 *
 *  - The admin password is stored in NVS (config.adminPassword) and can
 *    be changed on the Device Configuration page. Default: "123456".
 *  - A successful login creates a random session token that the browser
 *    keeps in a cookie. Sessions expire after SESSION_TIMEOUT_MS without
 *    activity. Up to MAX_SESSIONS browsers can be logged in at once.
 *  - After MAX_FAILED_LOGINS wrong passwords in a row, logins are blocked
 *    for LOCKOUT_MS to slow down password guessing.
 */
#pragma once

#include <Arduino.h>

#define MAX_SESSIONS          4
#define SESSION_TIMEOUT_MS    (30UL * 60UL * 1000UL)   // 30 minutes idle
#define MAX_FAILED_LOGINS     5
#define LOCKOUT_MS            (60UL * 1000UL)          // 1 minute

namespace Auth {
  enum class LoginResult { Ok, WrongPassword, LockedOut };

  /**
   * Check a login attempt. On success, `tokenOut` receives a new session
   * token to store in the browser's cookie.
   */
  LoginResult login(const String& password, String& tokenOut);

  /** True if `token` belongs to a live session (and refreshes its timer). */
  bool isValidSession(const String& token);

  /** End one session (log out). */
  void logout(const String& token);

  /** End every session except `keepToken` (used after a password change). */
  void logoutOthers(const String& keepToken);

  /** True if `password` equals the current admin password. */
  bool checkPassword(const String& password);

  /** Seconds left in a login lockout (0 = not locked). */
  uint32_t lockoutRemainingSec();
}
