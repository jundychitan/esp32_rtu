/**
 * sensor_aht25.cpp
 * ------------------------------------------------------------------
 * AHT25 sensor handling.
 *
 * With SIMULATE_SENSOR = 1 (see config.h) no sensor is accessed and
 * readings are generated in software instead.
 */
#include "sensor_aht25.h"
#include "config.h"

#if !SIMULATE_SENSOR
  #include <Wire.h>
  #include <Adafruit_AHTX0.h>
#endif

namespace {
  bool          present = false;
  SensorReading lastReading;

  /** Store a successful measurement and log it. */
  void storeReading(float temperature, float humidity) {
    lastReading.temperature = temperature;
    lastReading.humidity    = humidity;
    lastReading.valid       = true;
    lastReading.timestampMs = millis();
    Serial.printf("[SENSOR] T=%.2f C  RH=%.2f %%%s\n", temperature, humidity,
                  SIMULATE_SENSOR ? "  (simulated)" : "");
  }

#if SIMULATE_SENSOR
  // ---------------------------------------------------------------
  // Simulated sensor
  // ---------------------------------------------------------------
  // Temperature: 25 °C ± 12 °C over a 10-minute cycle -> crosses the
  //              default limits of 10 / 35 °C at the peaks.
  // Humidity   : 55 %  ± 30 %  over a 15-minute cycle -> crosses the
  //              default limits of 20 / 80 % at the peaks.
  // A little random noise is added to look like a real sensor.

  float noise(float amplitude) {
    // random() on the ESP32 uses the hardware random number generator
    return amplitude * (random(-1000, 1001) / 1000.0f);
  }

  bool readHardware(float& temperature, float& humidity) {
    const float t = millis() / 1000.0f;  // seconds since boot
    temperature = 25.0f + 12.0f * sinf(2.0f * PI * t / 600.0f)        + noise(0.3f);
    humidity    = 55.0f + 30.0f * sinf(2.0f * PI * t / 900.0f + 1.0f) + noise(1.0f);
    humidity    = constrain(humidity, 0.0f, 100.0f);
    return true;
  }

  bool initHardware() { return true; }

#else
  // ---------------------------------------------------------------
  // Real AHT25 sensor
  // ---------------------------------------------------------------
  Adafruit_AHTX0 aht;

  bool initHardware() { return aht.begin(&Wire); }

  bool readHardware(float& temperature, float& humidity) {
    sensors_event_t humidityEvent, tempEvent;
    if (!aht.getEvent(&humidityEvent, &tempEvent)) return false;
    temperature = tempEvent.temperature;
    humidity    = humidityEvent.relative_humidity;
    return !isnan(temperature) && !isnan(humidity);
  }
#endif
}

namespace Sensor {

bool begin() {
#if SIMULATE_SENSOR
  present = initHardware();
  Serial.println("[SENSOR] *** SIMULATION MODE - readings are generated, AHT25 not used ***");
#else
  const int sda = ConfigStore::i2cSdaPin();
  const int scl = ConfigStore::i2cSclPin();
  Serial.printf("[SENSOR] I2C on SDA=GPIO%d, SCL=GPIO%d\n", sda, scl);

  if (config.i2cAltPins && ALT_PINS_HAVE_CAVEATS) {
    // ESP32: GPIO1 is the Serial TX pin. Once I2C takes it over, nothing more
    // reaches the Serial Monitor (log lines go nowhere, harmlessly).
    Serial.println("[SENSOR] Alternative wiring: Serial Monitor output stops here. "
                   "Use the web page for status.");
    Serial.flush();
  }

  Wire.begin(sda, scl);
  present = initHardware();
  Serial.printf("[SENSOR] AHT25 %s\n", present ? "detected" : "NOT found - check wiring");
#endif
  return present;
}

bool read() {
  // The sensor may have been connected after boot: try again
  if (!present) {
    present = initHardware();
    if (!present) {
      lastReading.valid = false;
      Serial.println("[SENSOR] Read skipped: sensor not present");
      return false;
    }
  }

  float temperature, humidity;
  if (!readHardware(temperature, humidity)) {
    lastReading.valid = false;
    present = false;  // force re-initialisation on the next read
    Serial.println("[SENSOR] Read failed");
    return false;
  }

  storeReading(temperature, humidity);
  return true;
}

const SensorReading& latest() { return lastReading; }

bool isPresent() { return present; }

bool isSimulated() { return SIMULATE_SENSOR; }

}  // namespace Sensor
