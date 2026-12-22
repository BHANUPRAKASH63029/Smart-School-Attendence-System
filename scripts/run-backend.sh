#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
BE_DIR="$REPO_ROOT/backend"

if [ -z "${SSA_API_KEY:-}" ]; then
  echo "ERROR: SSA_API_KEY environment variable is not set." >&2
  echo "Example: SSA_API_KEY=your-dev-secret ./scripts/run-backend.sh" >&2
  exit 1
fi

export SSA_BACKEND_DB="${SSA_BACKEND_DB:-$REPO_ROOT/data/db/server.db}"
export SSA_DISPLAY_TZ="${SSA_DISPLAY_TZ:-Asia/Kolkata}"
HOST="${HOST:-0.0.0.0}"
PORT="${PORT:-8000}"

echo "Starting Smart School Attendance API..."
echo "  URL: http://${HOST}:${PORT} (reachable from QEMU guest at http://10.0.2.2:${PORT})"
echo "  DB:  $SSA_BACKEND_DB"
echo "  TZ:  $SSA_DISPLAY_TZ"

cd "$BE_DIR"
exec "$BE_DIR/.venv/bin/uvicorn" app.main:app --host "$HOST" --port "$PORT"
