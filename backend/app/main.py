import csv
import hmac
import io
from datetime import datetime, timezone
from pathlib import Path
from typing import List, Optional
from zoneinfo import ZoneInfo

from fastapi import Depends, FastAPI, Header, HTTPException, Query, status
from fastapi.responses import FileResponse, StreamingResponse
from fastapi.staticfiles import StaticFiles

from .config import Settings, load_settings
from .db import get_conn, init_db, utc_now_iso
from .schemas import (
    AttendanceEventOut,
    DeviceSummaryOut,
    RejectedItem,
    StudentCreate,
    StudentOut,
    StudentUpdate,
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


def _safe_csv_cell(value: str) -> str:
    """Neutralize spreadsheet formula injection (=, +, -, @) on CSV export."""
    if value and value[0] in ("=", "+", "-", "@", "\t", "\r"):
        return "'" + value
    return value


def create_app(settings_override: Optional[Settings] = None) -> FastAPI:
    app = FastAPI(title="Smart School Attendance API", version="0.6.0")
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

    def _query_attendance(
        date: Optional[str],
        student_id: Optional[str],
        class_name: Optional[str],
        method: Optional[str],
        limit: int,
    ) -> List[AttendanceEventOut]:
        tz_name = app.state.settings.display_tz
        clauses = []
        params: list = []
        if student_id:
            clauses.append("e.student_id = ?")
            params.append(student_id)
        if class_name:
            clauses.append("s.class_name = ?")
            params.append(class_name)
        if method:
            clauses.append("e.recognition_method = ?")
            params.append(method)
        where = f"WHERE {' AND '.join(clauses)}" if clauses else ""
        sql = (
            "SELECT e.event_id, e.student_id, COALESCE(s.display_name, '') AS display_name, "
            "COALESCE(s.class_name, '') AS class_name, e.event_timestamp_utc, e.event_type, "
            "e.recognition_method, e.device_id, e.received_at_utc "
            "FROM attendance_events e "
            "LEFT JOIN students s ON s.student_id = e.student_id "
            f"{where} ORDER BY e.event_timestamp_utc DESC LIMIT ?"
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
                    display_name=r["display_name"],
                    class_name=r["class_name"],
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

    @app.get("/health")
    def health() -> dict:
        return {"status": "ok", "version": "0.6.0"}

    @app.get("/api/v1/auth/check", dependencies=[Depends(require_api_key)])
    def auth_check() -> dict:
        return {"authenticated": True}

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

    @app.patch(
        "/api/v1/students/{student_id}",
        response_model=StudentOut,
        dependencies=[Depends(require_api_key)],
    )
    def update_student(student_id: str, payload: StudentUpdate) -> StudentOut:
        now = utc_now_iso()
        with get_conn(app.state.settings.db_path) as conn:
            row = conn.execute(
                "SELECT student_id, admission_number, display_name, class_name, active_status "
                "FROM students WHERE student_id = ?",
                (student_id,),
            ).fetchone()
            if not row:
                raise HTTPException(status_code=404, detail="Student not found")

            new_name = payload.display_name if payload.display_name is not None else row["display_name"]
            new_class = payload.class_name if payload.class_name is not None else row["class_name"]
            new_adm = payload.admission_number if payload.admission_number is not None else row["admission_number"]
            new_active = (
                (1 if payload.active_status else 0)
                if payload.active_status is not None
                else int(row["active_status"])
            )
            conn.execute(
                """
                UPDATE students
                SET display_name = ?, class_name = ?, admission_number = ?, active_status = ?, updated_at = ?
                WHERE student_id = ?
                """,
                (new_name, new_class, new_adm, new_active, now, student_id),
            )
            conn.commit()

        return StudentOut(
            student_id=student_id,
            admission_number=new_adm,
            display_name=new_name,
            class_name=new_class,
            active_status=bool(new_active),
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
        class_name: Optional[str] = Query(default=None),
        method: Optional[str] = Query(default=None),
        limit: int = Query(default=200, ge=1, le=1000),
    ) -> List[AttendanceEventOut]:
        return _query_attendance(date, student_id, class_name, method, limit)

    @app.get("/api/v1/attendance/export.csv")
    def export_attendance_csv(
        date: Optional[str] = Query(default=None),
        student_id: Optional[str] = Query(default=None),
        class_name: Optional[str] = Query(default=None),
        method: Optional[str] = Query(default=None),
    ) -> StreamingResponse:
        rows = _query_attendance(date, student_id, class_name, method, 1000)
        buf = io.StringIO()
        writer = csv.writer(buf)
        writer.writerow([
            "event_id",
            "student_id",
            "display_name",
            "class_name",
            "event_timestamp_local",
            "event_timestamp_utc",
            "event_type",
            "recognition_method",
            "device_id",
        ])
        for ev in rows:
            writer.writerow([
                _safe_csv_cell(ev.event_id),
                _safe_csv_cell(ev.student_id),
                _safe_csv_cell(ev.display_name),
                _safe_csv_cell(ev.class_name),
                _safe_csv_cell(ev.event_timestamp_local),
                _safe_csv_cell(ev.event_timestamp_utc),
                _safe_csv_cell(ev.event_type),
                _safe_csv_cell(ev.recognition_method),
                _safe_csv_cell(ev.device_id),
            ])
        buf.seek(0)
        filename = f"attendance-{date or 'all'}.csv"
        return StreamingResponse(
            iter([buf.getvalue()]),
            media_type="text/csv; charset=utf-8",
            headers={"Content-Disposition": f'attachment; filename="{filename}"'},
        )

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

    @app.get("/api/v1/sync/devices", response_model=List[DeviceSummaryOut])
    def list_devices() -> List[DeviceSummaryOut]:
        tz_name = app.state.settings.display_tz
        with get_conn(app.state.settings.db_path) as conn:
            rows = conn.execute(
                """
                SELECT
                    device_id,
                    COUNT(*) AS event_count,
                    MAX(event_timestamp_utc) AS last_event_utc,
                    MAX(received_at_utc) AS last_received_at_utc
                FROM attendance_events
                GROUP BY device_id
                ORDER BY last_received_at_utc DESC
                """
            ).fetchall()
        return [
            DeviceSummaryOut(
                device_id=r["device_id"],
                event_count=int(r["event_count"]),
                last_event_utc=r["last_event_utc"],
                last_event_local=_format_local(r["last_event_utc"], tz_name),
                last_received_at_utc=r["last_received_at_utc"],
            )
            for r in rows
        ]

    dashboard_dir = Path(__file__).resolve().parents[2] / "dashboard"
    if dashboard_dir.is_dir():
        app.mount("/static", StaticFiles(directory=str(dashboard_dir)), name="static")

        @app.get("/", include_in_schema=False)
        def serve_dashboard() -> FileResponse:
            return FileResponse(str(dashboard_dir / "index.html"))

    return app


app = create_app()
