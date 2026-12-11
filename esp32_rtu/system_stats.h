/**
 * system_stats.h
 * ------------------------------------------------------------------
 * CPU and memory usage for the Status table on the Monitor page.
 *
 * CPU load:
 *   The Arduino ESP32 core does not enable FreeRTOS run-time statistics,
 *   so the load is measured on the main program itself: the share of time
 *   loop() spends working (web server, Wi-Fi/MQTT handling, sensor reads)
 *   rather than waiting, averaged over 1 second. This is the load on the
 *   core that runs the sketch (core 1). The Wi-Fi stack runs on core 0
 *   and is not included.
 *
 * Memory:
 *   RAM (heap) total / free / lowest free since boot / largest free block,
 *   and the flash space used by the program.
 */
#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

namespace SystemStats {
  /** Call once from setup() (reads the program size, which is slow-ish). */
  void begin();

  /** Call at the very start of loop(). */
  void loopStart();

  /** Call at the end of loop(), before delay()/yield. */
  void loopEnd();

  /** Main program CPU load in percent, averaged over the last second. */
  float cpuLoadPercent();

  /** Add all figures to a JSON object (used by /api/data). */
  void fill(JsonObject obj);
}
