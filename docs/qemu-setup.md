# Phase 1 — ARM64 QEMU Setup

## Boot Assets (stored locally in `vm/`, git-ignored)

Reused from local `~/rpi4-lab` (originals left untouched) and copied into `vm/` so this project remains self-contained:

- `vm/Image` (44 MB) — ARM64 Linux kernel (little-endian, 4K pages). Built-in drivers verified:
  - `CONFIG_ARM64=y`
  - `CONFIG_SERIAL_AMBA_PL011=y`, `CONFIG_SERIAL_AMBA_PL011_CONSOLE=y`
  - `CONFIG_BLK_DEV_INITRD=y`, `CONFIG_RD_GZIP=y`
  - `CONFIG_DEVTMPFS=y`, `CONFIG_DEVTMPFS_MOUNT=y`
  - `CONFIG_VIRTIO_BLK=y`, `CONFIG_VIRTIO_NET=y`, `CONFIG_VIRTIO_PCI=y`, `CONFIG_VIRTIO_MMIO=y`
  - `CONFIG_EXT4_FS=y`, `CONFIG_TMPFS=y`, `CONFIG_INET=y`
- `vm/initramfs.cpio.gz` (1.2 MB) — BusyBox 1.36.1 ARM64 rootfs with `/init` launching `/bin/sh`.

## QEMU Binary & Sizing

- Default launcher (`scripts/run-qemu.sh`) prefers `~/qemu9/bin/qemu-system-aarch64` (**QEMU 9.2.2**) and falls back to `/usr/bin/qemu-system-aarch64` (**QEMU 8.2.2**).
- Machine: `-M virt -cpu cortex-a53 -smp 2 -m 512M -nographic`
- Memory is kept at `512M` by default because WSL2 has `3.8 GiB` RAM on this machine.

## Usage

```bash
cd ~/smart-school-attendance
./scripts/run-qemu.sh
```

Useful environment overrides:
- `RAM_MB=1024 ./scripts/run-qemu.sh` — increase guest RAM.
- `NO_NET=1 ./scripts/run-qemu.sh` — boot without user-mode networking.
- `HOST_SSH_PORT=2223 ./scripts/run-qemu.sh` — change forwarded SSH port.
- `QEMU_BIN=/usr/bin/qemu-system-aarch64 ./scripts/run-qemu.sh` — force system QEMU 8.2.2.

### Exiting QEMU
Press **`Ctrl-A`**, release both keys, then press **`X`** (or run `poweroff -f` inside the guest).

## Networking Note
User-mode networking (`-netdev user`) is enabled by default with `virtio-net-device`. From inside the guest (once networking is brought up in later phases), the WSL2 host is reachable at `10.0.2.2`.

## Known Limitations (to address in Phase 2/3)
- The current `initramfs.cpio.gz` is ephemeral (RAM-only): files created inside `/` vanish on reboot. Phase 3 will add a persistent ext4 disk image (`vm/data.img`), which `scripts/run-qemu.sh` auto-attaches once created.
- The initramfs banner currently prints `"Raspberry Pi 4B (BCM2711) on QEMU!"` because it was reused from `~/rpi4-lab`; the actual QEMU machine is `virt` (`cortex-a53`).
- `initramfs` has no login prompt yet (`exec setsid cttyhack /bin/sh` drops directly into a root shell).
