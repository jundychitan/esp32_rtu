/**
 * mqtt_manager.cpp
 * ------------------------------------------------------------------
 * MQTT connection handling.
 */
#include "mqtt_manager.h"
#include "config.h"
#include "wifi_manager.h"
#include "time_sync.h"

#include <WiFi.h>
#include <PubSubClient.h>

namespace {
  WiFiClient   netClient;
  PubSubClient mqtt(netClient);

  // PubSubClient keeps a *pointer* to the host name, so it gets its own
  // stable copy here instead of pointing into a String that may change.
  char     hostBuf[128] = {0};
  String   clientId;
  uint32_t lastAttemptMs = 0;
  bool     everTried     = false;

  String dataTopic()   { return config.mqttTopic + "/data"; }
  String statusTopic() { return config.mqttTopic + "/status"; }

  bool isConfigured() { return config.mqttHost.length() > 0; }

  /** Called by PubSubClient for every message on a subscribed topic. */
  void onMessage(char* topic, uint8_t* payload, unsigned int length) {
    if (strcmp(topic, TIME_SYNC_TOPIC) == 0) {
      TimeSync::handleMessage(payload, length);
    }
  }

  /** Try once to connect to the broker. */
  bool connectOnce() {
    Serial.printf("[MQTT] Connecting to %s:%u as '%s'...\n",
                  hostBuf, config.mqttPort, clientId.c_str());

    const String willTopic = statusTopic();
    const char*  user = config.mqttUser.isEmpty() ? nullptr : config.mqttUser.c_str();
    const char*  pass = config.mqttUser.isEmpty() ? nullptr : config.mqttPassword.c_str();

    // Last Will: the broker publishes "offline" if we drop off unexpectedly
    const bool ok = mqtt.connect(clientId.c_str(), user, pass,
                                 willTopic.c_str(), 1, true, "offline");
    if (ok) {
      Serial.println("[MQTT] Connected");
      mqtt.publish(willTopic.c_str(), "online", true);

      // Subscriptions are lost on disconnect, so (re)subscribe on every connect
      const bool sub = mqtt.subscribe(TIME_SYNC_TOPIC);
      Serial.printf("[MQTT] Subscribe %s %s\n", TIME_SYNC_TOPIC, sub ? "OK" : "FAILED");
    } else {
      Serial.printf("[MQTT] Connect failed, state=%d\n", mqtt.state());
    }
    return ok;
  }
}

namespace MqttMgr {

void begin() {
  clientId = "esp32rtu-" + ConfigStore::macId();
  // Room for the JSON payload (~400 bytes with a long location) plus topic
  mqtt.setBufferSize(1024);
  mqtt.setCallback(onMessage);
  mqtt.setKeepAlive(30);
  mqtt.setSocketTimeout(5);
  reconfigure();
}

void reconfigure() {
  if (mqtt.connected()) {
    mqtt.publish(statusTopic().c_str(), "offline", true);
    mqtt.disconnect();
  }
  strlcpy(hostBuf, config.mqttHost.c_str(), sizeof(hostBuf));
  mqtt.setServer(hostBuf, config.mqttPort);
  lastAttemptMs = 0;
  everTried     = false;   // connect immediately on the next loop()
  Serial.printf("[MQTT] Configured: %s\n",
                isConfigured() ? hostBuf : "(disabled - no server set)");
}

void loop() {
  if (!isConfigured() || !WifiMgr::staConnected()) return;

  if (mqtt.connected()) {
    mqtt.loop();           // keep-alive and incoming packets
    return;
  }

  // Disconnected: retry periodically without blocking the main loop
  const uint32_t now = millis();
  if (!everTried || now - lastAttemptMs >= MQTT_RETRY_INTERVAL_MS) {
    everTried     = true;
    lastAttemptMs = now;
    connectOnce();
  }
}

bool publishData(const String& payload) {
  if (!mqtt.connected()) {
    Serial.println("[MQTT] Not connected - reading not published");
    return false;
  }
  const bool ok = mqtt.publish(dataTopic().c_str(), payload.c_str());
  Serial.printf("[MQTT] Publish to %s %s\n", dataTopic().c_str(), ok ? "OK" : "FAILED");
  return ok;
}

bool connected() { return mqtt.connected(); }

String stateText() {
  if (!isConfigured())            return "Not configured";
  if (!WifiMgr::staConnected())   return "Waiting for Wi-Fi";
  if (mqtt.connected())           return "Connected";

  switch (mqtt.state()) {
    case MQTT_CONNECTION_TIMEOUT:      return "Connection timeout";
    case MQTT_CONNECTION_LOST:         return "Connection lost";
    case MQTT_CONNECT_FAILED:          return "Server unreachable";
    case MQTT_CONNECT_BAD_PROTOCOL:    return "Bad protocol";
    case MQTT_CONNECT_BAD_CLIENT_ID:   return "Client ID rejected";
    case MQTT_CONNECT_UNAVAILABLE:     return "Server unavailable";
    case MQTT_CONNECT_BAD_CREDENTIALS: return "Bad username/password";
    case MQTT_CONNECT_UNAUTHORIZED:    return "Not authorized";
    default:                           return "Disconnected";
  }
}

}  // namespace MqttMgr
