#pragma once

#include <Arduino.h>

#include "PowerReading.h"

// Mide la pila 18650 (y opcionalmente el panel solar) con el ADC1 del ESP32.
// Se usa ADC1 porque ADC2 no funciona mientras el WiFi está activo.
class PowerMonitor {
 public:
  void begin();

  // Toma una lectura promediada y actualiza el estado con histéresis.
  PowerReading read();

  PowerLogic::BatteryState state() const { return state_; }

  // Permite arrancar con el estado que quedó guardado antes de un deep sleep.
  void restoreState(PowerLogic::BatteryState state) { state_ = state; }

 private:
  static float readVolts(int pin, float dividerRatio, float calibration);

  PowerLogic::BatteryState state_ = PowerLogic::BatteryState::Unknown;
};
