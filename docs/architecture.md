# System Architecture

## Core Engineering Principle
Build a trustworthy, offline-first attendance system first; keep biometric recognition behind a replaceable adapter interface.

```
[Input: Sample / Laptop Webcam / Future CSI-USB Camera]
                          |
                          v
        [recognition_adapter (vtable interface)]
     mock-sample (Phase 6)  |  future ONNX/TFLite + liveness (Phase 7)
                          |  (candidate student_id, confidence, quality, liveness_checked)
                          v
        [attendance_manager]  <-- fallback: teacher_confirm / manual_id / rfid
          - active student check (student_manager)
          - duplicate-window suppression
          - UUID v4 event_id + UTC timestamp (time_manager)
                          |
                          v
        [storage_sqlite (synchronous=FULL, ext4 /dev/vda)]
          - persists BEFORE any sync attempt
                          |
                          v
        [sync_manager (POSIX HTTP/1.1 + X-API-Key + bounded backoff)]
          - marks synced ONLY after server acknowledges event_id
          - retains failed events safely on network outages
                          |
                          v
        [FastAPI Backend (INSERT OR IGNORE idempotency on event_id)]
          - stores UTC, displays Asia/Kolkata (IST)
                          |
                          v
        [Staff Dashboard (vanilla HTML/CSS/JS, local webcam preview)]
```

## Key Guarantees
- **Zero data loss offline:** events commit to SQLite with `journal_mode=DELETE` and `synchronous=FULL` before upload.
- **No duplicate records:** `event_id` (UUID v4 generated on device) is the server primary key (`INSERT OR IGNORE`).
- **Replaceable recognition:** `recognition_backend_t` vtable isolates model/camera details from attendance rules, DB, and sync.
- **Honest labeling & privacy:** mock outputs are always labeled `method="mock"` and `liveness_checked=0`. No raw photos or biometric templates are stored.
- **No hardcoded secrets:** API key comes from `SSA_API_KEY` env var on backend/device and stays in memory only on the dashboard.
