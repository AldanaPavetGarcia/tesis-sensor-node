#pragma once

#include "PowerLogic.h"

struct PowerReading {
  float batteryV = 0.0F;
  int batteryPct = 0;
  PowerLogic::BatteryState state = PowerLogic::BatteryState::Unknown;

  bool panelMeasured = false;  // false si no hay divisor del panel instalado.
  float panelV = 0.0F;
};
