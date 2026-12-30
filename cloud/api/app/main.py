import logging
from contextlib import asynccontextmanager

from fastapi import FastAPI
from fastapi.middleware.cors import CORSMiddleware

from .config import Settings, load_settings
from .db import create_pool
from .logging_setup import setup_logging
from .routes import ejecuciones, health

log = logging.getLogger("pl2.main")


@asynccontextmanager
async def lifespan(app: FastAPI):
    settings = load_settings()
    setup_logging(settings.log_level)
    log.info("arrancando api")
    app.state.settings = settings
    app.state.pool = await create_pool(settings)
    log.info("pool de postgres listo")
    try:
        yield
    finally:
        await app.state.pool.close()
        log.info("pool de postgres cerrado")


app = FastAPI(
    title="PL2 Aerolineas API",
    version="1.0.0",
    description=(
        "Backend FastAPI del PL2 (Paradigmas Avanzados de Programacion). "
        "Recibe los envios del cliente C++/CUDA y los expone al visor web."
    ),
    lifespan=lifespan,
    docs_url="/api/docs",
    redoc_url="/api/redoc",
    openapi_url="/api/openapi.json",
)


# CORS abierto por defecto (el visor es publico)
origenes = Settings().cors_origins
app.add_middleware(
    CORSMiddleware,
    allow_origins=origenes,
    allow_methods=["*"],
    allow_headers=["*"],
    allow_credentials=False,
)

app.include_router(health.router, prefix="/api")
app.include_router(ejecuciones.router, prefix="/api")
