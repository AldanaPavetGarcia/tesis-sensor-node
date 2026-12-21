from datetime import datetime, timedelta, timezone

import pytest

from src import power_logic as pl
from src.payload_builder import build_power_payload
from src.power_generator import PowerReading, PowerSimConfig, PowerSimulator

START = datetime(2026, 12, 21, 3, 0, tzinfo=timezone.utc)  # 00:00 en Córdoba


@pytest.mark.parametrize(
    ("previous", "voltage", "expected"),
    [
        (pl.STATE_UNKNOWN, 4.10, pl.STATE_OK),
        (pl.STATE_UNKNOWN, 3.50, pl.STATE_LOW),
        (pl.STATE_UNKNOWN, 3.35, pl.STATE_CRITICAL),
        (pl.STATE_OK, 0.0, pl.STATE_UNKNOWN),
        (pl.STATE_LOW, 3.62, pl.STATE_LOW),
        (pl.STATE_LOW, 3.66, pl.STATE_OK),
        (pl.STATE_CRITICAL, 3.54, pl.STATE_CRITICAL),
        (pl.STATE_CRITICAL, 3.56, pl.STATE_LOW),
        (pl.STATE_CRITICAL, 4.05, pl.STATE_OK),
    ],
)
def test_states_match_firmware(previous: str, voltage: float, expected: str) -> None:
    # Mismos casos que firmware/esp32-bme280/test/test_power_logic.
    assert pl.next_state(previous, voltage) == expected


def test_percent_matches_firmware() -> None:
    assert pl.battery_percent(2.9) == 0
    assert pl.battery_percent(3.65) == 35
    assert pl.battery_percent(3.70) == 45
    assert pl.battery_percent(4.30) == 100


def test_voltage_for_percent_is_inverse() -> None:
    for pct in (0, 15, 45, 72, 100):
        assert pl.battery_percent(pl.voltage_for_percent(pct)) == pct


def _run(config: PowerSimConfig, hours: float, seed: int = 1) -> list[PowerReading | None]:
    sim = PowerSimulator(seed, config, START)
    out: list[PowerReading | None] = []
    t = START
    for _ in range(int(hours * 60)):
        out.append(sim.step(t, 60.0))
        t += timedelta(minutes=1)
    return out


def test_cloudy_days_drain_battery_to_critical_and_sleep() -> None:
    readings = _run(PowerSimConfig(initial_soc_pct=60.0, cloudy_days=3), hours=48)

    states = [r.battery_state for r in readings if r is not None]
    assert pl.STATE_LOW in states
    assert pl.STATE_CRITICAL in states
    # Tras el aviso crítico hay silencio (deep sleep simulado).
    first_critical = next(
        i for i, r in enumerate(readings) if r and r.battery_state == pl.STATE_CRITICAL
    )
    assert readings[first_critical + 1] is None


def test_sunny_day_charges_battery() -> None:
    config = PowerSimConfig(initial_soc_pct=40.0, load_ma=30.0, cloudy_days=0)
    sim = PowerSimulator(3, config, START)
    t = START
    for _ in range(24 * 60):
        sim.step(t, 60.0)
        t += timedelta(minutes=1)
    assert sim.soc_pct > 40.0


def test_panel_voltage_only_when_sensed() -> None:
    noon = START + timedelta(hours=13)  # 13:00 local
    without = PowerSimulator(1, PowerSimConfig(), START).step(noon, 60.0)
    with_panel = PowerSimulator(1, PowerSimConfig(panel_sense=True), START).step(noon, 60.0)
    assert without is not None and without.panel_v is None
    assert with_panel is not None and with_panel.panel_v is not None
    assert with_panel.panel_v > 3.0


def test_power_payload_contract() -> None:
    payload = build_power_payload(
        node_id="lit-cordoba-01",
        schema_version="1.0",
        measured_at=START,
        reading=PowerReading(3.912, 73, "ok", None),
    )
    assert payload["producer"] == "power"
    assert payload["source"] == "mock"
    assert payload["timestamp"] == "2026-12-21T03:00:00Z"
    assert payload["metrics"] == {
        "battery_v": 3.912,
        "battery_pct": 73,
        "battery_state": "ok",
        "panel_v": None,
    }
