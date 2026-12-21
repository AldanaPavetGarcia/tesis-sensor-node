-- ============================================================
-- init_node_power.sql — DB: meteo_data
--
-- Energía del nodo meteorológico: pila 18650 y panel solar.
-- Se publica en MQTT como meteo/power/<node_id> (producer "power")
-- y lo persiste meteo_consumer.
--
-- Va en una tabla propia (y no en env_metrics) porque describe el
-- estado del equipo, no el ambiente: mezclarlo obligaría a agregar
-- columnas que siempre serían NULL en las filas meteorológicas.
--
-- Idempotente: en una base nueva lo ejecuta docker-entrypoint-initdb.d
-- después de init_meteo_data.sql; en una base existente se aplica a mano:
--
--   docker compose exec -T meteo_db \
--     psql -U meteo_app -d meteo_data < init_node_power.sql
-- ============================================================

CREATE EXTENSION IF NOT EXISTS timescaledb;

CREATE TABLE IF NOT EXISTS node_power (
    time            TIMESTAMPTZ  NOT NULL,
    node_id         VARCHAR(64)  NOT NULL,
    source          VARCHAR(16)  NOT NULL,

    battery_v       FLOAT8       NOT NULL,
    battery_pct     SMALLINT     NOT NULL,
    battery_state   VARCHAR(16)  NOT NULL,
    panel_v         FLOAT8,

    schema_version  VARCHAR(16)  NOT NULL,

    PRIMARY KEY (time, node_id, source),

    CONSTRAINT chk_power_source
        CHECK (source IN ('real', 'mock')),
    CONSTRAINT chk_power_battery_v
        CHECK (battery_v >= 0 AND battery_v <= 6),
    CONSTRAINT chk_power_battery_pct
        CHECK (battery_pct >= 0 AND battery_pct <= 100),
    CONSTRAINT chk_power_battery_state
        CHECK (battery_state IN ('ok', 'low', 'critical', 'unknown')),
    CONSTRAINT chk_power_panel_v
        CHECK (panel_v IS NULL OR (panel_v >= 0 AND panel_v <= 30))
);

SELECT create_hypertable(
    'node_power',
    'time',
    chunk_time_interval => INTERVAL '7 days',
    if_not_exists => TRUE
);

CREATE INDEX IF NOT EXISTS idx_power_node_time
    ON node_power (node_id, time DESC);

ALTER TABLE node_power SET (
    timescaledb.compress,
    timescaledb.compress_segmentby = 'node_id, source',
    timescaledb.compress_orderby = 'time DESC'
);

SELECT add_compression_policy(
    'node_power',
    INTERVAL '7 days',
    if_not_exists => TRUE
);

SELECT add_retention_policy(
    'node_power',
    INTERVAL '12 months',
    if_not_exists => TRUE
);

-- Último estado conocido de cada nodo. Lo usan el dashboard y las alertas.
CREATE OR REPLACE VIEW node_power_latest AS
SELECT DISTINCT ON (node_id, source)
    node_id,
    source,
    time,
    battery_v,
    battery_pct,
    battery_state,
    panel_v,
    now() - time AS age
FROM node_power
ORDER BY node_id, source, time DESC;
