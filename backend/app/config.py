import os
from dataclasses import dataclass


@dataclass(frozen=True)
class Settings:
    db_path: str
    api_key: str
    display_tz: str


def load_settings() -> Settings:
    return Settings(
        db_path=os.environ.get("SSA_BACKEND_DB", "data/db/server.db"),
        api_key=os.environ.get("SSA_API_KEY", ""),
        display_tz=os.environ.get("SSA_DISPLAY_TZ", "Asia/Kolkata"),
    )
