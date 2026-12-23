# Control de energía del nodo meteorológico

## 1. Objetivo

El nodo funciona con una pila 18650 que se carga con un panel solar de 3 W.
Si hay varios días nublados, o si el panel no alcanza para lo que consume el
ESP32, la pila se descarga y alguien tiene que ir a cargarla a mano.

Este módulo resuelve tres cosas:

1. **Saber cuándo cargar la pila**: el ESP32 mide la tensión de la pila y la
   publica; Grafana la muestra y avisa con alertas.
2. **Proteger la pila**: por debajo de 3,40 V el ESP32 deja de trabajar y
   duerme, en vez de apagarse y reiniciarse en cadena.
3. **Dejar datos para el análisis**: la carga queda guardada junto a la
   nubosidad de Open-Meteo, así se puede ver si las descargas coinciden con
   días nublados.

## 2. Recorrido del dato

```text
Pila 18650 ── divisor 100k/100k ──> GPIO35 (ADC1) ──> ESP32
ESP32 ── Wi-Fi/MQTT ──> meteo/power/<node_id> ──> meteo_consumer ──> node_power
node_power ──> Grafana: dashboard "Energía del nodo" + alertas
```

## 3. Hardware

| Qué | Conexión | Nota |
|---|---|---|
| R1 100 kΩ | + de la pila después de SW1 (mismo punto que OUT+ y B+ del TP4056) → GPIO35 | Después del interruptor: con el nodo apagado no consume. |
| R2 100 kΩ | GPIO35 → GND | El pin ve la mitad de la tensión de la pila. |
| C3 100 nF (opcional) | GPIO35 → GND | Filtra el ruido del ADC. |
| Panel (opcional) | 100 kΩ + 47 kΩ después del diodo 1N5819 → GPIO32 | Sólo si se quiere medir el panel. Activar `PANEL_SENSE_ENABLED`. |

Se usan GPIO35 y GPIO32 porque pertenecen al **ADC1**. El ADC2 del ESP32 no
funciona mientras el Wi-Fi está encendido.

Con la pila llena (4,2 V) llegan 2,1 V al pin, dentro del rango del ADC con
atenuación de 11 dB. El divisor consume 4,2 V / 200 kΩ = 21 µA, que es
despreciable.

## 4. Comportamiento del firmware

Archivos: `PowerLogic.h` (lógica pura), `PowerMonitor.h/.cpp` (lectura del ADC)
y la integración en `main.cpp`.

Cada 60 s el ESP32 promedia 16 lecturas con `analogReadMilliVolts()` (que ya
usa la calibración de fábrica del ADC), multiplica por el divisor y por un
factor de calibración, y calcula el estado:

| Estado | Condición | Qué hace el nodo |
|---|---|---|
| `ok` | ≥ 3,60 V (vuelve desde `low` con ≥ 3,65 V) | Funciona normalmente. |
| `low` | < 3,60 V | Funciona normalmente y avisa: si no se recupera con el sol, cargar. |
| `critical` | < 3,40 V (sale recién con ≥ 3,55 V) | Publica el aviso, marca `sleeping_low_battery` en `meteo/status/` y duerme 30 min. |
| `critical` silencioso | < 3,30 V | Ni siquiera enciende el Wi-Fi: duerme directamente. |
| `unknown` | < 2,50 V | No hay pila medible (sin divisor o alimentado sólo por USB). No duerme nunca. |

Los márgenes entre umbrales (histéresis) evitan que una lectura que oscila
alrededor de un umbral cambie de estado en cada medición. El estado se guarda
en memoria RTC (`RTC_DATA_ATTR`) para que la histéresis se mantenga entre
despertares del deep sleep.

La primera lectura se toma **antes** de encender el Wi-Fi, porque con la radio
encendida la pila cae algunas décimas por el consumo.

El TP4056 con DW01A corta la pila recién a ~2,5 V. Los umbrales del firmware
actúan mucho antes para cuidar la celda y dar tiempo a cargarla.

### Calibración (una vez por placa)

1. Medir la pila con un multímetro, por ejemplo 3,92 V.
2. Ver el `battery_v` publicado (monitor serie o Grafana), por ejemplo 3,85 V.
3. Poner en `AppConfig.h`: `BATTERY_CALIBRATION = 3.92F / 3.85F` (≈ 1,018).

### Configuración (`include/AppConfig.h`)

| Constante | Valor | Para qué |
|---|---|---|
| `POWER_MONITOR_ENABLED` | `true` | `false` si el nodo no tiene el divisor soldado. |
| `BATTERY_ADC_PIN` | 35 | Pin del divisor de la pila. |
| `BATTERY_CALIBRATION` | 1.0 | Ajuste fino (ver arriba). |
| `PANEL_SENSE_ENABLED` | `false` | `true` si se soldó el divisor del panel en GPIO32. |
| `BATTERY_THRESHOLDS` | 3,60 / 3,40 / 3,55 V | Umbrales y salida de crítico. |
| `CRITICAL_SLEEP_US` | 30 min | Reposo en estado crítico. |
| `CRITICAL_SILENT_BELOW_V` | 3,30 V | Debajo de esto no enciende el Wi-Fi. |

## 5. Contrato MQTT

Tópico: `meteo/power/<node_id>`, QoS 1, sin retained. Mismo envelope que las
mediciones ambientales, con `producer = "power"`:

```json
{
  "node_id": "lit-cordoba-01",
  "timestamp": "2026-12-21T18:00:00Z",
  "source": "real",
  "producer": "power",
  "schema_version": "1.0",
  "metrics": {
    "battery_v": 3.912,
    "battery_pct": 73,
    "battery_state": "ok",
    "panel_v": null
  }
}
```

- `battery_pct` es una estimación por la curva de tensión de una celda Li-ion.
  Sirve para ver tendencias, no como medidor exacto de capacidad.
- `battery_state`: `ok`, `low`, `critical` o `unknown`.
- `panel_v`: `null` si el nodo no mide el panel.

Se eligió un tópico propio (y no `meteo/sensor/`) porque es el estado del
equipo, no una variable ambiental, y porque así no se mezcla con el contrato
del BME280 ni con el de Starlink.

Además, antes de dormir por pila crítica el nodo publica en
`meteo/status/<node_id>` (retained) el estado `sleeping_low_battery` y se
desconecta limpio: así el broker no dispara el LWT `offline` y se distingue un
nodo dormido a propósito de uno colgado.

## 6. Persistencia

`meteo_consumer` se suscribe también a `meteo/power/+`, valida el payload con
`PowerPayloadIn` (Pydantic, `extra="forbid"`) y lo guarda en la hypertable
`node_power` (`infrastructure/meteo-db/init_node_power.sql`):

- PK `(time, node_id, source)` + `ON CONFLICT DO NOTHING`: una reentrega QoS 1
  no duplica filas.
- Compresión a los 7 días y retención de 12 meses, igual que `env_metrics`.
- Vista `node_power_latest`: último estado de cada nodo y su antigüedad (`age`).

En una base **nueva** el script corre solo al iniciar el contenedor. En una
base **que ya existe** hay que aplicarlo una vez:

```bash
cd infrastructure/meteo-db
docker compose exec -T meteo_db psql -U meteo_app -d meteo_data < init_node_power.sql
docker compose restart meteo_consumer grafana
```

## 7. Grafana

Dashboard **"Energía del nodo"** (carpeta Tesis, `uid: node-power`), con un
selector `real` / `mock`:

- Estado de la pila (OK / BAJA / CRÍTICA: cargar la pila), tensión, carga
  estimada y tiempo desde el último dato.
- **Balance de las últimas 24 h**: si es negativo varios días seguidos, el panel
  no alcanza a reponer lo que consume el nodo.
- Tensión de la pila con los umbrales marcados, y del panel si se mide.
- **Carga de la pila vs. nubosidad** (Open-Meteo), para ver la relación con los
  días nublados.
- Historial de estados.

Alertas (`provisioning/alerting/power-alerts.yml`):

| Alerta | Cuándo | Severidad |
|---|---|---|
| Pila crítica, cargar manualmente | último estado `critical` | critical |
| Pila baja | `low` sostenido 1 h | warning |
| Nodo sin datos con la pila baja | > 40 min sin datos y último estado `low`/`critical` | critical |
| Panel sin tensión al mediodía | 11–15 h, `panel_v` < 1 V durante 30 min (sólo si se mide el panel) | warning |

Las alertas aparecen en Grafana > Alerting. Para que lleguen al celular, el
repo trae listo un contact point de Telegram que se activa con el token del
bot: ver [`alertas-telegram.md`](alertas-telegram.md).

## 8. Mock

El mock BME280 simula también la pila (`src/power_generator.py`), porque el
ESP32 real publica ambas cosas. Modelo de balance de mAh: consumo constante,
panel con curva solar de Córdoba atenuada por la nubosidad del día y reposo de
30 min en crítico (no publica nada, igual que el firmware).

Para ver la pila pasar por `low` y `critical` en pocos minutos:

```env
CLOUDY_DAYS=3
INITIAL_SOC_PCT=60
TIME_WARP_FACTOR=600
```

La lógica de estados está duplicada en `mocks/bme280/src/power_logic.py` y
`firmware/esp32-bme280/include/PowerLogic.h`; las pruebas de ambos usan los
mismos casos para que no se desalineen.

## 9. Pruebas

| Qué | Cómo |
|---|---|
| Lógica de estados y porcentaje (firmware) | `pio test -e native` en `firmware/esp32-bme280` |
| Compilación del firmware | `pio run` en `firmware/esp32-bme280` |
| Modelo, mapper, ruteo por tópico, ACK (consumer) | `python -m pytest -q` en `services/meteo_consumer` |
| Simulador y payload (mock) | `python -m pytest -q` en `mocks/bme280` |

Pruebas manuales sugeridas con el hardware:

1. Con fuente regulable en lugar de la pila: bajar de 4,0 a 3,3 V y verificar
   `ok → low → critical`, el estado `sleeping_low_battery` y el reposo.
2. Subir a 3,50 V: tiene que seguir en crítico; a 3,60 V tiene que pasar a `low`.
3. Comparar `battery_v` con un multímetro y calibrar.
4. Desconectar el divisor: tiene que publicar `unknown` y no dormir.

## 10. Límites y pendientes

- **Presupuesto de energía.** Con el Wi-Fi siempre encendido el nodo consume
  del orden de 80 mA del lado de la pila (≈ 1,9 Ah por día), mientras que un
  panel de 3 W en Córdoba entrega aproximadamente 2–2,5 Ah en un día de sol de
  verano y bastante menos en invierno o con nubes. Es decir: el balance queda
  justo o negativo. Este módulo **avisa** cuando falta energía, pero no la
  ahorra. Para que el nodo sea autónomo hace falta el deep sleep entre
  mediciones (decisión pendiente del equipo: afecta el heartbeat y el LWT).
- La pila Ultrafire "6800 mAh" tiene una capacidad real mucho menor
  (típicamente 1000–2000 mAh). El mock usa 2000 mAh por defecto.
- El porcentaje es aproximado: depende de la temperatura, del consumo en el
  momento y del envejecimiento de la celda.
- En deep sleep el chip consume microamperes, pero una DevKit completa (LED,
  regulador AMS1117, chip USB) y el MT3608 siguen consumiendo algunos mA.

## 11. Texto sugerido para los documentos del proyecto

**SRS (requerimiento funcional):** El nodo meteorológico deberá medir la
tensión de su batería cada 60 s, publicarla junto con un porcentaje estimado y
un estado (`ok`, `low`, `critical`, `unknown`) en `meteo/power/<node_id>`, y
entrar en reposo cuando la tensión baje de 3,40 V. El sistema deberá notificar
cuándo es necesaria una carga manual.

**ADR:** Tópico y tabla propios para la energía del nodo (`meteo/power/`,
`node_power`) en lugar de agregar columnas a `env_metrics`, porque describe el
estado del equipo y no el ambiente, y para no alterar el contrato existente.

**Plan de QA:** los casos de la sección 9 (prueba con fuente regulable,
histéresis, calibración con multímetro, divisor desconectado y alertas de
Grafana con el mock y `CLOUDY_DAYS=3`).
