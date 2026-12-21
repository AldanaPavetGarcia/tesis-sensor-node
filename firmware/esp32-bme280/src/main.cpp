#include <Arduino.h>
#include <WiFi.h>
#include <esp_sleep.h>

#include "AppConfig.h"
#include "Bme280Sensor.h"
#include "MqttService.h"
#include "PayloadBuilder.h"
#include "PowerMonitor.h"
#include "TimeService.h"
#include "WifiService.h"

Bme280Sensor sensor;
WifiService wifiService;
TimeService timeService;
MqttService mqttService;
PowerMonitor powerMonitor;

bool sensorReady = false;
uint32_t lastSampleAtMs = 0;
uint32_t lastSensorRetryAtMs = 0;

// --- Control de energía ------------------------------------------------------

// RTC_DATA_ATTR: estas variables sobreviven al deep sleep (no a un reset por
// corte de energía). Permiten mantener la histéresis entre despertares.
RTC_DATA_ATTR uint8_t rtcBatteryState =
    static_cast<uint8_t>(PowerLogic::BatteryState::Unknown);
RTC_DATA_ATTR uint32_t rtcCriticalWakeups = 0;

uint32_t lastPowerSampleAtMs = 0;
PowerReading pendingPower;
bool powerPublishPending = false;
bool criticalMode = false;
uint32_t criticalSinceMs = 0;

void enterCriticalSleep(bool networkUsed) {
  ++rtcCriticalWakeups;
  Serial.printf(
      "[ENERGIA] Pila crítica. Durmiendo %llu s (despertar crítico #%lu). "
      "Hay que cargar la pila manualmente.\n",
      AppConfig::CRITICAL_SLEEP_US / 1'000'000ULL,
      static_cast<unsigned long>(rtcCriticalWakeups));

  if (networkUsed) {
    // Estado retained: el dashboard sabe que el nodo duerme a propósito y no
    // que se colgó. Al cerrar limpio, el broker no publica el LWT.
    mqttService.announceAndDisconnect("sleeping_low_battery");
    WiFi.disconnect(true, false);
    WiFi.mode(WIFI_OFF);
  }

  Serial.flush();
  esp_sleep_enable_timer_wakeup(AppConfig::CRITICAL_SLEEP_US);
  esp_deep_sleep_start();
}

void takePowerSample() {
  const PowerReading reading = powerMonitor.read();
  rtcBatteryState = static_cast<uint8_t>(reading.state);

  Serial.printf("[ENERGIA] Pila %.3f V (%d %%, %s)", reading.batteryV,
                reading.batteryPct, PowerLogic::stateName(reading.state));
  if (reading.panelMeasured) {
    Serial.printf(", panel %.2f V", reading.panelV);
  }
  Serial.println();

  pendingPower = reading;
  powerPublishPending = true;

  if (reading.state == PowerLogic::BatteryState::Critical) {
    if (!criticalMode) {
      criticalMode = true;
      criticalSinceMs = millis();
    }
  } else {
    criticalMode = false;
    rtcCriticalWakeups = 0;
  }
}

void tryPublishPower() {
  if (!powerPublishPending || !mqttService.connected() ||
      !timeService.synchronized()) {
    return;
  }

  const String payload =
      PayloadBuilder::buildPower(pendingPower, timeService.nowIso8601());
  if (mqttService.publishPower(payload)) {
    powerPublishPending = false;
  }
}

void handleCriticalMode() {
  if (!criticalMode) {
    return;
  }

  const bool delivered = !powerPublishPending;
  const bool timedOut =
      millis() - criticalSinceMs >= AppConfig::CRITICAL_PUBLISH_TIMEOUT_MS;

  if (delivered || timedOut) {
    if (!delivered) {
      Serial.println(
          "[ENERGIA] No se pudo entregar el aviso crítico; se duerme igual.");
    }
    enterCriticalSleep(true);
  }
}

// -----------------------------------------------------------------------------

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== Nodo ambiental ESP32 + BME280 ===");

  randomSeed(esp_random());

  if (AppConfig::POWER_MONITOR_ENABLED) {
    powerMonitor.begin();
    powerMonitor.restoreState(
        static_cast<PowerLogic::BatteryState>(rtcBatteryState));

    // Primera lectura antes de encender el WiFi: la pila todavía no está bajo
    // la carga de la radio, así que la tensión es más representativa.
    takePowerSample();
    lastPowerSampleAtMs = millis();

    if (criticalMode &&
        pendingPower.batteryV < AppConfig::CRITICAL_SILENT_BELOW_V) {
      Serial.println("[ENERGIA] Tensión muy baja: no se enciende el WiFi.");
      enterCriticalSleep(false);
    }
  }

  sensorReady = sensor.begin();
  lastSensorRetryAtMs = millis();
  wifiService.begin();

  // El LWT permite que el broker marque el nodo ambiental como offline
  // si el ESP32 desaparece sin desconectarse correctamente.
  const String lastWill = PayloadBuilder::buildStatus("offline");
  mqttService.begin(lastWill);

  // Permite intentar la primera medición inmediatamente.
  lastSampleAtMs = millis() - AppConfig::SAMPLE_INTERVAL_MS;
}

void loop() {
  wifiService.loop();
  timeService.loop(wifiService.connected());
  mqttService.loop(wifiService.connected());

  if (AppConfig::POWER_MONITOR_ENABLED) {
    if (millis() - lastPowerSampleAtMs >= AppConfig::POWER_SAMPLE_INTERVAL_MS) {
      lastPowerSampleAtMs = millis();
      takePowerSample();
    }

    tryPublishPower();
    handleCriticalMode();  // Puede no volver: entra en deep sleep.
  }

  // Si el sensor no está disponible, se intenta reinicializar cada 10 segundos
  // sin bloquear el resto del programa.
  if (!sensorReady &&
      millis() - lastSensorRetryAtMs >= AppConfig::SENSOR_RETRY_INTERVAL_MS) {
    lastSensorRetryAtMs = millis();

    Serial.println("[APP] Reintentando inicialización del BME280...");
    sensorReady = sensor.begin();

    if (sensorReady) {
      Serial.println("[APP] BME280 recuperado.");

      // Permite tomar una medición inmediatamente después de recuperarlo.
      lastSampleAtMs = millis() - AppConfig::SAMPLE_INTERVAL_MS;
    }
  }

  if (millis() - lastSampleAtMs >= AppConfig::SAMPLE_INTERVAL_MS) {
    lastSampleAtMs = millis();

    if (!sensorReady) {
      Serial.println("[APP] Sensor no inicializado; se omite la medición.");
    } else if (!timeService.synchronized()) {
      Serial.println("[APP] Hora UTC todavía no sincronizada; se omite la publicación.");
    } else {
      const SensorReading reading = sensor.read();

      if (!reading.valid) {
        Serial.println(
            "[APP] Lectura BME280 inválida o NaN; se intentará reinicializar.");

        sensorReady = false;
        lastSensorRetryAtMs = millis();
      } else {
        const String timestamp = timeService.nowIso8601();
        const String payload =
            PayloadBuilder::buildMeasurement(reading, timestamp);

        mqttService.publishMeasurement(payload);
      }
    }
  }

  // No bloquea el programa durante segundos; sólo cede brevemente CPU.
  delay(5);
}
