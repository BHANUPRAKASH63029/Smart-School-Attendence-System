#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
DEST_DIR="$REPO_ROOT/device/third_party/sqlite"

SQLITE_YEAR="${SQLITE_YEAR:-2026}"
SQLITE_VER="${SQLITE_VER:-3550000}"
ZIP_NAME="sqlite-amalgamation-${SQLITE_VER}.zip"
URL="https://www.sqlite.org/${SQLITE_YEAR}/${ZIP_NAME}"

if [ -f "$DEST_DIR/sqlite3.c" ] && [ -f "$DEST_DIR/sqlite3.h" ]; then
  echo "SQLite amalgamation already present in $DEST_DIR"
  exit 0
fi

TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

echo "Downloading $URL ..."
curl -fsSL "$URL" -o "$TMP_DIR/$ZIP_NAME"

SHA256="$(sha256sum "$TMP_DIR/$ZIP_NAME" | awk '{print $1}')"
echo "Downloaded SHA-256: $SHA256"

unzip -q "$TMP_DIR/$ZIP_NAME" -d "$TMP_DIR"
mkdir -p "$DEST_DIR"
cp -p "$TMP_DIR/sqlite-amalgamation-${SQLITE_VER}/sqlite3.c" "$DEST_DIR/sqlite3.c"
cp -p "$TMP_DIR/sqlite-amalgamation-${SQLITE_VER}/sqlite3.h" "$DEST_DIR/sqlite3.h"
cp -p "$TMP_DIR/sqlite-amalgamation-${SQLITE_VER}/sqlite3ext.h" "$DEST_DIR/sqlite3ext.h"
echo "$SHA256  $ZIP_NAME" > "$DEST_DIR/SHA256SUM"

echo "Installed SQLite amalgamation into $DEST_DIR"
ls -lh "$DEST_DIR"
