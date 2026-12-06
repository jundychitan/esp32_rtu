/**
 * mqtt_manager.h
 * ------------------------------------------------------------------
 * MQTT client (PubSubClient) with automatic, non-blocking reconnection.
 *
 * Topics (base topic is configurable on the Device page):
 *   <base>/data    sensor readings in JSON (published every read interval)
 *   <base>/status  "online" / "offline" (retained, offline = Last Will)
 *
 * Subscribed:
 *   server_data/timeSync   server time broadcast, see time_sync.h
 */
#pragma once

#include <Arduino.h>

namespace MqttMgr {
  /** Configure the client from `config`. */
  void begin();

  /** Call from loop(): keeps the connection alive and reconnects. */
  void loop();

  /** Apply changed MQTT settings (drops the current connection). */
  void reconfigure();

  /** Publish a JSON payload to <base>/data. Returns true on success. */
  bool publishData(const String& payload);

  bool   connected();

  /** Human-readable connection state for the web UI. */
  String stateText();
}
