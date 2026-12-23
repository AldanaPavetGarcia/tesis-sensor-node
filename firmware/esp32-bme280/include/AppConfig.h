#pragma once

#include <Arduino.h>

#include "PowerLogic.h"

namespace AppConfig {

// Identifica la instalación completa, no solamente el sensor.
inline constexpr char NODE_ID[] = "lit-cordoba-01";

// Identifica este sensor físico dentro del nodo.
inline constexpr char SENSOR_UID[] = "bme280-01";

// Identifica al programa MQTT que corre en el ESP32.
inline constexpr char MQTT_CLIENT_ID[] = "esp32-bme280-lit-cordoba-01";

inline constexpr uint16_t MQTT_PORT = 1883;

// Contrato MQTT ambiental.
inline constexpr char SENSOR_TOPIC_PREFIX[] = "meteo/sensor/";
inline constexpr char STATUS_TOPIC_PREFIX[] = "meteo/status/";

// El SRS define 60 segundos por defecto.
inline constexpr uint32_t SAMPLE_INTERVAL_MS = 60'000;
inline constexpr uint32_t SENSOR_RETRY_INTERVAL_MS = 10'000;
inline constexpr uint32_t HEARTBEAT_INTERVAL_MS = 30'000;

// Pines habituales en un ESP32 DevKit clásico. Confirmar para la placa real.
inline constexpr int I2C_SDA_PIN = 21;
inline constexpr int I2C_SCL_PIN = 22;
inline constexpr uint8_t BME280_ADDRESS_PRIMARY = 0x76;
inline constexpr uint8_t BME280_ADDRESS_SECONDARY = 0x77;

inline constexpr char NTP_SERVER[] = "pool.ntp.org";

// Backoff: 1, 2, 4, 8, 16 y luego máximo 30 segundos.
inline constexpr uint32_t BACKOFF_INITIAL_MS = 1'000;
inline constexpr uint32_t BACKOFF_MAX_MS = 30'000;
inline constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 15'000;

// ---------------------------------------------------------------------------
// Control de energía (pila 18650 + panel solar)
// ---------------------------------------------------------------------------

inline constexpr char POWER_TOPIC_PREFIX[] = "meteo/power/";

// Con false el firmware no mide ni publica energía (por ejemplo, si el nodo
// se alimenta por USB y no tiene el divisor de la pila soldado).
inline constexpr bool POWER_MONITOR_ENABLED = true;

// Se mide con el mismo período que el BME280.
inline constexpr uint32_t POWER_SAMPLE_INTERVAL_MS = 60'000;
inline constexpr uint8_t POWER_ADC_SAMPLES = 16;

// Pila: divisor 100k/100k entre el + de la pila (después de SW1, = OUT+ del
// TP4056) y GND -> el pin ve Vbat/2.
// GPIO35 es sólo entrada y pertenece al ADC1 (ADC2 no funciona con WiFi).
inline constexpr int BATTERY_ADC_PIN = 35;
inline constexpr float BATTERY_DIVIDER_RATIO = 2.0F;  // (R1 + R2) / R2

// Ajuste fino por placa: medir la pila con un multímetro y poner
// tensión_multímetro / battery_v_publicado. 1.0 = sin corrección.
inline constexpr float BATTERY_CALIBRATION = 1.0F;

// Panel (opcional): divisor 100k/47k después del diodo 1N5819 -> el pin ve
// Vpanel * 0,32. Poner en true sólo si el divisor está soldado.
inline constexpr bool PANEL_SENSE_ENABLED = false;
inline constexpr int PANEL_ADC_PIN = 32;
inline constexpr float PANEL_DIVIDER_RATIO = (100.0F + 47.0F) / 47.0F;
inline constexpr float PANEL_CALIBRATION = 1.0F;

// Umbrales de la pila (V). El DW01A del TP4056 corta recién a ~2,5 V; estos
// umbrales actúan mucho antes para cuidar la celda y avisar a tiempo.
//   ok        >= 3,60 V
//   low       <  3,60 V  -> revisar; si no se recupera con el sol, cargar.
//   critical  <  3,40 V  -> cargar manualmente; el nodo entra en reposo.
//   sale de critical recién cuando supera 3,55 V (histéresis).
inline constexpr PowerLogic::Thresholds BATTERY_THRESHOLDS{
    2.50F,  // unknownBelowV: menos que esto no es una pila conectada.
    3.60F,  // lowV
    3.40F,  // criticalV
    3.55F,  // recoverV
    0.05F,  // hysteresisV para volver de low a ok (3,65 V).
};

// En estado critical el ESP32 publica el aviso y duerme este tiempo antes de
// volver a medir. Evita reinicios en cadena por brownout y baja mucho el
// consumo: el chip queda en microamperes, aunque una DevKit completa (LED de
// encendido, regulador AMS1117, chip USB y el MT3608) sigue consumiendo
// algunos mA.
inline constexpr uint64_t CRITICAL_SLEEP_US = 30ULL * 60ULL * 1'000'000ULL;

// Tiempo máximo que espera WiFi + MQTT para entregar el aviso crítico antes
// de dormir igual.
inline constexpr uint32_t CRITICAL_PUBLISH_TIMEOUT_MS = 30'000;

// Por debajo de esta tensión ni siquiera se enciende el WiFi (cada intento
// consume picos de ~250 mA): se vuelve a dormir directamente. En Grafana se
// ve como "sin datos" con la última lectura en critical.
inline constexpr float CRITICAL_SILENT_BELOW_V = 3.30F;

}  // namespace AppConfig
