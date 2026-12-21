"""Simulación de la pila 18650 con carga solar.

Modelo deliberadamente simple (balance de mAh), pensado para probar el
dashboard y las alertas, no para predecir la autonomía real:

- Consumo constante del nodo medido del lado de la pila (LOAD_MA).
- Panel con curva senoidal entre el amanecer y el atardecer locales,
  atenuado por la nubosidad del día.
- Escenario de "días nublados": los primeros CLOUDY_DAYS días casi no hay
  carga, para ver cómo la pila pasa por low y critical.
- En critical el nodo "duerme" CRITICAL_SLEEP_MINUTES sin publicar, igual
  que el firmware.
"""

from __future__ import annotations

from dataclasses import dataclass
from datetime import datetime, timedelta, timezone
import math
import random

from . import power_logic


@dataclass(frozen=True)
class PowerReading:
    battery_v: float
    battery_pct: int
    battery_state: str
    panel_v: float | None


@dataclass(frozen=True)
class PowerSimConfig:
    capacity_mah: float = 2000.0
    initial_soc_pct: float = 80.0
    load_ma: float = 80.0
    sleep_ma: float = 10.0
    panel_w: float = 3.0
    panel_efficiency: float = 0.6  # pérdidas de orientación, diodo y TP4056
    charge_max_ma: float = 1000.0  # TP4056 con Rprog = 1,2 kΩ
    cloudy_days: int = 0
    critical_sleep_minutes: float = 30.0
    utc_offset_hours: float = -3.0  # Córdoba
    sunrise_h: float = 6.0
    sunset_h: float = 20.0
    panel_sense: bool = False


class PowerSimulator:
    def __init__(self, seed: int, config: PowerSimConfig, start: datetime) -> None:
        self._random = random.Random(seed)
        self._cfg = config
        self._charge_mah = config.capacity_mah * config.initial_soc_pct / 100.0
        self._state = power_logic.STATE_UNKNOWN
        self._sleep_until: datetime | None = None
        self._start_day = self._local(start).date()
        self._clouds_by_day: dict[object, float] = {}

    # -- helpers -------------------------------------------------------------

    def _local(self, value: datetime) -> datetime:
        return value.astimezone(timezone(timedelta(hours=self._cfg.utc_offset_hours)))

    def _cloud_cover(self, local: datetime) -> float:
        day = local.date()
        if day not in self._clouds_by_day:
            day_index = (day - self._start_day).days
            if day_index < self._cfg.cloudy_days:
                cover = self._random.uniform(0.85, 1.0)
            else:
                cover = self._random.choice((0.0, 0.1, 0.2, 0.4, 0.7))
            self._clouds_by_day[day] = cover
        return self._clouds_by_day[day]

    def _sun_factor(self, local: datetime) -> float:
        hour = local.hour + local.minute / 60.0 + local.second / 3600.0
        cfg = self._cfg
        if not cfg.sunrise_h < hour < cfg.sunset_h:
            return 0.0
        return math.sin(math.pi * (hour - cfg.sunrise_h) / (cfg.sunset_h - cfg.sunrise_h))

    @property
    def soc_pct(self) -> float:
        return 100.0 * self._charge_mah / self._cfg.capacity_mah

    @property
    def sleeping(self) -> bool:
        return self._sleep_until is not None

    # -- simulación ----------------------------------------------------------

    def step(self, simulated_at: datetime, dt_seconds: float) -> PowerReading | None:
        """Avanza la simulación dt_seconds y devuelve la lectura a publicar.

        Devuelve None mientras el nodo está dormido por pila crítica.
        """
        cfg = self._cfg
        local = self._local(simulated_at)
        sun = self._sun_factor(local) * (1.0 - 0.85 * self._cloud_cover(local))
        vbat = power_logic.voltage_for_percent(self.soc_pct)

        panel_power_w = cfg.panel_w * sun * cfg.panel_efficiency
        charge_ma = min(cfg.charge_max_ma, 1000.0 * panel_power_w / max(vbat, 3.0))

        if self._sleep_until is not None and simulated_at >= self._sleep_until:
            self._sleep_until = None

        load_ma = cfg.sleep_ma if self._sleep_until is not None else cfg.load_ma
        hours = dt_seconds / 3600.0
        self._charge_mah += (charge_ma - load_ma) * hours
        self._charge_mah = max(0.0, min(cfg.capacity_mah, self._charge_mah))

        if self._sleep_until is not None:
            return None

        # Tensión medida: reposo + subida mientras carga + ruido del ADC.
        measured = power_logic.voltage_for_percent(self.soc_pct)
        measured += 0.08 * min(1.0, charge_ma / 500.0)
        measured += self._random.gauss(0.0, 0.004)
        measured = round(max(0.0, measured), 3)

        self._state = power_logic.next_state(self._state, measured)

        panel_v: float | None = None
        if cfg.panel_sense:
            panel_v = round(6.0 * min(1.0, sun * 4.0) + self._random.gauss(0.0, 0.03), 2)
            panel_v = max(0.0, panel_v)

        if self._state == power_logic.STATE_CRITICAL:
            self._sleep_until = simulated_at + timedelta(minutes=cfg.critical_sleep_minutes)

        return PowerReading(
            battery_v=measured,
            battery_pct=power_logic.battery_percent(measured),
            battery_state=self._state,
            panel_v=panel_v,
        )
