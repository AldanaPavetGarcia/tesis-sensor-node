#include "PowerMonitor.h"

#include "AppConfig.h"

void PowerMonitor::begin() {
  // 11 dB permite medir hasta ~3,1 V en el pin: con el divisor 1:2 la pila
  // llena (4,2 V) llega como 2,1 V.
  analogSetPinAttenuation(AppConfig::BATTERY_ADC_PIN, ADC_11db);

  if (AppConfig::PANEL_SENSE_ENABLED) {
    analogSetPinAttenuation(AppConfig::PANEL_ADC_PIN, ADC_11db);
  }
}

PowerReading PowerMonitor::read() {
  PowerReading reading;

  reading.batteryV = readVolts(AppConfig::BATTERY_ADC_PIN,
                               AppConfig::BATTERY_DIVIDER_RATIO,
                               AppConfig::BATTERY_CALIBRATION);
  reading.batteryPct = PowerLogic::batteryPercent(reading.batteryV);

  state_ = PowerLogic::nextState(state_, reading.batteryV,
                                 AppConfig::BATTERY_THRESHOLDS);
  reading.state = state_;

  if (AppConfig::PANEL_SENSE_ENABLED) {
    reading.panelMeasured = true;
    reading.panelV = readVolts(AppConfig::PANEL_ADC_PIN,
                               AppConfig::PANEL_DIVIDER_RATIO,
                               AppConfig::PANEL_CALIBRATION);
  }

  return reading;
}

float PowerMonitor::readVolts(int pin, float dividerRatio, float calibration) {
  // analogReadMilliVolts() aplica la calibración de fábrica del ADC (eFuse).
  // Se promedian varias muestras para filtrar el ruido de los picos del WiFi.
  uint32_t totalMv = 0;
  for (uint8_t i = 0; i < AppConfig::POWER_ADC_SAMPLES; ++i) {
    totalMv += analogReadMilliVolts(pin);
    delayMicroseconds(200);
  }

  const float pinVolts =
      static_cast<float>(totalMv) / AppConfig::POWER_ADC_SAMPLES / 1000.0F;
  return pinVolts * dividerRatio * calibration;
}
