/**
 * sensor_aht25.cpp
 * ------------------------------------------------------------------
 * AHT25 sensor handling.
 */
#include "sensor_aht25.h"
#include "config.h"

#include <Wire.h>
#include <Adafruit_AHTX0.h>

namespace {
  Adafruit_AHTX0 aht;
  bool           present = false;
  SensorReading  lastReading;
}

namespace Sensor {

bool begin() {
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
  present = aht.begin(&Wire);
  Serial.printf("[SENSOR] AHT25 %s\n", present ? "detected" : "NOT found - check wiring");
  return present;
}

bool read() {
  // The sensor may have been connected after boot: try again
  if (!present) {
    present = aht.begin(&Wire);
    if (!present) {
      lastReading.valid = false;
      Serial.println("[SENSOR] Read skipped: sensor not present");
      return false;
    }
  }

  sensors_event_t humidityEvent, tempEvent;
  if (!aht.getEvent(&humidityEvent, &tempEvent) ||
      isnan(tempEvent.temperature) || isnan(humidityEvent.relative_humidity)) {
    lastReading.valid = false;
    present = false;  // force re-initialisation on the next read
    Serial.println("[SENSOR] Read failed");
    return false;
  }

  lastReading.temperature = tempEvent.temperature;
  lastReading.humidity    = humidityEvent.relative_humidity;
  lastReading.valid       = true;
  lastReading.timestampMs = millis();

  Serial.printf("[SENSOR] T=%.2f C  RH=%.2f %%\n",
                lastReading.temperature, lastReading.humidity);
  return true;
}

const SensorReading& latest() { return lastReading; }

bool isPresent() { return present; }

}  // namespace Sensor
