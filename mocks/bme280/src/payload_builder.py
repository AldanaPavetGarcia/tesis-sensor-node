from datetime import datetime, timezone
from typing import Any

from .models import SensorReading
from .power_generator import PowerReading


def format_utc_timestamp(value: datetime) -> str:
    if value.tzinfo is None:
        raise ValueError("El timestamp debe incluir zona horaria.")
    return (
        value.astimezone(timezone.utc)
        .isoformat(timespec="seconds")
        .replace("+00:00", "Z")
    )


def build_measurement_payload(
    *,
    node_id: str,
    sensor_uid: str,
    schema_version: str,
    measured_at: datetime,
    reading: SensorReading,
) -> dict[str, Any]:
    return {
        "node_id": node_id,
        "timestamp": format_utc_timestamp(measured_at),
        "source": "mock",
        "producer": "bme280",
        "schema_version": schema_version,
        "metrics": {
            "temperature_c": reading.temperature_c,
            "humidity_pct": reading.humidity_pct,
            "pressure_hpa": reading.pressure_hpa,
            "sensor_uid": sensor_uid,
        },
    }


def build_status_payload(*, node_id: str, status: str) -> dict[str, Any]:
    return {
        "node_id": node_id,
        "source": "mock",
        "producer": "bme280",
        "status": status,
    }


def build_power_payload(
    *,
    node_id: str,
    schema_version: str,
    measured_at: datetime,
    reading: PowerReading,
) -> dict[str, Any]:
    return {
        "node_id": node_id,
        "timestamp": format_utc_timestamp(measured_at),
        "source": "mock",
        "producer": "power",
        "schema_version": schema_version,
        "metrics": {
            "battery_v": reading.battery_v,
            "battery_pct": reading.battery_pct,
            "battery_state": reading.battery_state,
            "panel_v": reading.panel_v,
        },
    }
