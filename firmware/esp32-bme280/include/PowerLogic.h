#pragma once

// Lógica pura del control de energía: no depende de Arduino para poder
// probarla en la PC (pio test -e native).

namespace PowerLogic {

enum class BatteryState {
  Unknown,   // No hay pila medible (sin divisor, sin pila o sólo USB).
  Ok,
  Low,       // Conviene revisar: si no se recupera con el sol, cargar.
  Critical,  // Hay que cargar la pila manualmente.
};

struct Thresholds {
  float unknownBelowV;  // Por debajo, la lectura no corresponde a una pila.
  float lowV;           // Entrada al estado Low.
  float criticalV;      // Entrada al estado Critical.
  float recoverV;       // Salida de Critical (más alta que criticalV).
  float hysteresisV;    // Margen para volver de Low a Ok.
};

inline const char* stateName(BatteryState state) {
  switch (state) {
    case BatteryState::Ok:
      return "ok";
    case BatteryState::Low:
      return "low";
    case BatteryState::Critical:
      return "critical";
    case BatteryState::Unknown:
    default:
      return "unknown";
  }
}

// Calcula el próximo estado con histéresis para que una lectura que oscila
// cerca de un umbral no cambie de estado en cada medición.
inline BatteryState nextState(BatteryState previous, float voltage,
                              const Thresholds& t) {
  if (!(voltage >= t.unknownBelowV)) {  // También captura NaN.
    return BatteryState::Unknown;
  }

  if (previous == BatteryState::Critical) {
    if (voltage < t.recoverV) {
      return BatteryState::Critical;
    }
    return voltage >= t.lowV + t.hysteresisV ? BatteryState::Ok
                                             : BatteryState::Low;
  }

  if (voltage < t.criticalV) {
    return BatteryState::Critical;
  }

  if (previous == BatteryState::Low) {
    return voltage >= t.lowV + t.hysteresisV ? BatteryState::Ok
                                             : BatteryState::Low;
  }

  return voltage < t.lowV ? BatteryState::Low : BatteryState::Ok;
}

// Porcentaje aproximado de carga de una celda Li-ion 18650 a partir de su
// tensión en reposo/carga liviana. Es una estimación: sirve para tendencias,
// no como medidor exacto de capacidad.
inline int batteryPercent(float voltage) {
  struct Point {
    float v;
    int pct;
  };
  static constexpr Point curve[] = {
      {3.00F, 0},  {3.30F, 5},  {3.50F, 15}, {3.60F, 25}, {3.70F, 45},
      {3.80F, 60}, {3.90F, 72}, {4.00F, 84}, {4.10F, 93}, {4.20F, 100},
  };
  constexpr int count = sizeof(curve) / sizeof(curve[0]);

  if (!(voltage > curve[0].v)) {  // También captura NaN.
    return 0;
  }
  if (voltage >= curve[count - 1].v) {
    return 100;
  }

  for (int i = 1; i < count; ++i) {
    if (voltage <= curve[i].v) {
      const Point& a = curve[i - 1];
      const Point& b = curve[i];
      const float ratio = (voltage - a.v) / (b.v - a.v);
      return static_cast<int>(a.pct + ratio * (b.pct - a.pct) + 0.5F);
    }
  }
  return 100;
}

}  // namespace PowerLogic
