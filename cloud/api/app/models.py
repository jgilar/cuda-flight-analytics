from datetime import datetime
from typing import Annotated, Literal, Union

from pydantic import BaseModel, ConfigDict, Field, StringConstraints

USUARIO_RE = r"^[A-Za-z0-9_-]{1,64}$"
Usuario = Annotated[str, StringConstraints(pattern=USUARIO_RE)]
FaseLit = Literal["fase_01", "fase_02", "fase_03", "fase_04"]

MAX_MUESTRAS = 1000


class _Strict(BaseModel):
    model_config = ConfigDict(extra="forbid")


# Fase 01

class ParametrosFase01(_Strict):
    tipo_salida: Literal[1, -1]
    umbral_minutos: float


class MuestraHilo(_Strict):
    hilo_id: int
    retraso_minutos: float


class ResultadosFase01(_Strict):
    registros_total: int = Field(ge=0)
    muestras: list[MuestraHilo] = Field(max_length=MAX_MUESTRAS)
    truncado: bool


# Fase 02

class ParametrosFase02(_Strict):
    tipo_llegada: Literal[1, -1]
    umbral_minutos: float


class MuestraAvion(_Strict):
    matricula: str
    retraso_minutos: float


class ResultadosFase02(_Strict):
    aviones_total: int = Field(ge=0)
    muestras: list[MuestraAvion] = Field(max_length=MAX_MUESTRAS)
    truncado: bool


# Fase 03

class ParametrosFase03(_Strict):
    columna: Literal["RETRASO_SALIDA", "RETRASO_LLEGADA", "RETRASO_METEO"]
    operacion: Literal["max", "min"]


class ResultadosFase03(_Strict):
    valor_simple: int
    valor_basica: int
    valor_intermedia: int
    valor_reduccion: int
    coinciden: bool


# Fase 04

class ParametrosFase04(_Strict):
    tipo_aero: Literal["origen", "destino"]
    umbral_min_vuelos: int = Field(ge=0)


class EntradaRanking(_Strict):
    codigo: str
    ocurrencias: int = Field(ge=0)


class ResultadosFase04(_Strict):
    aeropuertos_unicos_total: int = Field(ge=0)
    aeropuertos_filtrados: int = Field(ge=0)
    ranking: list[EntradaRanking]


# Sobres (union discriminada por fase)

class SobreBase(_Strict):
    usuario: Usuario
    ts_cliente: datetime
    duracion_ms: int | None = Field(default=None, ge=0)


class SobreFase01(SobreBase):
    fase: Literal["fase_01"]
    parametros: ParametrosFase01
    resultados: ResultadosFase01


class SobreFase02(SobreBase):
    fase: Literal["fase_02"]
    parametros: ParametrosFase02
    resultados: ResultadosFase02


class SobreFase03(SobreBase):
    fase: Literal["fase_03"]
    parametros: ParametrosFase03
    resultados: ResultadosFase03


class SobreFase04(SobreBase):
    fase: Literal["fase_04"]
    parametros: ParametrosFase04
    resultados: ResultadosFase04


SobreEntrada = Annotated[
    Union[SobreFase01, SobreFase02, SobreFase03, SobreFase04],
    Field(discriminator="fase"),
]


# Salida

class EjecucionCreada(BaseModel):
    id: int
    ts_servidor: datetime


class EjecucionOut(BaseModel):
    id: int
    ts_servidor: datetime
    ts_cliente: datetime
    usuario: str
    fase: FaseLit
    duracion_ms: int | None
    ip_cliente: str | None
    parametros: dict
    resultados: dict


class PaginaEjecuciones(BaseModel):
    total: int
    page: int
    page_size: int
    items: list[EjecucionOut]
