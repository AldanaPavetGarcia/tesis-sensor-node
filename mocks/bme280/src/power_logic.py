"""Réplica en Python de firmware/esp32-bme280/include/PowerLogic.h.

Mantener ambos archivos alineados: los umbrales y la curva deben dar los
mismos estados en el mock y en el ESP32 real.
"""

from dataclasses import dataclass
import math

STATE_OK = "ok"
STATE_LOW = "low"
STATE_CRITICAL = "critical"
STATE_UNKNOWN = "unknown"


@dataclass(frozen=True)
class Thresholds:
    unknown_below_v: float = 2.50
    low_v: float = 3.60
    critical_v: float = 3.40
    recover_v: float = 3.55
    hysteresis_v: float = 0.05


DEFAULT_THRESHOLDS = Thresholds()

# (tensión, %) de una celda Li-ion 18650; igual que en el firmware.
_CURVE = (
    (3.00, 0), (3.30, 5), (3.50, 15), (3.60, 25), (3.70, 45),
    (3.80, 60), (3.90, 72), (4.00, 84), (4.10, 93), (4.20, 100),
)


def next_state(previous: str, voltage: float, t: Thresholds = DEFAULT_THRESHOLDS) -> str:
    if math.isnan(voltage) or voltage < t.unknown_below_v:
        return STATE_UNKNOWN

    if previous == STATE_CRITICAL:
        if voltage < t.recover_v:
            return STATE_CRITICAL
        return STATE_OK if voltage >= t.low_v + t.hysteresis_v else STATE_LOW

    if voltage < t.critical_v:
        return STATE_CRITICAL

    if previous == STATE_LOW:
        return STATE_OK if voltage >= t.low_v + t.hysteresis_v else STATE_LOW

    return STATE_LOW if voltage < t.low_v else STATE_OK


def battery_percent(voltage: float) -> int:
    if math.isnan(voltage) or voltage <= _CURVE[0][0]:
        return 0
    if voltage >= _CURVE[-1][0]:
        return 100
    for (v0, p0), (v1, p1) in zip(_CURVE, _CURVE[1:]):
        if voltage <= v1:
            ratio = (voltage - v0) / (v1 - v0)
            # Igual que el firmware: redondeo a medio hacia arriba.
            return int(p0 + ratio * (p1 - p0) + 0.5)
    return 100


def voltage_for_percent(pct: float) -> float:
    """Inversa de la curva: tensión en reposo para un estado de carga."""
    pct = max(0.0, min(100.0, pct))
    for (v0, p0), (v1, p1) in zip(_CURVE, _CURVE[1:]):
        if pct <= p1:
            ratio = (pct - p0) / (p1 - p0)
            return v0 + ratio * (v1 - v0)
    return _CURVE[-1][0]
