import os
import tempfile
from fastapi.testclient import TestClient

from app.config import Settings
from app.main import create_app


def _make_client():
    fd, path = tempfile.mkstemp(prefix="ssa_srv_", suffix=".db")
    os.close(fd)
    settings = Settings(db_path=path, api_key="test-key-only", display_tz="Asia/Kolkata")
    return TestClient(create_app(settings)), path


def test_health_and_auth():
    client, db_path = _make_client()
    try:
        assert client.get("/api/v1/auth/check").status_code == 401
        assert client.get("/api/v1/auth/check", headers={"X-API-Key": "wrong"}).status_code == 401
        assert client.get("/api/v1/auth/check", headers={"X-API-Key": "test-key-only"}).status_code == 200
        r = client.get("/health")
        assert r.status_code == 200
        assert r.json()["status"] == "ok"

        event = {
            "events": [
                {
                    "event_id": "11111111-1111-4111-8111-111111111111",
                    "student_id": "DEMO-001",
                    "event_timestamp_utc": "2026-12-22T03:30:00Z",
                    "event_type": "check_in",
                    "recognition_method": "manual_id",
                    "device_id": "term-01",
                }
            ]
        }
        assert client.post("/api/v1/attendance/sync", json=event).status_code == 401
        assert (
            client.post(
                "/api/v1/attendance/sync",
                json=event,
                headers={"X-API-Key": "wrong"},
            ).status_code
            == 401
        )
    finally:
        os.unlink(db_path)


def test_idempotent_sync_and_local_tz_display():
    client, db_path = _make_client()
    try:
        headers = {"X-API-Key": "test-key-only"}
        payload = {
            "events": [
                {
                    "event_id": "22222222-2222-4222-8222-222222222222",
                    "student_id": "DEMO-001",
                    "event_timestamp_utc": "2026-12-22T03:30:00Z",
                    "event_type": "check_in",
                    "recognition_method": "manual_id",
                    "device_id": "qemu-term-01",
                }
            ]
        }

        first = client.post("/api/v1/attendance/sync", json=payload, headers=headers)
        assert first.status_code == 200
        body1 = first.json()
        assert body1["accepted_count"] == 1
        assert body1["duplicate_count"] == 0
        assert body1["acknowledged_ids"] == ["22222222-2222-4222-8222-222222222222"]

        # Repeat upload must NOT create a second record
        second = client.post("/api/v1/attendance/sync", json=payload, headers=headers)
        assert second.status_code == 200
        body2 = second.json()
        assert body2["accepted_count"] == 0
        assert body2["duplicate_count"] == 1
        assert body2["acknowledged_ids"] == ["22222222-2222-4222-8222-222222222222"]

        records = client.get("/api/v1/attendance?date=2026-12-22").json()
        assert len(records) == 1
        assert "09:00:00 IST" in records[0]["event_timestamp_local"]

        summary = client.get("/api/v1/sync/summary").json()
        assert summary["total_events"] == 1
        assert summary["unique_devices"] == 1
    finally:
        os.unlink(db_path)


def test_student_upsert_and_reject_bad_timestamp():
    client, db_path = _make_client()
    try:
        headers = {"X-API-Key": "test-key-only"}
        st = client.post(
            "/api/v1/students",
            headers=headers,
            json={
                "student_id": "DEMO-001",
                "display_name": "Aarav Demo",
                "class_name": "5A",
                "admission_number": "ADM-001",
            },
        )
        assert st.status_code == 200
        students = client.get("/api/v1/students").json()
        assert len(students) == 1 and students[0]["student_id"] == "DEMO-001"

        too_short = {
            "events": [
                {
                    "event_id": "33333333-3333-4333-8333-333333333333",
                    "student_id": "DEMO-001",
                    "event_timestamp_utc": "2026-12-22 03:30:00",
                    "event_type": "check_in",
                    "recognition_method": "mock",
                    "device_id": "qemu-term-01",
                }
            ]
        }
        assert client.post("/api/v1/attendance/sync", json=too_short, headers=headers).status_code == 422

        bad = {
            "events": [
                {
                    "event_id": "33333333-3333-4333-8333-333333333333",
                    "student_id": "DEMO-001",
                    "event_timestamp_utc": "2026-12-22T03:30:00+05:30",
                    "event_type": "check_in",
                    "recognition_method": "mock",
                    "device_id": "qemu-term-01",
                }
            ]
        }
        res = client.post("/api/v1/attendance/sync", json=bad, headers=headers)
        assert res.status_code == 200
        body = res.json()
        assert body["accepted_count"] == 0
        assert body["acknowledged_ids"] == []
        assert len(body["rejected"]) == 1
    finally:
        os.unlink(db_path)


def test_dashboard_served():
    client, db_path = _make_client()
    try:
        r = client.get("/")
        assert r.status_code == 200
        assert "Smart School Attendance" in r.text
        assert client.get("/static/styles.css").status_code == 200
        assert client.get("/static/app.js").status_code == 200
    finally:
        os.unlink(db_path)


def test_student_patch_csv_and_devices():
    client, db_path = _make_client()
    try:
        headers = {"X-API-Key": "test-key-only"}
        client.post(
            "/api/v1/students",
            headers=headers,
            json={"student_id": "STU-10", "display_name": "=FORMULA", "class_name": "7A"},
        )
        patched = client.patch(
            "/api/v1/students/STU-10",
            headers=headers,
            json={"class_name": "7B", "active_status": False},
        )
        assert patched.status_code == 200
        assert patched.json()["class_name"] == "7B"
        assert patched.json()["active_status"] is False

        client.post(
            "/api/v1/attendance/sync",
            headers=headers,
            json={"events": [{
                "event_id": "44444444-4444-4444-8444-444444444444",
                "student_id": "STU-10",
                "event_timestamp_utc": "2026-12-22T04:00:00Z",
                "event_type": "check_in",
                "recognition_method": "teacher_confirm",
                "device_id": "gate-east-01",
            }]},
        )

        # Class filter joins student table
        filtered = client.get("/api/v1/attendance?class_name=7B").json()
        assert len(filtered) == 1 and filtered[0]["class_name"] == "7B"

        # CSV export neutralizes formula injection
        csv_resp = client.get("/api/v1/attendance/export.csv?class_name=7B")
        assert csv_resp.status_code == 200
        assert "'=FORMULA" in csv_resp.text

        # Device summary endpoint
        devs = client.get("/api/v1/sync/devices").json()
        assert len(devs) == 1 and devs[0]["device_id"] == "gate-east-01"
        assert devs[0]["event_count"] == 1
    finally:
        os.unlink(db_path)
