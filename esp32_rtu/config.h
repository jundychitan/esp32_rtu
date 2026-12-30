/**
 * config.h
 * ------------------------------------------------------------------
 * Compile-time constants (pins, defaults, timing) and the persistent
 * runtime configuration of the device.
 *
 * The runtime configuration lives in the global `config` object and is
 * stored in the ESP32's NVS flash (via the Preferences library), so it
 * survives power cycles.
 */
#pragma once

#include <Arduino.h>

// ================================================================
// Sensor simulation
// ================================================================
// 1 = generate readings in software (no AHT25 needed, for testing)
// 0 = read the real AHT25 sensor
// The simulated values drift slowly and periodically cross the default
// limits, so the LOW / HIGH alarm flags can be tested as well.
#define SIMULATE_SENSOR      0

// ================================================================
// Firmware
// ================================================================
#define FW_VERSION           "1.0.0"   // shown on the web page and in mDNS
#define HTTP_PORT            80

// ================================================================
// Hardware
// ================================================================
// AHT25 I2C pins. Two wirings can be chosen on the Device Configuration
// page (stored in NVS, applied after a restart). The pins depend on the
// chip the sketch is compiled for (Tools > Board in the Arduino IDE):
//
//                  ESP32 (ESP32-D0WD)        ESP32-S3
//   Standard       SDA 21, SCL 22            SDA 8, SCL 9
//   Alternative    SDA 1,  SCL 2  (caveats)  SDA 1, SCL 2  (free pins)
//
// On the ESP32, GPIO1 is the Serial TX pin (the Serial Monitor goes silent
// once the sensor starts) and GPIO2 is a boot strapping pin that often
// drives the on-board LED: see README. On the ESP32-S3, GPIO1 and GPIO2
// are ordinary pins with no such side effects.
#if CONFIG_IDF_TARGET_ESP32S3
  #define CHIP_FAMILY          "ESP32-S3"
  #define I2C_SDA_PIN          8       // standard SDA (S3 Arduino default)
  #define I2C_SCL_PIN          9       // standard SCL
  #define ALT_PINS_HAVE_CAVEATS 0      // GPIO1/2 are free pins on the S3
#elif CONFIG_IDF_TARGET_ESP32
  #define CHIP_FAMILY          "ESP32"
  #define I2C_SDA_PIN          21      // standard SDA
  #define I2C_SCL_PIN          22      // standard SCL
  #define ALT_PINS_HAVE_CAVEATS 1      // GPIO1 = Serial TX, GPIO2 = strapping pin
#else
  #error "This sketch supports the ESP32 (ESP32-D0WD) and the ESP32-S3. Select one under Tools > Board."
#endif
#define ALT_I2C_SDA_PIN      1       // alternative SDA
#define ALT_I2C_SCL_PIN      2       // alternative SCL
#define RESET_BUTTON_PIN     0       // On-board BOOT button (active LOW)
#define RESET_HOLD_MS        5000    // Hold BOOT this long => factory reset

// ================================================================
// Defaults (used on first boot / after factory reset)
// ================================================================
// NOTE: WPA2 requires a passphrase of 8..63 characters. The ESP32 refuses
// to start a soft-AP with a shorter password (e.g. "123456"), so the
// default is "12345678". Change it here if you need a different default.
#define DEFAULT_AP_PASSWORD      "12345678"

// Password for the Device Configuration and Program Settings pages
#define DEFAULT_ADMIN_PASSWORD   "123456"
#define MIN_ADMIN_PASSWORD_LEN   6
#define MAX_ADMIN_PASSWORD_LEN   32

#define DEFAULT_MQTT_PORT        1883
#define DEFAULT_TEMP_LOW         10.0f   // °C
#define DEFAULT_TEMP_HIGH        35.0f   // °C
#define DEFAULT_HUM_LOW          20.0f   // %RH
#define DEFAULT_HUM_HIGH         80.0f   // %RH
#define DEFAULT_READ_INTERVAL_S  10      // seconds

#define DEFAULT_RECORD_INTERVAL_MIN  5   // minutes
#define MIN_RECORD_INTERVAL_MIN  1
#define MAX_RECORD_INTERVAL_MIN  1440    // 24 h

#define MIN_READ_INTERVAL_S      1
#define MAX_READ_INTERVAL_S      86400   // 24 h
#define MAX_LOCATION_LEN         64      // characters
#define MAX_SENSOR_NAME_LEN      32      // characters

// ================================================================
// Local time zone
// ================================================================
// Philippine Standard Time (PST / PHT): UTC+8, no daylight saving.
// Used for the time shown on the web page, the "time" field in the MQTT
// data, and for server time messages that do not state a zone.
#define LOCAL_TZ_NAME            "PHT"
#define LOCAL_UTC_OFFSET_MIN     480     // +8 hours

// ================================================================
// Timing
// ================================================================
#define STA_CONNECT_TIMEOUT_MS   15000   // Wait at boot for the saved Wi-Fi
#define STA_RETRY_INTERVAL_MS    30000   // Retry the saved Wi-Fi this often
#define AP_ACTIVE_WINDOW_MS      (5UL * 60UL * 1000UL)  // AP stays up 5 min after boot
#define AP_FAILSAFE_MS           60000   // Station down this long => AP back on
#define MQTT_RETRY_INTERVAL_MS   5000    // Retry the MQTT broker this often

// ================================================================
// Runtime configuration (persisted in NVS)
// ================================================================
struct DeviceConfig {
  // Network name: mDNS host name (http://<deviceId>.local) and DHCP host name
  String   deviceId;

  // Web admin password (protects the configuration pages)
  String   adminPassword;

  // Access Point (soft-AP) credentials
  String   apSsid;         // always the MAC address (not stored, not editable)
  String   apPassword;
  bool     apAutoOff;      // true = switch the AP off 5 min after boot (only if STA connected)

  // Station (client) credentials of the Wi-Fi network to join
  String   staSsid;
  String   staPassword;

  // Station IP addressing: DHCP (default) or static
  bool     staticIp;       // false = DHCP
  String   ipAddr, ipMask, ipGateway, ipDns1, ipDns2;   // dotted quads; DNS optional

  // MQTT broker connection parameters
  String   mqttHost;
  uint16_t mqttPort;
  String   mqttUser;
  String   mqttPassword;
  String   mqttTopic;      // Base topic: data -> <topic>/data, status -> <topic>/status

  // Hardware
  bool     i2cAltPins;     // false = standard pins, true = GPIO1/2 (see above)

  // Main program settings
  String   sensorName;     // Friendly name of the sensor, e.g. "Freezer 1"
  String   location;       // Where the sensor is installed, e.g. "Server room 2"
  float    tempLow;
  float    tempHigh;
  float    humLow;
  float    humHigh;
  uint32_t readIntervalSec;
  uint32_t recordIntervalMin;  // a reading is marked for database saving this often
};

// The one and only configuration instance (defined in config.cpp)
extern DeviceConfig config;

namespace ConfigStore {
  /** Load the configuration from NVS, filling in defaults where missing. */
  void load();

  /** Write the whole configuration to NVS. */
  void save();

  /** Erase all stored settings (the next boot uses the defaults). */
  void factoryReset();

  /** Device MAC address as 12 upper-case hex digits, e.g. "A4CF12345678". */
  String macId();

  /** Device MAC address in standard notation, e.g. "A4:CF:12:34:56:78". */
  String macAddress();

  /** Default Device ID: "rtu-" + last 6 MAC digits, e.g. "rtu-345678". */
  String defaultDeviceId();

  /**
   * Make a valid Device ID (a DNS label): lowercase a-z, 0-9 and '-',
   * at most 32 characters; '_', ' ' and '.' become '-'. Empty -> default.
   */
  String sanitizeDeviceId(const String& in);

  /** The I2C pins selected for the sensor (standard or alternative wiring). */
  inline int i2cSdaPin() { return config.i2cAltPins ? ALT_I2C_SDA_PIN : I2C_SDA_PIN; }
  inline int i2cSclPin() { return config.i2cAltPins ? ALT_I2C_SCL_PIN : I2C_SCL_PIN; }
}

/**
 * Compare a value against its lower/upper limits.
 * @return "LOW", "HIGH" or "OK"
 */
inline const char* evaluateLimit(float value, float low, float high) {
  if (value < low)  return "LOW";
  if (value > high) return "HIGH";
  return "OK";
}
