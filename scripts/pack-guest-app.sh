#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
VM_DIR="${VM_DIR:-$REPO_ROOT/vm}"
APP_BIN="$REPO_ROOT/device/build/arm64/attendance-app"
BASE_INITRD="$VM_DIR/initramfs.cpio.gz"
OVERLAY_INITRD="$VM_DIR/app-overlay.cpio.gz"
DEV_INITRD="$VM_DIR/initramfs-dev.cpio.gz"

if [ ! -x "$APP_BIN" ]; then
  echo "ERROR: ARM64 binary not found at $APP_BIN (run 'make -C device arm64' first)" >&2
  exit 1
fi
if [ ! -f "$BASE_INITRD" ]; then
  echo "ERROR: base initramfs not found at $BASE_INITRD" >&2
  exit 1
fi

STAGE_DIR="$(mktemp -d)"
trap 'rm -rf "$STAGE_DIR"' EXIT

mkdir -p "$STAGE_DIR/usr/local/bin"
cp -p "$APP_BIN" "$STAGE_DIR/usr/local/bin/attendance-app"
chmod 755 "$STAGE_DIR/usr/local/bin/attendance-app"

cat <<'HELPER' > "$STAGE_DIR/usr/local/bin/mount-data.sh"
#!/bin/sh
set -eu
mkdir -p /mnt/data
if [ ! -b /dev/vda ]; then
  echo "ERROR: /dev/vda not found (run scripts/create-data-disk.sh before launching QEMU)" >&2
  exit 1
fi
if ! grep -q ' /mnt/data ' /proc/mounts; then
  mount -t ext4 /dev/vda /mnt/data
fi
mkdir -p /mnt/data/db /mnt/data/logs
echo "Mounted /dev/vda at /mnt/data"
HELPER
chmod 755 "$STAGE_DIR/usr/local/bin/mount-data.sh"

(
  cd "$STAGE_DIR"
  find . -print0 | cpio --null -o --format=newc 2>/dev/null | gzip -9 > "$OVERLAY_INITRD"
)

cat "$BASE_INITRD" "$OVERLAY_INITRD" > "$DEV_INITRD"
echo "Created $DEV_INITRD (base + /usr/local/bin/attendance-app + mount-data.sh)"
