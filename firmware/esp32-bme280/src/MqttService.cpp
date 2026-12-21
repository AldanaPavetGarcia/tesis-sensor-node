#include "MqttService.h"

#include <cstring>

#include "AppConfig.h"
#include "PayloadBuilder.h"
#include "Secrets.h"

void MqttService::begin(const String& lastWillPayload) {
  sensorTopic_ = String(AppConfig::SENSOR_TOPIC_PREFIX) + AppConfig::NODE_ID;
  statusTopic_ = String(AppConfig::STATUS_TOPIC_PREFIX) + AppConfig::NODE_ID;
  powerTopic_ = String(AppConfig::POWER_TOPIC_PREFIX) + AppConfig::NODE_ID;

  mqttClient_.begin(Secrets::MQTT_HOST, AppConfig::MQTT_PORT, networkClient_);
  mqttClient_.setOptions(30, false, 2'000);  // keepalive, sesión persistente, timeout

  // El broker publicará este mensaje si el ESP32 desaparece sin desconectarse bien.
  mqttClient_.setWill(statusTopic_.c_str(), lastWillPayload.c_str(), true, 1);

  resetBackoff();
}

void MqttService::loop(bool networkAvailable) {
  mqttClient_.loop();

  if (!networkAvailable) {
    return;
  }

  if (!mqttClient_.connected()) {
    if (millis() >= nextAttemptAtMs_) {
      attemptConnection();
    }
    return;
  }

  resetBackoff();

  if (millis() - lastHeartbeatAtMs_ >= AppConfig::HEARTBEAT_INTERVAL_MS) {
    publishStatus("online");
    lastHeartbeatAtMs_ = millis();
  }
}

bool MqttService::connected() {
  return mqttClient_.connected();
}

bool MqttService::publishMeasurement(const String& payload) {
  // retained=false: una medición histórica no debe quedar como estado permanente.
  return publishTo(sensorTopic_, payload);
}

bool MqttService::publishPower(const String& payload) {
  // Igual que las mediciones: QoS 1 y sin retained. El historial queda en la
  // base de datos; el último estado lo resuelve Grafana con la consulta.
  return publishTo(powerTopic_, payload);
}

void MqttService::announceAndDisconnect(const char* status) {
  if (!connected()) {
    return;
  }

  publishStatus(status);

  // Da tiempo a que salga el PUBACK antes de cerrar la sesión.
  const uint32_t startedAt = millis();
  while (millis() - startedAt < 300) {
    mqttClient_.loop();
    delay(10);
  }
  mqttClient_.disconnect();
}

bool MqttService::publishTo(const String& topic, const String& payload) {
  if (!connected()) {
    Serial.println("[MQTT] No se publicó: el cliente no está conectado.");
    return false;
  }

  // qos=1: el broker confirma la recepción al publicador.
  const bool published = mqttClient_.publish(topic, payload, false, 1);

  if (published) {
    Serial.printf("[MQTT] Publicado en %s: %s\n", topic.c_str(),
                  payload.c_str());
  } else {
    Serial.printf("[MQTT] Falló la publicación. Error=%d\n",
                  static_cast<int>(mqttClient_.lastError()));
  }

  return published;
}

void MqttService::attemptConnection() {
  Serial.printf("[MQTT] Conectando a %s:%u...\n", Secrets::MQTT_HOST,
                AppConfig::MQTT_PORT);

  bool connectedNow = false;
  if (std::strlen(Secrets::MQTT_USERNAME) == 0) {
    connectedNow = mqttClient_.connect(AppConfig::MQTT_CLIENT_ID);
  } else {
    connectedNow = mqttClient_.connect(AppConfig::MQTT_CLIENT_ID,
                                       Secrets::MQTT_USERNAME,
                                       Secrets::MQTT_PASSWORD);
  }

  if (connectedNow) {
    Serial.println("[MQTT] Conectado al broker Mosquitto.");
    resetBackoff();
    publishStatus("online");
    lastHeartbeatAtMs_ = millis();
  } else {
    Serial.printf("[MQTT] Conexión fallida. Error=%d, retorno=%d\n",
                  static_cast<int>(mqttClient_.lastError()),
                  static_cast<int>(mqttClient_.returnCode()));
    scheduleNextAttempt();
  }
}

void MqttService::publishStatus(const char* status) {
  const String payload = PayloadBuilder::buildStatus(status);

  // retained=true: un nuevo suscriptor puede conocer inmediatamente el último estado.
  mqttClient_.publish(statusTopic_, payload, true, 1);
}

void MqttService::scheduleNextAttempt() {
  const uint32_t jitterMs = static_cast<uint32_t>(random(0, 500));
  nextAttemptAtMs_ = millis() + backoffMs_ + jitterMs;
  backoffMs_ = min(backoffMs_ * 2, AppConfig::BACKOFF_MAX_MS);
}

void MqttService::resetBackoff() {
  backoffMs_ = AppConfig::BACKOFF_INITIAL_MS;
  nextAttemptAtMs_ = millis();
}
