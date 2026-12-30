/**
 * sensor_aht25.h
 * ------------------------------------------------------------------
 * Thin wrapper around the Adafruit AHTX0 driver for the AHT25
 * temperature / humidity sensor (I2C address 0x38, AHT20-compatible).
 */
#pragma once

#include <Arduino.h>

/** One temperature / humidity measurement. */
struct SensorReading {
  float    temperature = NAN;  // °C
  float    humidity    = NAN;  // %RH
  bool     valid       = false;
  uint32_t timestampMs = 0;    // millis() when taken
};

namespace Sensor {
  /**
   * Initialise I2C on the selected pins (ConfigStore::i2cSdaPin() /
   * i2cSclPin()) and the sensor. Returns true if the sensor answered.
   */
  bool begin();

  /**
   * Take a measurement and store it as the latest reading.
   * If the sensor is missing, it tries to re-initialise it first.
   * @return true on success
   */
  bool read();

  /** The most recent reading (check `.valid`). */
  const SensorReading& latest();

  /** True if the sensor was detected (always true when simulating). */
  bool isPresent();

  /** True if readings are generated in software (SIMULATE_SENSOR = 1). */
  bool isSimulated();
}
