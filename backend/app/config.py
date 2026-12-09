from __future__ import annotations

import os
from dataclasses import dataclass
from pathlib import Path


@dataclass(frozen=True)
class Settings:
    database_url: str = os.getenv("SSG_DATABASE_URL", "sqlite:///./backend/data/guardian.db")
    evidence_dir: Path = Path(os.getenv("SSG_EVIDENCE_DIR", "./backend/data/private-evidence"))
    session_ttl_seconds: int = int(os.getenv("SSG_SESSION_TTL_SECONDS", "28800"))
    device_max_body_bytes: int = int(os.getenv("SSG_DEVICE_MAX_BODY_BYTES", "65536"))
    evidence_max_bytes: int = int(os.getenv("SSG_EVIDENCE_MAX_BYTES", "524288"))
    max_state_age_seconds: int = int(os.getenv("SSG_MAX_STATE_AGE_SECONDS", "5"))
    cookie_secure: bool = os.getenv("SSG_COOKIE_SECURE", "true").lower() == "true"
    web_origin: str = os.getenv("SSG_WEB_ORIGIN", "https://localhost")
    bootstrap_username: str = os.getenv("SSG_BOOTSTRAP_USERNAME", "")
    bootstrap_password: str = os.getenv("SSG_BOOTSTRAP_PASSWORD", "")
    mqtt_host: str = os.getenv("SSG_MQTT_HOST", "")
    mqtt_port: int = int(os.getenv("SSG_MQTT_PORT", "8883"))
    mqtt_username: str = os.getenv("SSG_MQTT_USERNAME", "")
    mqtt_password: str = os.getenv("SSG_MQTT_PASSWORD", "")
    mqtt_ca_file: str = os.getenv("SSG_MQTT_CA_FILE", "")


def load_settings() -> Settings:
    return Settings()
