/**
 * ==================================================================
 *  ESP32 RTU - AHT25 Temperature / Humidity monitor with MQTT
 * ==================================================================
 *
 *  Board  : ESP32 Dev Module (ESP32-D0WD, "ESP32D") or ESP32S3 Dev Module
 *  Sensor : AHT25 on I2C, 3.3 V. Standard SDA/SCL = GPIO21/22 on the ESP32,
 *           GPIO8/9 on the ESP32-S3; alternative GPIO1/2 on both
 *           (selectable on the Device Configuration page, see config.h)
 *
 *  Features
 *   - Wi-Fi in AP + Station mode (WIFI_AP_STA)
 *       * Access Point name defaults to the device MAC address
 *       * Saved station network is joined automatically at power-up
 *   - Web interface (http://192.168.4.1 on the AP, or the station IP)
 *       * Monitor page   : live readings and connection status (open to all)
 *       * Device and Settings pages need the admin password (default 123456)
 *       * Device page    : AP name/password, Wi-Fi scan & join, MQTT
 *       * Settings page  : temperature/humidity limits, read interval
 *   - Reads the AHT25 every <interval> seconds and publishes JSON to MQTT
 *   - Monitors the Wi-Fi and MQTT links and reconnects automatically
 *   - Syncs its clock from the server time on MQTT topic server_data/timeSync
 *   - Hold the BOOT button for 5 s to erase all settings
 *
 *  Required libraries (Arduino IDE > Library Manager)
 *   - Adafruit AHTX0      (by Adafruit, installs Adafruit BusIO + Unified Sensor)
 *   - PubSubClient        (by Nick O'Leary)
 *   - ArduinoJson         (by Benoit Blanchon, version 7.x)
 *
 *  Source files (all in this sketch folder)
 *   config.*        persistent configuration (NVS) and defaults
 *   sensor_aht25.*  AHT25 sensor driver wrapper
 *   wifi_manager.*  AP + station Wi-Fi handling and scanning
 *   mqtt_manager.*  MQTT connection, reconnection and publishing
 *   telemetry.*     JSON payload builder
 *   history.*       recent readings for the trend charts
 *   web_ui.*        web server and HTML pages
 *   auth.*          admin password, login sessions, lockout
 *   time_sync.*     device clock set from the MQTT server time broadcast
 *   record_timer.*  marks one reading per record interval for database saving
 *   system_stats.*  CPU load and memory usage for the Status table
 * ==================================================================
 */

#include "config.h"
#include "sensor_aht25.h"
#include "wifi_manager.h"
#include "mqtt_manager.h"
#include "telemetry.h"
#include "history.h"
#include "record_timer.h"
#include "system_stats.h"
#include <ArduinoJson.h>
#include "web_ui.h"

// Time of the last sensor read (0 = read immediately)
static uint32_t lastReadMs  = 0;
static bool     firstRead   = true;

// BOOT button long-press tracking
static uint32_t buttonDownMs = 0;

/**
 * Read the sensor and publish the result to MQTT.
 * Called every `config.readIntervalSec` seconds.
 */
static void readAndPublish() {
  Sensor::read();
  History::add(Sensor::latest());   // for the trend charts

  // Every reading is sent for display; once per record interval it is also
  // flagged "record": true so the server saves it to the database.
  const bool record = RecordTimer::takeRecord(Sensor::latest().valid);

  JsonDocument doc;
  Telemetry::fill(doc);
  doc["record"] = record;

  String payload;
  serializeJson(doc, payload);
  Serial.printf("[MAIN] %s%s\n", record ? "[RECORD] " : "", payload.c_str());
  MqttMgr::publishData(payload);
}

/**
 * Run readAndPublish() whenever the read interval has elapsed, and also
 * exactly at each record time (so recorded readings fall on the minute).
 */
static void handleReadInterval() {
  // New settings were saved on the web page: take a fresh reading now
  if (WebUi::takeSettingsChanged()) firstRead = true;

  // A record period just started: read now, don't wait for the read interval
  const bool recordDue = RecordTimer::pollDue();

  const uint32_t now        = millis();
  const uint32_t intervalMs = config.readIntervalSec * 1000UL;

  if (firstRead || recordDue || now - lastReadMs >= intervalMs) {
    firstRead  = false;
    lastReadMs = now;
    readAndPublish();
  }
}

/** Factory reset when the BOOT button is held for RESET_HOLD_MS. */
static void handleResetButton() {
  if (digitalRead(RESET_BUTTON_PIN) == LOW) {
    if (buttonDownMs == 0) buttonDownMs = millis();
    if (millis() - buttonDownMs >= RESET_HOLD_MS) {
      Serial.println("[MAIN] BOOT button held - factory reset");
      ConfigStore::factoryReset();
      delay(200);
      ESP.restart();
    }
  } else {
    buttonDownMs = 0;
  }
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.println("=== ESP32 RTU starting ===");

  pinMode(RESET_BUTTON_PIN, INPUT_PULLUP);

  ConfigStore::load();   // 1. settings from flash
  Sensor::begin();       // 2. AHT25 sensor
  WifiMgr::begin();      // 3. AP + station (waits briefly for the saved network)
  MqttMgr::begin();      // 4. MQTT client (connects from loop())
  WebUi::begin();        // 5. web server
  SystemStats::begin();  // 6. CPU / memory figures

  Serial.printf("[MAIN] Ready. Open http://%s (AP '%s')",
                WifiMgr::apIp().c_str(), config.apSsid.c_str());
  if (WifiMgr::staConnected()) Serial.printf(" or http://%s", WifiMgr::staIp().c_str());
  Serial.println();
}

void loop() {
  SystemStats::loopStart();   // CPU load: start of busy time

  WebUi::loop();          // serve web clients
  WifiMgr::loop();        // keep the station link up
  MqttMgr::loop();        // keep the MQTT link up
  handleReadInterval();   // periodic read + publish
  handleResetButton();    // BOOT long-press = factory reset

  SystemStats::loopEnd();     // CPU load: end of busy time
  delay(2);               // yield to the Wi-Fi stack
}
