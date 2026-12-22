# Smart School Attendance System

Offline-first, camera-assisted attendance terminal prototype targeting ARM64 Linux under QEMU first, then physical embedded Linux hardware.

## Directory Layout

- `docs/` — Project brief baseline, architecture notes, requirements, QEMU setup, and Phase 0 environment report.
- `device/` — C11 attendance/edge application (`include/`, `src/`, `tests/`, `Makefile`).
- `backend/` — Python + FastAPI backend service and tests.
- `dashboard/` — Simple HTML, CSS, and JavaScript dashboard.
- `scripts/` — Reproducible setup, build, and QEMU launch scripts.
- `vm/` — Local ARM64 QEMU kernels, rootfs images, and disk overlays (**ignored by git**).
- `data/` — Local runtime data: SQLite databases (`data/db/`), synthetic sample inputs (`data/samples/`), and logs (`data/logs/`) (**ignored by git**).

## Version Control & Privacy Rules

- Do **not** commit real student photos, personal records, biometric templates, API keys, credentials, or `.env` files.
- Keep large VM images (`vm/`) and mutable runtime SQLite databases/logs (`data/`) outside git history.
- Use only synthetic demo records during development.

## Phases

- [x] Phase 0 — Environment verification (`docs/environment.md`)
- [x] Phase 1 — QEMU ARM64 Linux boot (`scripts/run-qemu.sh`, `docs/qemu-setup.md`)
- [x] Phase 2 — C application skeleton (`device/`, `scripts/pack-guest-app.sh`)
- [x] Phase 3 — Student and attendance workflow (SQLite)
- [x] Phase 4 — Offline synchronization (FastAPI + idempotent `event_id`)
- [x] Phase 5 — Dashboard (`dashboard/`, served at `/` by FastAPI)
- [x] Phase 6 — Recognition adapter (`recognition_backend_t` vtable + mock/manifest adapter)
- [ ] Phase 7 — Physical hardware feasibility
