#pragma once

#include <Arduino.h>
#include <MQTT.h>
#include <WiFi.h>

class MqttService {
 public:
  void begin(const String& lastWillPayload);
  void loop(bool networkAvailable);

  bool connected();
  bool publishMeasurement(const String& payload);
  bool publishPower(const String& payload);

  // Publica un estado retained (por ejemplo "sleeping_low_battery") y cierra
  // la sesión limpiamente para que el broker no dispare el LWT "offline".
  void announceAndDisconnect(const char* status);

 private:
  void attemptConnection();
  void publishStatus(const char* status);
  bool publishTo(const String& topic, const String& payload);
  void scheduleNextAttempt();
  void resetBackoff();

  WiFiClient networkClient_;
  MQTTClient mqttClient_{512, 512};

  String sensorTopic_;
  String statusTopic_;
  String powerTopic_;

  uint32_t backoffMs_ = 0;
  uint32_t nextAttemptAtMs_ = 0;
  uint32_t lastHeartbeatAtMs_ = 0;
};
