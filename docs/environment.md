# Phase 0 — Environment Verification

Verified on 2026-12-22 (read-only checks, no system packages installed).

## Host Machine
- OS: Microsoft Windows 11 Home Single Language (10.0.26300, Build 26300)
- Architecture: AMD64
- CPU: AMD Ryzen 5 5500U with Radeon Graphics (6 cores / 12 logical)
- Usable RAM: 5.85 GB (Windows)
- Disk (`C:`): 248.95 GB free / 474.72 GB total

## WSL2 Environment
- WSL Version: WSL2 (default distro: `Ubuntu-24.04`)
- Distribution: Ubuntu 24.04.5 LTS (Noble Numbat)
- Kernel: `6.18.58.1-microsoft-standard-WSL2` (`x86_64`)
- RAM allocated: 3.8 GiB (3.4 GiB available at check time) + 12 GiB swap
- Virtual disk (`/`): 941 GB available / 1007 GB total

## Installed Toolchain (WSL2)
- `gcc` 13.3.0
- `aarch64-linux-gnu-gcc` 13.3.0
- `GNU Make` 4.3
- `git` 2.43.0
- `qemu-system-aarch64` 8.2.2
- `qemu-img`
- `qemu-efi-aarch64` 2024.02-2ubuntu0.10
- `libc6-arm64-cross` 2.39-0ubuntu8cross1
- `Python` 3.12.3
- `pkg-config`, `curl`

## Missing / Not Yet Checked (needed in later phases)
- `sqlite3` CLI, `libsqlite3-dev` (Phase 3; or bundle SQLite amalgamation)
- `libcurl4-openssl-dev` (Phase 4, if using libcurl for sync)
- `python3-pip` / `python3-venv` (Phase 4, not yet checked)
- `cmake` (not required; initial build uses `Makefile`)

## Resource Notes
- Because WSL2 has 3.8 GiB RAM, configure the QEMU ARM64 guest conservatively (e.g., `-m 512M`, `-nographic`).
