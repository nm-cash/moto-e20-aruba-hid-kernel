# Moto E20 (`aruba`) — KernelSU v0.9.5 + USB HID Gadget + Air-Gapped Password Keychain

Custom kernel, reproducible build patches, and standalone loopback USB HID Keychain UI turning a bootloader-unlocked **Motorola Moto E20** (`aruba`, Unisoc UMS9230 / T606, eMMC, Android 11 `RONS31.267-94-14`) into an **air-gapped hardware USB keyboard password manager** powered by **KeePassDX**.

Built on top of:
- Official Motorola GPL kernel source: [`MotorolaMobilityLLC/kernel-sprd`](https://github.com/MotorolaMobilityLLC/kernel-sprd/releases/tag/MMI-RONS31.267-94-14) (`MMI-RONS31.267-94-14`, commit `3b4ca0fee2002a4940b0d9e86ebf8dac96eac418`)
- Bootloader unlock & ARMv7 KernelSU pairing work: [`daddyparodz/moto-e20-aruba-unlock`](https://github.com/daddyparodz/moto-e20-aruba-unlock)
- [`tiann/KernelSU`](https://github.com/tiann/KernelSU) (`v0.9.5`, commit `b766b98513b5a7eb33bc1c4a76b5702bf1288f07`)

---

## Verified Hardware Result (`XT2155-1`)

| Check | Hardware Result |
|---|---|
| Target device | Motorola Moto E20 **`XT2155-1`** (`aruba`, Unisoc UMS9230, eMMC, slot `_a`) |
| Firmware | `RONS31.267-94-14` (Android 11, ARM64 kernel + 32-bit `armeabi-v7a` userspace) |
| Kernel version & ABI | `4.14.199+-ab8ddaf SMP preempt mod_unload modversions aarch64`, `module_layout = 0x36aac43d` (exact stock module ABI parity) |
| Toolchain & hardening | Android Clang `r383902` (`LLVM b397f810...`), ThinLTO + CFI preserved |
| USB HID Gadget | `CONFIG_USB_F_HID=y`, `CONFIG_USB_CONFIGFS_F_HID=y` (`/dev/hidg0` enumerates as physical USB Boot Keyboard on host) |
| KernelSU v0.9.5 | Version `11872`, paired with `aruba-unlock` ARMv7 `manager.apk` (`0x02e8` / `aefd0002...`), `uid=0(root)`, `u:r:su:s0`, `CapEff=ffffffffffffffff` |
| 32/64-bit `sepolicy` fix | Native 32-bit `ksud sepolicy patch` works via `in_compat_syscall()` (`exit 0`, zero `sepol:` errors in `dmesg`) |
| Factory-reset resilience | Automatic `/data/adb/ksud` → `/system/bin/sh` fallback + built-in `/dev/hidg*` SELinux rules + full default shell capabilities |
| End-to-end Keychain test | KeePassDX Magikeyboard → `hid-keychaind` (`127.0.0.1:8787`, LATAM layout) → `/dev/hidg0` → Linux host (`-event-kbd`), exact symbol/case fidelity |

---

## What Makes v2 Clean and Reproducible

Compared to a bare `CONFIG_USB_CONFIGFS_F_HID=y` + KernelSU build, this v2 kernel incorporates four hardware-validated fixes specific to Moto E20 `aruba`:

1. **Exact Stock Config & Module ABI Parity ([`config/diff-vs-stock.patch`](config/diff-vs-stock.patch)):**
   Starts from the exact stock `IKCONFIG` (`E2A51353...`) adding only `CONFIG_USB_F_HID=y`, `CONFIG_USB_CONFIGFS_F_HID=y`, `CONFIG_KSU=y`, and `CONFIG_KSU_DEBUG=y`, preserving `LOCALVERSION="+-ab8ddaf"` and `module_layout=0x36aac43d` so all stock `/vendor/lib/modules/*.ko` load cleanly.
2. **Full Root Capabilities for `adb shell` from First Boot (`allowlist.c`):**
   Fixes `ksu_grant_root_to_shell()` to set `.version = KSU_APP_PROFILE_VER`, `.rp_config.use_default = true`, and copy `default_root_profile`, eliminating the `CapEff: 0000000000000000` trap on fresh boots/resets.
3. **32-bit Userspace / 64-bit Kernel `sepolicy` Compatibility (`selinux/rules.c`):**
   Adds `in_compat_syscall()` (`struct compat_sepol_data`) support to `handle_sepolicy()` so the 32-bit `armeabi-v7a` `ksud` binary can patch SELinux natively instead of failing with `KernelSU: sepol: copy src failed.`, and embeds `appdomain` → `device:chr_file` + `mlstrustedobject` rules directly in `apply_kernelsu_rules()`.
4. **Factory-Reset-Safe `su` Bootstrap (`sucompat.c`):**
   Uses `/data/adb/ksud` when present and transparently falls back to `/system/bin/sh` if `/data/adb/ksud` has been wiped by a factory reset, allowing one-command re-provisioning over ADB without re-entering BootROM.

---

## Repository Structure

- [`release/boot.img.xz`](release/boot.img.xz) — Hardware-verified v2 `boot.img` (decompress with `xz -dk`, verify against [`release/SHA256SUMS.txt`](release/SHA256SUMS.txt))
- [`patches/`](patches/) — Exact unified diffs against `kernel-sprd` (`MMI-RONS31.267-94-14`) and `KernelSU` (`v0.9.5`)
- [`config/`](config/) — Full `kernel.config` and exact diff vs stock
- [`hid-keychain/`](hid-keychain/) — Freestanding ARM64 static loopback-only (`127.0.0.1:8787`) web UI with XKB-verified **LATAM**, **ES**, and **US** USB HID scancode maps, configurable typing delay (`10/45/80 ms` for OS vs GRUB/UEFI/BIOS), and USB mode toggles (`HID+ADB` / `Solo HID (UEFI)` / `Forzar UFP` / `USB Stock`)
- [`device-scripts/`](device-scripts/) — ConfigFS gadget controller ([`setup-hid-gadget.sh`](device-scripts/setup-hid-gadget.sh)), minimal test typer ([`hid-type.sh`](device-scripts/hid-type.sh)), and legacy 64-bit SELinux helper ([`ksu-sepol64.c`](device-scripts/ksu-sepol64.c))
- [`scripts/`](scripts/) — Portable kernel build, Boot v2 lossless repacker + AVB signer, one-shot device provisioning ([`deploy-aruba-hid.sh`](scripts/deploy-aruba-hid.sh)), and reversible 3-tier off-grid debloat/hardening profile ([`aruba-offgrid-profile.sh`](scripts/aruba-offgrid-profile.sh))
- [`docs/`](docs/) — Step-by-step guides:
  - [Build from Source](docs/BUILD-FROM-SOURCE.md)
  - [Flashing & Recovery](docs/FLASH-AND-RECOVERY.md)
  - [Air-Gapped KeePassDX USB Keychain Setup](docs/KEYCHAIN-KEEPASSDX.md)
  - [Off-Grid Debloat & Hardening Profile](docs/OFFGRID-DEBLOAT.md)
  - [Upstream Findings Report for `moto-e20-aruba-unlock`](docs/UPSTREAM-ARUBA-UNLOCK-REPORT.md)

---

## Warning & Scope

- **Exact target only:** `aruba` (`XT2155-1` / `XT2155-3`), Unisoc UMS9230, eMMC, firmware `RONS31.267-94-14`, active slot `_a` (adjust `boot_a`/`boot_b` if your active slot is `_b`). Do not flash on other models or firmware builds without rebuilding from matching stock `boot.img` and kernel source.
- Always back up your full 64 MiB `boot_a` partition and verify SHA-256 readback before rebooting.
- This project is strictly for owner-controlled unlocked devices. It contains no private signing keys or personal device data.
