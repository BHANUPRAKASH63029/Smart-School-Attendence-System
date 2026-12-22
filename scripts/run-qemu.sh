#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
VM_DIR="${VM_DIR:-$REPO_ROOT/vm}"

KERNEL="${KERNEL:-$VM_DIR/Image}"
INITRD="${INITRD:-$VM_DIR/initramfs.cpio.gz}"
DATA_IMG="${DATA_IMG:-$VM_DIR/data.img}"

if [ -n "${QEMU_BIN:-}" ]; then
  QEMU="$QEMU_BIN"
elif [ -x "$HOME/qemu9/bin/qemu-system-aarch64" ]; then
  QEMU="$HOME/qemu9/bin/qemu-system-aarch64"
else
  QEMU="$(command -v qemu-system-aarch64)"
fi

if [ ! -f "$KERNEL" ]; then
  echo "ERROR: ARM64 kernel not found at: $KERNEL" >&2
  exit 1
fi
if [ ! -f "$INITRD" ]; then
  echo "ERROR: initramfs not found at: $INITRD" >&2
  exit 1
fi

RAM_MB="${RAM_MB:-512}"
CPUS="${CPUS:-2}"
HOST_SSH_PORT="${HOST_SSH_PORT:-2222}"

ARGS=(
  -M virt
  -cpu cortex-a53
  -smp "$CPUS"
  -m "$RAM_MB"
  -nographic
  -kernel "$KERNEL"
  -initrd "$INITRD"
  -append "console=ttyAMA0 rdinit=/init loglevel=4"
)

# Attach user-mode networking (guest can reach host services via 10.0.2.2)
if [ "${NO_NET:-0}" != "1" ]; then
  ARGS+=(
    -netdev "user,id=net0,hostfwd=tcp::${HOST_SSH_PORT}-:22"
    -device "virtio-net-device,netdev=net0"
  )
fi

# Attach persistent ext4 disk automatically when present (used from Phase 3+)
if [ -f "$DATA_IMG" ]; then
  ARGS+=(
    -drive "file=$DATA_IMG,if=none,format=raw,id=data0"
    -device "virtio-blk-device,drive=data0"
  )
fi

echo "Starting ARM64 QEMU guest..."
echo "  QEMU:   $QEMU ($("$QEMU" --version | head -n 1))"
echo "  Kernel: $KERNEL"
echo "  Initrd: $INITRD"
echo "  RAM:    ${RAM_MB}M | CPUs: $CPUS"
echo "  Exit QEMU: press Ctrl-A, then X"
echo ""

exec "$QEMU" "${ARGS[@]}" "$@"
