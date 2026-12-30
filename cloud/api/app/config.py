import os
from dataclasses import dataclass, field


def _csv(name: str, default: str) -> list[str]:
    raw = os.environ.get(name, default)
    return [x.strip() for x in raw.split(",") if x.strip()]


@dataclass(frozen=True)
class Settings:
    pg_host: str = field(default_factory=lambda: os.environ.get("POSTGRES_HOST", "postgres"))
    pg_port: int = field(default_factory=lambda: int(os.environ.get("POSTGRES_PORT", "5432")))
    pg_db: str = field(default_factory=lambda: os.environ.get("POSTGRES_DB", "pl2"))
    pg_user: str = field(default_factory=lambda: os.environ.get("POSTGRES_USER", "pl2"))
    pg_password: str = field(default_factory=lambda: os.environ.get("POSTGRES_PASSWORD", ""))
    cors_origins: list[str] = field(default_factory=lambda: _csv("CORS_ORIGINS", "*"))
    log_level: str = field(default_factory=lambda: os.environ.get("LOG_LEVEL", "INFO").upper())
    pool_min: int = field(default_factory=lambda: int(os.environ.get("PG_POOL_MIN", "2")))
    pool_max: int = field(default_factory=lambda: int(os.environ.get("PG_POOL_MAX", "10")))

    @property
    def dsn(self) -> str:
        return (
            f"postgresql://{self.pg_user}:{self.pg_password}"
            f"@{self.pg_host}:{self.pg_port}/{self.pg_db}"
        )


def load_settings() -> Settings:
    s = Settings()
    if not s.pg_password:
        raise RuntimeError("la variable de entorno POSTGRES_PASSWORD es obligatoria")
    return s
