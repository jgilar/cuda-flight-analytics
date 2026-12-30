import json
from datetime import datetime
from typing import Any

import asyncpg

from .config import Settings

COLUMNAS_ORDENABLES = frozenset({
    "ts_servidor", "ts_cliente", "usuario", "fase", "duracion_ms", "id"
})


async def _init_conn(conn: asyncpg.Connection) -> None:
    await conn.set_type_codec(
        "jsonb",
        encoder=json.dumps,
        decoder=json.loads,
        schema="pg_catalog",
        format="text",
    )


async def create_pool(settings: Settings) -> asyncpg.Pool:
    return await asyncpg.create_pool(
        host=settings.pg_host,
        port=settings.pg_port,
        database=settings.pg_db,
        user=settings.pg_user,
        password=settings.pg_password,
        min_size=settings.pool_min,
        max_size=settings.pool_max,
        init=_init_conn,
    )


async def insertar_ejecucion(
    pool: asyncpg.Pool,
    *,
    ts_cliente: datetime,
    usuario: str,
    fase: str,
    parametros: dict,
    resultados: dict,
    duracion_ms: int | None,
    ip_cliente: str | None,
) -> dict:
    sql = """
        INSERT INTO ejecuciones (ts_cliente, usuario, fase, parametros, resultados, duracion_ms, ip_cliente)
        VALUES ($1, $2, $3, $4::jsonb, $5::jsonb, $6, $7::inet)
        RETURNING id, ts_servidor
    """
    async with pool.acquire() as conn:
        row = await conn.fetchrow(
            sql, ts_cliente, usuario, fase, parametros, resultados, duracion_ms, ip_cliente
        )
    return {"id": row["id"], "ts_servidor": row["ts_servidor"]}


def _parsear_orden(sort: str) -> tuple[str, str]:
    if ":" in sort:
        col, direccion = sort.split(":", 1)
    else:
        col, direccion = sort, "desc"
    col = col.strip()
    direccion = direccion.strip().lower()
    if col not in COLUMNAS_ORDENABLES:
        raise ValueError(f"columna de ordenacion no permitida: {col}")
    if direccion not in ("asc", "desc"):
        raise ValueError(f"sentido de ordenacion no permitido: {direccion}")
    return col, direccion


async def listar_ejecuciones(
    pool: asyncpg.Pool,
    *,
    usuario: str | None,
    fase: str | None,
    ts_from: datetime | None,
    ts_to: datetime | None,
    sort: str,
    page: int,
    page_size: int,
) -> tuple[int, list[dict]]:
    col, direccion = _parsear_orden(sort)

    where: list[str] = []
    args: list[Any] = []
    if usuario is not None:
        args.append(usuario)
        where.append(f"usuario = ${len(args)}")
    if fase is not None:
        args.append(fase)
        where.append(f"fase = ${len(args)}")
    if ts_from is not None:
        args.append(ts_from)
        where.append(f"ts_servidor >= ${len(args)}")
    if ts_to is not None:
        args.append(ts_to)
        where.append(f"ts_servidor <= ${len(args)}")
    where_sql = ("WHERE " + " AND ".join(where)) if where else ""

    sql_count = f"SELECT count(*) FROM ejecuciones {where_sql}"
    offset = (page - 1) * page_size
    args_list = args + [page_size, offset]
    sql_list = (
        f"SELECT id, ts_servidor, ts_cliente, usuario, fase, "
        f"       duracion_ms, host(ip_cliente) AS ip_cliente, parametros, resultados "
        f"FROM ejecuciones {where_sql} "
        f"ORDER BY {col} {direccion} "
        f"LIMIT ${len(args) + 1} OFFSET ${len(args) + 2}"
    )

    async with pool.acquire() as conn:
        async with conn.transaction():
            total = await conn.fetchval(sql_count, *args)
            rows = await conn.fetch(sql_list, *args_list)

    items = [dict(r) for r in rows]
    return int(total or 0), items


async def obtener_ejecucion(pool: asyncpg.Pool, ejecucion_id: int) -> dict | None:
    sql = (
        "SELECT id, ts_servidor, ts_cliente, usuario, fase, "
        "       duracion_ms, host(ip_cliente) AS ip_cliente, parametros, resultados "
        "FROM ejecuciones WHERE id = $1"
    )
    async with pool.acquire() as conn:
        row = await conn.fetchrow(sql, ejecucion_id)
    return dict(row) if row else None
