import json
from typing import Any, Protocol

from pydantic import ValidationError

from .mapper import meteo_row, power_row
from .models import EnvPayloadIn, PowerPayloadIn

POWER_TOPIC_PREFIX = "meteo/power/"


class InsertDB(Protocol):
    def insert(self, row: dict[str, Any]) -> None: ...

    def insert_power(self, row: dict[str, Any]) -> None: ...


class MessageProcessor:
    """Procesa mensajes MQTT meteorológicos.

    Retorna True cuando el mensaje puede ACKearse:
    - fue persistido correctamente; o
    - es inválido de forma permanente y reintentarlo no serviría.

    Retorna False cuando hubo una falla de DB potencialmente transitoria,
    para evitar confirmar el mensaje QoS 1.
    """

    def __init__(self, db: InsertDB) -> None:
        self._db = db

    def process(self, raw_payload: bytes | str, topic: str | None = None) -> bool:
        try:
            payload_dict = json.loads(raw_payload)
        except (json.JSONDecodeError, UnicodeDecodeError):
            print("[CONSUMER] JSON inválido; mensaje descartado.")
            return True

        if topic is not None and topic.startswith(POWER_TOPIC_PREFIX):
            return self._process_power(payload_dict)

        return self._process_meteo(payload_dict)

    def _process_meteo(self, payload_dict: Any) -> bool:
        try:
            payload = EnvPayloadIn.model_validate(payload_dict)
        except ValidationError as error:
            print(f"[CONSUMER] Payload meteorológico inválido: {error}")
            return True

        try:
            self._db.insert(meteo_row(payload))
        except Exception as error:
            print(f"[CONSUMER] Falló la persistencia en meteo_data: {error}")
            return False

        return True

    def _process_power(self, payload_dict: Any) -> bool:
        try:
            payload = PowerPayloadIn.model_validate(payload_dict)
        except ValidationError as error:
            print(f"[CONSUMER] Payload de energía inválido: {error}")
            return True

        if payload.metrics.battery_state in ("low", "critical"):
            print(
                f"[CONSUMER] Pila {payload.metrics.battery_state} en "
                f"{payload.node_id}: {payload.metrics.battery_v:.2f} V "
                f"({payload.metrics.battery_pct} %)."
            )

        try:
            self._db.insert_power(power_row(payload))
        except Exception as error:
            print(f"[CONSUMER] Falló la persistencia en node_power: {error}")
            return False

        return True
