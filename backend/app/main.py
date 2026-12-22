import hmac
from pathlib import Path
from datetime import datetime, timezone
from typing import List, Optional
from zoneinfo import ZoneInfo

from fastapi import Depends, FastAPI, Header, HTTPException, Query, status
from fastapi.responses import FileResponse
from fastapi.staticfiles import StaticFiles

from .config import Settings, load_settings
from .db import get_conn, init_db, utc_now_iso
from .schemas import (
    AttendanceEventOut,
    RejectedItem,
    StudentCreate,
    StudentOut,
    SyncBatchIn,
    SyncBatchOut,
    SyncSummaryOut,
)


def _format_local(utc_iso: str, tz_name: str) -> str:
    dt = datetime.fromisoformat(utc_iso.replace("Z", "+00:00")).astimezone(timezone.utc)
    return dt.astimezone(ZoneInfo(tz_name)).strftime("%Y-%m-%d %H:%M:%S %Z")


def _parse_utc_strict(utc_iso: str) -> datetime:
    if not utc_iso.endswith("Z"):
        raise ValueError("timestamp must end with 'Z' (UTC ISO-8601)")
    return datetime.fromisoformat(utc_iso.replace("Z", "+00:00")).astimezone(timezone.utc)


def create_app(settings_override: Optional[Settings] = None) -> FastAPI:
    app = FastAPI(title="Smart School Attendance API", version="0.5.0")
    cfg = settings_override or load_settings()
    app.state.settings = cfg
    init_db(cfg.db_path)

    def require_api_key(x_api_key: Optional[str] = Header(default=None, alias="X-API-Key")) -> None:
        expected = app.state.settings.api_key
        if not expected:
            raise HTTPException(
                status_code=status.HTTP_503_SERVICE_UNAVAILABLE,
                detail="Server API key is not configured (set SSA_API_KEY)",
            )
        if not x_api_key or not hmac.compare_digest(x_api_key, expected):
            raise HTTPException(
                status_code=status.HTTP_401_UNAUTHORIZED,
                detail="Invalid or missing X-API-Key",
            )

    @app.get("/health")
    def health() -> dict:
        return {"status": "ok", "version": "0.4.0"}

    @app.post("/api/v1/students", response_model=StudentOut, dependencies=[Depends(require_api_key)])
    def upsert_student(payload: StudentCreate) -> StudentOut:
        now = utc_now_iso()
        with get_conn(app.state.settings.db_path) as conn:
            conn.execute(
                """
                INSERT INTO students (student_id, admission_number, display_name, class_name, active_status, updated_at)
                VALUES (?, ?, ?, ?, ?, ?)
                ON CONFLICT(student_id) DO UPDATE SET
                    admission_number = excluded.admission_number,
                    display_name = excluded.display_name,
                    class_name = excluded.class_name,
                    active_status = excluded.active_status,
                    updated_at = excluded.updated_at
                """,
                (
                    payload.student_id,
                    payload.admission_number or "",
                    payload.display_name,
                    payload.class_name,
                    1 if payload.active_status else 0,
                    now,
                ),
            )
            conn.commit()
        return StudentOut(
            student_id=payload.student_id,
            admission_number=payload.admission_number or "",
            display_name=payload.display_name,
            class_name=payload.class_name,
            active_status=payload.active_status,
            updated_at=now,
        )

    @app.get("/api/v1/students", response_model=List[StudentOut])
    def list_students(include_inactive: bool = False) -> List[StudentOut]:
        sql = (
            "SELECT student_id, admission_number, display_name, class_name, active_status, updated_at "
            "FROM students ORDER BY student_id ASC"
            if include_inactive
            else "SELECT student_id, admission_number, display_name, class_name, active_status, updated_at "
            "FROM students WHERE active_status = 1 ORDER BY student_id ASC"
        )
        with get_conn(app.state.settings.db_path) as conn:
            rows = conn.execute(sql).fetchall()
        return [
            StudentOut(
                student_id=r["student_id"],
                admission_number=r["admission_number"],
                display_name=r["display_name"],
                class_name=r["class_name"],
                active_status=bool(r["active_status"]),
                updated_at=r["updated_at"],
            )
            for r in rows
        ]

    @app.post(
        "/api/v1/attendance/sync",
        response_model=SyncBatchOut,
        dependencies=[Depends(require_api_key)],
    )
    def sync_attendance(batch: SyncBatchIn) -> SyncBatchOut:
        acknowledged: List[str] = []
        accepted = 0
        duplicates = 0
        rejected: List[RejectedItem] = []
        now = utc_now_iso()

        with get_conn(app.state.settings.db_path) as conn:
            for ev in batch.events:
                try:
                    _parse_utc_strict(ev.event_timestamp_utc)
                except ValueError as exc:
                    rejected.append(RejectedItem(event_id=ev.event_id, reason=str(exc)))
                    continue

                cur = conn.execute(
                    """
                    INSERT OR IGNORE INTO attendance_events
                    (event_id, student_id, event_timestamp_utc, event_type, recognition_method, device_id, received_at_utc)
                    VALUES (?, ?, ?, ?, ?, ?, ?)
                    """,
                    (
                        ev.event_id,
                        ev.student_id,
                        ev.event_timestamp_utc,
                        ev.event_type,
                        ev.recognition_method,
                        ev.device_id,
                        now,
                    ),
                )
                if cur.rowcount == 1:
                    accepted += 1
                else:
                    duplicates += 1
                # Both newly inserted and idempotent duplicate uploads are acknowledged safely
                acknowledged.append(ev.event_id)
            conn.commit()

        return SyncBatchOut(
            acknowledged_ids=acknowledged,
            accepted_count=accepted,
            duplicate_count=duplicates,
            rejected=rejected,
        )

    @app.get("/api/v1/attendance", response_model=List[AttendanceEventOut])
    def list_attendance(
        date: Optional[str] = Query(default=None, description="Filter by local date YYYY-MM-DD"),
        student_id: Optional[str] = Query(default=None),
        limit: int = Query(default=100, ge=1, le=500),
    ) -> List[AttendanceEventOut]:
        tz_name = app.state.settings.display_tz
        clauses = []
        params: list = []
        if student_id:
            clauses.append("student_id = ?")
            params.append(student_id)
        where = f"WHERE {' AND '.join(clauses)}" if clauses else ""
        sql = (
            "SELECT event_id, student_id, event_timestamp_utc, event_type, "
            "recognition_method, device_id, received_at_utc "
            f"FROM attendance_events {where} ORDER BY event_timestamp_utc DESC LIMIT ?"
        )
        params.append(limit)

        with get_conn(app.state.settings.db_path) as conn:
            rows = conn.execute(sql, params).fetchall()

        results: List[AttendanceEventOut] = []
        for r in rows:
            local_str = _format_local(r["event_timestamp_utc"], tz_name)
            if date and not local_str.startswith(date):
                continue
            results.append(
                AttendanceEventOut(
                    event_id=r["event_id"],
                    student_id=r["student_id"],
                    event_timestamp_utc=r["event_timestamp_utc"],
                    event_timestamp_local=local_str,
                    display_tz=tz_name,
                    event_type=r["event_type"],
                    recognition_method=r["recognition_method"],
                    device_id=r["device_id"],
                    received_at_utc=r["received_at_utc"],
                )
            )
        return results

    @app.get("/api/v1/sync/summary", response_model=SyncSummaryOut)
    def sync_summary() -> SyncSummaryOut:
        with get_conn(app.state.settings.db_path) as conn:
            row = conn.execute(
                """
                SELECT
                    COUNT(*) AS total_events,
                    COUNT(DISTINCT student_id) AS unique_students,
                    COUNT(DISTINCT device_id) AS unique_devices,
                    MAX(received_at_utc) AS last_received
                FROM attendance_events
                """
            ).fetchone()
        return SyncSummaryOut(
            total_events=int(row["total_events"]),
            unique_students=int(row["unique_students"]),
            unique_devices=int(row["unique_devices"]),
            last_received_at_utc=row["last_received"],
            display_tz=app.state.settings.display_tz,
        )

    dashboard_dir = Path(__file__).resolve().parents[2] / "dashboard"
    if dashboard_dir.is_dir():
        app.mount("/static", StaticFiles(directory=str(dashboard_dir)), name="static")

        @app.get("/", include_in_schema=False)
        def serve_dashboard() -> FileResponse:
            return FileResponse(str(dashboard_dir / "index.html"))

    return app


app = create_app()
