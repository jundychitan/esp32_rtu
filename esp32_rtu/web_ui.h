/**
 * web_ui.h
 * ------------------------------------------------------------------
 * HTTP server with three pages:
 *   /          Live temperature & humidity readings + status
 *   /device    Device configuration (AP, Wi-Fi station, MQTT, system)
 *   /settings  Main program settings (limits and read interval)
 *
 * JSON endpoints used by the pages:
 *   GET /api/data   latest reading + connection status
 *   GET /api/scan   Wi-Fi scan results (?start=1 starts a new scan)
 */
#pragma once

namespace WebUi {
  /** Register routes and start the server on port 80. */
  void begin();

  /** Call from loop(): handles HTTP clients and deferred restarts. */
  void loop();

  /**
   * Set by the web UI when new settings were saved that the main program
   * should apply immediately (e.g. a new read interval). Reading it clears it.
   */
  bool takeSettingsChanged();
}
