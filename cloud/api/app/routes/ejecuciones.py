import logging
from datetime import datetime
from typing import Annotated

from fastapi import APIRouter, HTTPException, Query, Request, status
from pydantic import ValidationError

from .. import db
from ..models import EjecucionCreada, EjecucionOut, FaseLit, PaginaEjecuciones, SobreEntrada

router = APIRouter(tags=["ejecuciones"])
log = logging.getLogger("pl2.ejecuciones")


def extraer_ip_cliente(request: Request) -> str | None:
    # Si la peticion viene a traves de nginx, la IP real esta en X-Forwarded-For.
    xff = request.headers.get("x-forwarded-for")
    if xff:
        first = xff.split(",")[0].strip()
        if first:
            return first
    if request.client and request.client.host:
        return request.client.host
    return None


@router.post(
    "/ejecuciones",
    status_code=status.HTTP_201_CREATED,
    response_model=EjecucionCreada,
    summary="Guarda una ejecucion enviada por el cliente C++",
)
async def crear_ejecucion(request: Request) -> EjecucionCreada:
    raw = await request.json()
    try:
        from pydantic import TypeAdapter
        sobre = TypeAdapter(SobreEntrada).validate_python(raw)
    except ValidationError as exc:
        raise HTTPException(status_code=422, detail=exc.errors()) from exc

    ip_cliente = extraer_ip_cliente(request)
    pool = request.app.state.pool
    inserted = await db.insertar_ejecucion(
        pool,
        ts_cliente=sobre.ts_cliente,
        usuario=sobre.usuario,
        fase=sobre.fase,
        parametros=sobre.parametros.model_dump(mode="json"),
        resultados=sobre.resultados.model_dump(mode="json"),
        duracion_ms=sobre.duracion_ms,
        ip_cliente=ip_cliente,
    )
    log.info(f"ejecucion {inserted['id']} ({sobre.fase}) insertada desde {ip_cliente}")
    return EjecucionCreada(id=inserted["id"], ts_servidor=inserted["ts_servidor"])


@router.get(
    "/ejecuciones",
    response_model=PaginaEjecuciones,
    summary="Listado paginado con filtros y ordenacion opcionales",
)
async def listar_ejecuciones(
    request: Request,
    usuario: str | None = None,
    fase: FaseLit | None = None,
    ts_from: Annotated[datetime | None, Query(alias="from")] = None,
    ts_to: Annotated[datetime | None, Query(alias="to")] = None,
    sort: str = "ts_servidor:desc",
    page: int = Query(1, ge=1),
    page_size: int = Query(50, ge=1, le=200),
) -> PaginaEjecuciones:
    pool = request.app.state.pool
    try:
        total, items = await db.listar_ejecuciones(
            pool,
            usuario=usuario,
            fase=fase,
            ts_from=ts_from,
            ts_to=ts_to,
            sort=sort,
            page=page,
            page_size=page_size,
        )
    except ValueError as exc:
        raise HTTPException(status_code=422, detail=str(exc)) from exc
    return PaginaEjecuciones(
        total=total,
        page=page,
        page_size=page_size,
        items=[EjecucionOut(**row) for row in items],
    )


@router.get(
    "/ejecuciones/{ejecucion_id}",
    response_model=EjecucionOut,
    summary="Devuelve una ejecucion por su id",
)
async def obtener_ejecucion(ejecucion_id: int, request: Request) -> EjecucionOut:
    row = await db.obtener_ejecucion(request.app.state.pool, ejecucion_id)
    if row is None:
        raise HTTPException(status_code=404, detail="ejecucion no encontrada")
    return EjecucionOut(**row)
