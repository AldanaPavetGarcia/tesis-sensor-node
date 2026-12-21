import json
from datetime import timezone

import pytest
from pydantic import ValidationError

from src.mapper import power_row
from src.models import PowerPayloadIn
from src.processor import MessageProcessor

POWER_TOPIC = "meteo/power/lit-cordoba-01"


class FakeDB:
    def __init__(self, error: Exception | None = None) -> None:
        self.error = error
        self.meteo: list[dict] = []
        self.power: list[dict] = []

    def insert(self, row: dict) -> None:
        if self.error is not None:
            raise self.error
        self.meteo.append(row)

    def insert_power(self, row: dict) -> None:
        if self.error is not None:
            raise self.error
        self.power.append(row)


def power_payload(**metrics: object) -> dict:
    base_metrics = {
        "battery_v": 3.912,
        "battery_pct": 73,
        "battery_state": "ok",
        "panel_v": None,
    }
    base_metrics.update(metrics)
    return {
        "node_id": "lit-cordoba-01",
        "timestamp": "2026-12-21T15:00:00-03:00",
        "source": "real",
        "producer": "power",
        "schema_version": "1.0",
        "metrics": base_metrics,
    }


def test_model_accepts_firmware_payload_and_normalizes_utc() -> None:
    payload = PowerPayloadIn.model_validate(power_payload())

    assert payload.timestamp.tzinfo == timezone.utc
    assert payload.timestamp.hour == 18
    assert payload.metrics.panel_v is None


def test_model_accepts_unknown_state_without_battery() -> None:
    payload = PowerPayloadIn.model_validate(
        power_payload(battery_v=0.0, battery_pct=0, battery_state="unknown")
    )

    assert payload.metrics.battery_state == "unknown"


@pytest.mark.parametrize(
    "metrics",
    [
        {"battery_state": "empty"},
        {"battery_pct": 120},
        {"battery_v": -0.1},
        {"temperature_c": 20.0},
    ],
)
def test_model_rejects_invalid_metrics(metrics: dict) -> None:
    with pytest.raises(ValidationError):
        PowerPayloadIn.model_validate(power_payload(**metrics))


def test_model_rejects_other_producer() -> None:
    payload = power_payload()
    payload["producer"] = "bme280"

    with pytest.raises(ValidationError):
        PowerPayloadIn.model_validate(payload)


def test_power_row_maps_columns() -> None:
    row = power_row(PowerPayloadIn.model_validate(power_payload(panel_v=5.4)))

    assert row["node_id"] == "lit-cordoba-01"
    assert row["source"] == "real"
    assert row["battery_v"] == 3.912
    assert row["battery_pct"] == 73
    assert row["battery_state"] == "ok"
    assert row["panel_v"] == 5.4
    assert row["schema_version"] == "1.0"


def test_power_topic_goes_to_node_power() -> None:
    db = FakeDB()

    should_ack = MessageProcessor(db).process(
        json.dumps(power_payload(battery_state="critical")), POWER_TOPIC
    )

    assert should_ack is True
    assert len(db.power) == 1
    assert db.meteo == []


def test_power_payload_on_sensor_topic_is_not_stored_as_power() -> None:
    db = FakeDB()

    should_ack = MessageProcessor(db).process(
        json.dumps(power_payload()), "meteo/sensor/lit-cordoba-01"
    )

    # Validado como meteorológico: rechazado y ACKeado.
    assert should_ack is True
    assert db.power == []
    assert db.meteo == []


def test_invalid_power_payload_is_acked_without_persisting() -> None:
    db = FakeDB()

    should_ack = MessageProcessor(db).process(
        json.dumps(power_payload(battery_state="empty")), POWER_TOPIC
    )

    assert should_ack is True
    assert db.power == []


def test_power_db_failure_is_not_acked() -> None:
    db = FakeDB(error=RuntimeError("db caída"))

    should_ack = MessageProcessor(db).process(
        json.dumps(power_payload()), POWER_TOPIC
    )

    assert should_ack is False
