/**
 * config.cpp
 * ------------------------------------------------------------------
 * Loading / saving of the device configuration using the ESP32
 * Preferences (NVS) library.
 */
#include "config.h"
#include <Preferences.h>

DeviceConfig config;

namespace {
  // NVS namespace and keys (keys must be <= 15 characters)
  const char* NVS_NAMESPACE = "rtu";

  const char* K_DEVICE_ID = "dev_id";
  const char* K_ADMIN_PW  = "admin_pass";
  const char* K_AP_OFF    = "ap_off";
  const char* K_AP_PASS   = "ap_pass";
  const char* K_STA_SSID  = "sta_ssid";
  const char* K_STA_PASS  = "sta_pass";
  const char* K_IP_STATIC = "ipSt";
  const char* K_IP_ADDR   = "ipAd";
  const char* K_IP_MASK   = "ipMk";
  const char* K_IP_GW     = "ipGw";
  const char* K_IP_DNS1   = "ipD1";
  const char* K_IP_DNS2   = "ipD2";
  const char* K_MQ_HOST   = "mq_host";
  const char* K_MQ_PORT   = "mq_port";
  const char* K_MQ_USER   = "mq_user";
  const char* K_MQ_PASS   = "mq_pass";
  const char* K_MQ_TOPIC  = "mq_topic";
  const char* K_I2C_ALT   = "i2c_alt";
  const char* K_NAME      = "name";
  const char* K_LOCATION  = "location";
  const char* K_T_LOW     = "t_low";
  const char* K_T_HIGH    = "t_high";
  const char* K_H_LOW     = "h_low";
  const char* K_H_HIGH    = "h_high";
  const char* K_INTERVAL  = "interval";
  const char* K_REC_INT   = "rec_int";

  Preferences prefs;
}

namespace ConfigStore {

namespace {
  /**
   * Format the factory-programmed MAC address.
   * The eFuse base MAC is the Wi-Fi station MAC and is unique per chip. It is
   * stored in the lower 48 bits, first byte in the least significant position.
   */
  String formatMac(const char* separator) {
    const uint64_t mac = ESP.getEfuseMac();
    String out;
    for (int i = 0; i < 6; i++) {
      char byteHex[3];
      snprintf(byteHex, sizeof(byteHex), "%02X", (uint8_t)(mac >> (8 * i)));
      if (i) out += separator;
      out += byteHex;
    }
    return out;
  }
}

String macId()      { return formatMac(""); }
String macAddress() { return formatMac(":"); }

String defaultDeviceId() {
  String id = "rtu-" + macId().substring(6);
  id.toLowerCase();
  return id;
}

String sanitizeDeviceId(const String& in) {
  // Valid as a DNS label (mDNS / DHCP host name)
  String out;
  for (size_t i = 0; i < in.length() && out.length() < 32; i++) {
    const char c = tolower(in[i]);
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-') out += c;
    else if (c == '_' || c == ' ' || c == '.') out += '-';
  }
  while (out.startsWith("-")) out.remove(0, 1);
  while (out.endsWith("-"))   out.remove(out.length() - 1);
  if (out.isEmpty()) out = defaultDeviceId();
  return out;
}

void load() {
  const String mac = macId();

  prefs.begin(NVS_NAMESPACE, true);  // read-only

  // Web admin password
  config.deviceId      = sanitizeDeviceId(prefs.getString(K_DEVICE_ID, defaultDeviceId()));
  config.adminPassword = prefs.getString(K_ADMIN_PW, DEFAULT_ADMIN_PASSWORD);

  // Access Point: the SSID is always the MAC address
  config.apSsid      = mac;
  config.apPassword  = prefs.getString(K_AP_PASS, DEFAULT_AP_PASSWORD);
  config.apAutoOff   = prefs.getBool(K_AP_OFF, true);

  // Station: empty SSID means "not configured"
  config.staSsid     = prefs.getString(K_STA_SSID, "");
  config.staPassword = prefs.getString(K_STA_PASS, "");

  // Station IP addressing: DHCP unless set to static
  config.staticIp    = prefs.getBool(K_IP_STATIC, false);
  config.ipAddr      = prefs.getString(K_IP_ADDR, "");
  config.ipMask      = prefs.getString(K_IP_MASK, "255.255.255.0");
  config.ipGateway   = prefs.getString(K_IP_GW, "");
  config.ipDns1      = prefs.getString(K_IP_DNS1, "");
  config.ipDns2      = prefs.getString(K_IP_DNS2, "");

  // MQTT: empty host means "MQTT disabled"
  config.mqttHost     = prefs.getString(K_MQ_HOST, "");
  config.mqttPort     = prefs.getUShort(K_MQ_PORT, DEFAULT_MQTT_PORT);
  config.mqttUser     = prefs.getString(K_MQ_USER, "");
  config.mqttPassword = prefs.getString(K_MQ_PASS, "");
  config.mqttTopic    = prefs.getString(K_MQ_TOPIC, "esp32rtu/" + mac);

  // Main program settings
  config.i2cAltPins      = prefs.getBool(K_I2C_ALT, false);
  config.sensorName      = prefs.getString(K_NAME, "");
  config.location        = prefs.getString(K_LOCATION, "");
  config.tempLow         = prefs.getFloat(K_T_LOW,  DEFAULT_TEMP_LOW);
  config.tempHigh        = prefs.getFloat(K_T_HIGH, DEFAULT_TEMP_HIGH);
  config.humLow          = prefs.getFloat(K_H_LOW,  DEFAULT_HUM_LOW);
  config.humHigh         = prefs.getFloat(K_H_HIGH, DEFAULT_HUM_HIGH);
  config.readIntervalSec = prefs.getUInt(K_INTERVAL, DEFAULT_READ_INTERVAL_S);
  config.recordIntervalMin = prefs.getUInt(K_REC_INT, DEFAULT_RECORD_INTERVAL_MIN);

  prefs.end();

  // Guard against corrupted / out-of-range values
  if (config.apPassword.length() < 8) config.apPassword = DEFAULT_AP_PASSWORD;
  if (config.adminPassword.isEmpty()) config.adminPassword = DEFAULT_ADMIN_PASSWORD;
  if (config.readIntervalSec < MIN_READ_INTERVAL_S ||
      config.readIntervalSec > MAX_READ_INTERVAL_S) {
    config.readIntervalSec = DEFAULT_READ_INTERVAL_S;
  }
  if (config.recordIntervalMin < MIN_RECORD_INTERVAL_MIN ||
      config.recordIntervalMin > MAX_RECORD_INTERVAL_MIN) {
    config.recordIntervalMin = DEFAULT_RECORD_INTERVAL_MIN;
  }

  Serial.printf("[CONFIG] Loaded. AP SSID='%s', STA SSID='%s', MQTT host='%s'\n",
                config.apSsid.c_str(), config.staSsid.c_str(), config.mqttHost.c_str());
}

void save() {
  prefs.begin(NVS_NAMESPACE, false);  // read-write

  prefs.putString(K_DEVICE_ID, config.deviceId);
  prefs.putString(K_ADMIN_PW, config.adminPassword);
  prefs.putBool(K_AP_OFF,     config.apAutoOff);
  prefs.putString(K_AP_PASS,  config.apPassword);
  prefs.putString(K_STA_SSID, config.staSsid);
  prefs.putString(K_STA_PASS, config.staPassword);
  prefs.putBool(K_IP_STATIC,  config.staticIp);
  prefs.putString(K_IP_ADDR,  config.ipAddr);
  prefs.putString(K_IP_MASK,  config.ipMask);
  prefs.putString(K_IP_GW,    config.ipGateway);
  prefs.putString(K_IP_DNS1,  config.ipDns1);
  prefs.putString(K_IP_DNS2,  config.ipDns2);

  prefs.putString(K_MQ_HOST,  config.mqttHost);
  prefs.putUShort(K_MQ_PORT,  config.mqttPort);
  prefs.putString(K_MQ_USER,  config.mqttUser);
  prefs.putString(K_MQ_PASS,  config.mqttPassword);
  prefs.putString(K_MQ_TOPIC, config.mqttTopic);

  prefs.putBool(K_I2C_ALT,    config.i2cAltPins);
  prefs.putString(K_NAME,     config.sensorName);
  prefs.putString(K_LOCATION, config.location);
  prefs.putFloat(K_T_LOW,  config.tempLow);
  prefs.putFloat(K_T_HIGH, config.tempHigh);
  prefs.putFloat(K_H_LOW,  config.humLow);
  prefs.putFloat(K_H_HIGH, config.humHigh);
  prefs.putUInt(K_INTERVAL, config.readIntervalSec);
  prefs.putUInt(K_REC_INT,  config.recordIntervalMin);

  prefs.end();
  Serial.println("[CONFIG] Saved to NVS");
}

void factoryReset() {
  prefs.begin(NVS_NAMESPACE, false);
  prefs.clear();
  prefs.end();
  Serial.println("[CONFIG] Factory reset: all settings erased");
}

}  // namespace ConfigStore
