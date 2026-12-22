#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
VM_DIR="${VM_DIR:-$REPO_ROOT/vm}"
DATA_IMG="${DATA_IMG:-$VM_DIR/data.img}"
SIZE_MB="${SIZE_MB:-32}"

if [ -f "$DATA_IMG" ] && [ "${FORCE:-0}" != "1" ]; then
  echo "Persistent disk already exists at $DATA_IMG (set FORCE=1 to recreate)."
  exit 0
fi

mkdir -p "$VM_DIR"
truncate -s "${SIZE_MB}M" "$DATA_IMG"
/usr/sbin/mkfs.ext4 -F -L ssa_data "$DATA_IMG" >/dev/null
echo "Created ${SIZE_MB}M ext4 persistent disk at $DATA_IMG (label: ssa_data)"
ls -lh "$DATA_IMG"
