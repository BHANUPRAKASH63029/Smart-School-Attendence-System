import os
import sqlite3
from contextlib import contextmanager
from datetime import datetime, timezone
from typing import Iterator


def utc_now_iso() -> str:
    return datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def init_db(db_path: str) -> None:
    parent = os.path.dirname(os.path.abspath(db_path))
    if parent:
        os.makedirs(parent, exist_ok=True)
    with sqlite3.connect(db_path) as conn:
        conn.execute("PRAGMA foreign_keys = ON;")
        conn.execute("PRAGMA journal_mode = DELETE;")
        conn.execute("PRAGMA synchronous = FULL;")
        conn.executescript(
            """
            CREATE TABLE IF NOT EXISTS students (
                student_id TEXT PRIMARY KEY,
                admission_number TEXT NOT NULL DEFAULT '',
                display_name TEXT NOT NULL,
                class_name TEXT NOT NULL,
                active_status INTEGER NOT NULL DEFAULT 1 CHECK (active_status IN (0, 1)),
                updated_at TEXT NOT NULL
            );

            CREATE TABLE IF NOT EXISTS attendance_events (
                event_id TEXT PRIMARY KEY,
                student_id TEXT NOT NULL,
                event_timestamp_utc TEXT NOT NULL,
                event_type TEXT NOT NULL CHECK (event_type IN ('check_in', 'check_out')),
                recognition_method TEXT NOT NULL,
                device_id TEXT NOT NULL,
                received_at_utc TEXT NOT NULL
            );

            CREATE INDEX IF NOT EXISTS idx_srv_events_ts
                ON attendance_events(event_timestamp_utc DESC);
            CREATE INDEX IF NOT EXISTS idx_srv_events_student
                ON attendance_events(student_id);
            """
        )
        conn.commit()


@contextmanager
def get_conn(db_path: str) -> Iterator[sqlite3.Connection]:
    conn = sqlite3.connect(db_path, timeout=5.0)
    conn.row_factory = sqlite3.Row
    try:
        yield conn
    finally:
        conn.close()
