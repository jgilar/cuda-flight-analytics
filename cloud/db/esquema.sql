-- Esquema inicial de la base de datos del PL2.
-- Postgres ejecuta este fichero la primera vez que se inicializa,
-- es decir, cuando el volumen de datos esta vacio.

CREATE TABLE IF NOT EXISTS ejecuciones (
    id           BIGSERIAL    PRIMARY KEY,
    ts_servidor  TIMESTAMPTZ  NOT NULL DEFAULT now(),
    ts_cliente   TIMESTAMPTZ  NOT NULL,
    usuario      TEXT         NOT NULL,
    fase         TEXT         NOT NULL
                              CHECK (fase IN ('fase_01','fase_02','fase_03','fase_04')),
    parametros   JSONB        NOT NULL,
    resultados   JSONB        NOT NULL,
    duracion_ms  INTEGER,
    ip_cliente   INET
);

CREATE INDEX IF NOT EXISTS idx_ejecuciones_ts_servidor ON ejecuciones (ts_servidor DESC);
CREATE INDEX IF NOT EXISTS idx_ejecuciones_usuario     ON ejecuciones (usuario);
CREATE INDEX IF NOT EXISTS idx_ejecuciones_fase        ON ejecuciones (fase);
