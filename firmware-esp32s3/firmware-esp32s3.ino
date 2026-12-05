#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "secrets.h"

#ifndef MQTT_BROKER
#define MQTT_BROKER "mqtt.netpie.io"
#endif
#ifndef MQTT_PORT
#define MQTT_PORT 1883
#endif
#ifndef NETPIE_SECRET
#define NETPIE_SECRET ""
#endif

constexpr int STM32_RX_PIN = 18;
constexpr int STM32_TX_PIN = 17;
constexpr unsigned long STM32_BAUD = 115200;
constexpr unsigned long PUBLISH_INTERVAL_MS = 500;
constexpr unsigned long MQTT_RETRY_MS = 5000;
constexpr char COMMAND_TOPIC[] = "@msg/cmd";
constexpr char SHADOW_TOPIC[] = "@shadow/data/update";

WiFiClient wifiClient;
PubSubClient mqttClient(wifiClient);

char latestTelemetry[112];
bool telemetryPending = false;
uint32_t sequence = 0;
unsigned long lastPublishAt = 0;
unsigned long lastMqttAttemptAt = 0;
bool mqttAttempted = false;

bool isBit(JsonVariantConst value) {
  return value.is<int>() && (value.as<int>() == 0 || value.as<int>() == 1);
}

bool isRgb(JsonArrayConst rgb) {
  if (rgb.size() != 3) return false;
  for (JsonVariantConst channel : rgb) {
    if (!channel.is<uint8_t>()) return false;
  }
  return true;
}

void handleCommand(char* topic, byte* payload, unsigned int length) {
  if (strcmp(topic, COMMAND_TOPIC) != 0 || length >= 96) return;

  JsonDocument command;
  if (deserializeJson(command, payload, length) || command.size() != 1) return;

  char line[48];
  if (command["ack"].is<int>() && command["ack"].as<int>() == 1) {
    strcpy(line, "{\"ack\":1}");
  } else if (isBit(command["buzzer"])) {
    snprintf(line, sizeof(line), "{\"buzzer\":%d}", command["buzzer"].as<int>());
  } else {
    JsonArrayConst rgb = command["rgb"].as<JsonArrayConst>();
    if (!isRgb(rgb)) return;
    snprintf(line, sizeof(line), "{\"rgb\":[%d,%d,%d]}",
             rgb[0].as<int>(), rgb[1].as<int>(), rgb[2].as<int>());
  }

  Serial1.println(line);
  Serial.printf("[bridge] UART command sent: %s\n", line);
}

void receiveTelemetry() {
  static char line[96];
  static size_t length = 0;
  static bool discardLine = false;

  while (Serial1.available()) {
    int byte = Serial1.read();
    if (byte == '\n') {
      if (!discardLine && length > 0) {
        JsonDocument packet;
        if (!deserializeJson(packet, line, length) &&
            isBit(packet["reed"]) && isBit(packet["alarm"]) &&
            isBit(packet["buzzer"]) && isRgb(packet["rgb"].as<JsonArrayConst>())) {
          JsonArrayConst rgb = packet["rgb"].as<JsonArrayConst>();
          snprintf(latestTelemetry, sizeof(latestTelemetry),
                   "\"reed\":%d,\"alarm\":%d,\"buzzer\":%d,\"rgb\":[%d,%d,%d]",
                   packet["reed"].as<int>(), packet["alarm"].as<int>(),
                   packet["buzzer"].as<int>(), rgb[0].as<int>(),
                   rgb[1].as<int>(), rgb[2].as<int>());
          telemetryPending = true;
          Serial.println(latestTelemetry);
        }
      }
      length = 0;
      discardLine = false;
    } else if (!discardLine) {
      if (byte == 0 || length == sizeof(line)) {
        discardLine = true;
      } else {
        line[length++] = static_cast<char>(byte);
      }
    }
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println("[bridge] Starting UART and Wi-Fi");
  Serial1.setRxBufferSize(1024);
  Serial1.begin(STM32_BAUD, SERIAL_8N1, STM32_RX_PIN, STM32_TX_PIN);

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  wifiClient.setConnectionTimeout(1500);
  mqttClient.setServer(MQTT_BROKER, MQTT_PORT);
  mqttClient.setSocketTimeout(2);
  mqttClient.setCallback(handleCommand);
}

void loop() {
  receiveTelemetry();

  static wl_status_t previousWiFiStatus = WL_NO_SHIELD;
  const wl_status_t wifiStatus = WiFi.status();
  if (wifiStatus != previousWiFiStatus) {
    Serial.printf("[bridge] Wi-Fi status: %d\n", wifiStatus);
    previousWiFiStatus = wifiStatus;
  }
  if (wifiStatus != WL_CONNECTED) {
    wifiClient.stop();
    mqttAttempted = false;
    return;
  }

  const unsigned long now = millis();
  if (!mqttClient.connected()) {
    if (mqttAttempted && now - lastMqttAttemptAt < MQTT_RETRY_MS) return;
    mqttAttempted = true;
    lastMqttAttemptAt = now;

    if (!mqttClient.connect(NETPIE_CLIENT_ID, NETPIE_TOKEN, NETPIE_SECRET)) {
      Serial.printf("[bridge] MQTT connect failed: %d\n", mqttClient.state());
      return;
    }
    if (!mqttClient.subscribe(COMMAND_TOPIC)) {
      Serial.println("[bridge] MQTT subscription failed");
      mqttClient.disconnect();
      return;
    }
    Serial.println("[bridge] MQTT connected");
  }

  if (!mqttClient.loop() || !telemetryPending ||
      now - lastPublishAt < PUBLISH_INTERVAL_MS) return;

  char payload[144];
  snprintf(payload, sizeof(payload), "{\"data\":{%s,\"seq\":%lu}}",
           latestTelemetry, static_cast<unsigned long>(sequence + 1U));
  if (mqttClient.publish(SHADOW_TOPIC, payload)) {
    ++sequence;
    telemetryPending = false;
    lastPublishAt = now;
  }
}
