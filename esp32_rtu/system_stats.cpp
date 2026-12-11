/**
 * system_stats.cpp
 * ------------------------------------------------------------------
 * CPU load measurement and memory figures.
 */
#include "system_stats.h"

namespace {
  const uint32_t WINDOW_US = 1000000;   // average the load over 1 second

  uint32_t loopStartUs   = 0;
  uint32_t windowStartUs = 0;
  uint32_t busyUs        = 0;
  float    loadPercent   = 0;

  // Program (flash) size, read once at start-up
  uint32_t sketchSize  = 0;
  uint32_t sketchSpace = 0;
}

namespace SystemStats {

void begin() {
  sketchSize    = ESP.getSketchSize();
  sketchSpace   = ESP.getFreeSketchSpace();   // size of the program partition
  windowStartUs = micros();
}

void loopStart() { loopStartUs = micros(); }

void loopEnd() {
  const uint32_t now = micros();
  busyUs += now - loopStartUs;

  // Close the 1-second window and compute the load
  const uint32_t windowUs = now - windowStartUs;
  if (windowUs >= WINDOW_US) {
    loadPercent   = min(100.0f, 100.0f * busyUs / windowUs);
    busyUs        = 0;
    windowStartUs = now;
  }
}

float cpuLoadPercent() { return loadPercent; }

void fill(JsonObject obj) {
  obj["cpu_load"]       = serialized(String(loadPercent, 1));  // % of core 1
  obj["cpu_mhz"]        = ESP.getCpuFreqMHz();
  obj["cpu_cores"]      = ESP.getChipCores();
  obj["chip"]           = ESP.getChipModel();

  obj["heap_total"]     = ESP.getHeapSize();      // bytes of RAM for data
  obj["heap_free"]      = ESP.getFreeHeap();
  obj["heap_min_free"]  = ESP.getMinFreeHeap();   // lowest since boot
  obj["heap_max_block"] = ESP.getMaxAllocHeap();  // largest single free block

  obj["sketch_size"]    = sketchSize;             // program in flash
  obj["sketch_space"]   = sketchSpace;
}

}  // namespace SystemStats
