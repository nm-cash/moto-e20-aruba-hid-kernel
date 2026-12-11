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
| End-to-end Keychain test | KeePassDX Magikeyboard → `hid-keychaind` (`127.0.0.1:8787`, LATAM/ES/US + 5–120 ms slider) → `/dev/hidg0` → Linux host / UEFI GRUB |
| Hardware USB-C UFP (`v4`) | `sc27xx_typec` boots in pure Rd **`sink`/UFP** by default (`dual source [sink]`) for deterministic USB-C HID enumeration, with runtime toggle back to `dual` (DRP) via `/sys/class/typec/port0/port_type` (`setup-hid-gadget.sh dual`) |
| Absolute Kernel Air-Gap (`v4`) | All wireless/WCN/RFKILL/CFG80211/SC23XX/UMW2652/SDIOHAL drivers **compiled out** via [`configs/aruba_airgap.fragment`](configs/aruba_airgap.fragment) (`-834 KiB`) with `LL_MAX_HEADER=96` preserving **0-drift ABI parity across all 9,785 symbols** (`mali_kbase`, camera, `mmdvfs`, `incrementalfs` all load); `cptl` baseband `stopped`; `CONFIG_USB_RTL8152=y` enabled for wired USB-C Ethernet |
| Zero-Panic `f_hid` + KSU Auto-Throne (`v4`) | Backports `kref` lifetime + `disabled` flag + `wake_up_all()` → `-ESHUTDOWN` + NULL guards in `f_hid.c` (eliminates waitqueue UAF / `wdt fiq assert` on mode switch); `throne_tracker.c` + `ksud.c` + `core_hook.c` automatically crown `/product/app/KernelSU/KernelSU.apk` at boot (zero `ksud debug set-manager` needed) |
| Adaptive Battery Protection (`v3`/`v4`) | `/sys/kernel/aruba_battery/` 80%/75% hysteresis + BQ2560x power-path bypass (`EN_HIZ=0`, `CHG_CONFIG=0`, `4.144 V` VREG cap) + thermal guard + 14-day/10-cycle 100% calibration |
| Out-of-the-Box `super + avb_keys` | Rootless physical debloat (~690 MiB lighter) + offline suite + OLED **Aruba Vault** bootanimation/wallpapers + native `init` `aruba_keychaind` + **`dm-verity` `enforcing`** via `boot_a` `avb_keys=` (keeping stock `vbmeta_a`) + zero-FDL2 [`scripts/flash-aruba-adb.sh`](scripts/flash-aruba-adb.sh) |

---

## What Makes v3 Clean and Reproducible

Compared to a bare `CONFIG_USB_CONFIGFS_F_HID=y` + KernelSU build, **v3** incorporates seven hardware-validated features & fixes specific to Moto E20 `aruba` — all with **zero changes to `Module.symvers`** (exact stock module ABI parity):

1. **Exact Stock Config & Module ABI Parity ([`config/diff-vs-stock.patch`](config/diff-vs-stock.patch)):**
   Starts from the exact stock `IKCONFIG` (`E2A51353...`) adding only `CONFIG_USB_F_HID=y`, `CONFIG_USB_CONFIGFS_F_HID=y`, `CONFIG_KSU=y`, and `CONFIG_KSU_DEBUG=y`, preserving `LOCALVERSION="+-ab8ddaf"` and `module_layout=0x36aac43d` so all stock `/vendor/lib/modules/*.ko` load cleanly.
2. **Full Root Capabilities for `adb shell` from First Boot (`allowlist.c`):**
   Fixes `ksu_grant_root_to_shell()` to set `.version = KSU_APP_PROFILE_VER`, `.rp_config.use_default = true`, and copy `default_root_profile`, eliminating the `CapEff: 0000000000000000` trap on fresh boots/resets.
3. **32-bit Userspace / 64-bit Kernel `sepolicy` Compatibility (`selinux/rules.c`):**
   Adds `in_compat_syscall()` (`struct compat_sepol_data`) support to `handle_sepolicy()` so the 32-bit `armeabi-v7a` `ksud` binary can patch SELinux natively instead of failing with `KernelSU: sepol: copy src failed.`, and embeds `appdomain` → `device:chr_file` + `mlstrustedobject` rules directly in `apply_kernelsu_rules()`.
4. **Factory-Reset-Safe `su` Bootstrap (`sucompat.c`):**
   Uses `/data/adb/ksud` when present and transparently falls back to `/system/bin/sh` if `/data/adb/ksud` has been wiped by a factory reset, allowing one-command re-provisioning over ADB without re-entering BootROM.
5. **Hardware USB-C Sink/UFP Control (`sc27xx_typec.c`, v3):**
   Implements `sc27xx_typec_port_type_set()` so `/sys/class/typec/port0/port_type` switches the SC2730 PMIC between DRP (`dual`) and pure Rd (`sink`) for direct USB-C to USB-C HID connections to other Android phones.
6. **Kernel Air-Gap Radio Kill-Switch (`aruba_airgap.c`, `wcn_boot.c`, `sprd_cproc.c`, v3):**
   Defaults ON (`1`) from millisecond 0 of boot (even after a factory reset; dynamically toggleable to `0` at runtime or via `aruba.airgap=0`). Physically keeps Marlin3 WCN (Wi-Fi/BT/FM/GNSS) unpowered (`0x0`) and shuts down the `cptl` cellular baseband (`CPROC_CTRL_SHUT_DOWN`).
7. **Adaptive Battery Protection (`charger-manager.c`, `bq2560x-charger.c`, v3):**
   Android 15/16/17-style 80% charge limit with 75% resume hysteresis, 4.15 V hardware cell voltage cap, BQ2560x VBUS→SYS power-path bypass (`EN_HIZ=0`, `CHG_CONFIG=0`), 38 °C/42 °C thermal protection, and automatic 14-day / 10-cycle 100% fuel-gauge recalibration with 15-minute top-off absorption.

---

## Repository Structure

- [`release/boot.img.xz`](release/boot.img.xz) — Hardware-verified v3 `boot.img` (decompress with `xz -dk`, verify against [`release/SHA256SUMS.txt`](release/SHA256SUMS.txt))
- [`patches/`](patches/) — Exact unified diffs against `kernel-sprd` (`MMI-RONS31.267-94-14`) (`v2` base + `v3`/`v3.1` features + [`kernel-sprd-v4-hid-uaf-typec-abi.patch`](patches/kernel-sprd-v4-hid-uaf-typec-abi.patch)) and `KernelSU` (`v0.9.5`, including [`kernelsu-v095-aruba-v4-autothrone.patch`](patches/kernelsu-v095-aruba-v4-autothrone.patch))
- [`config/`](config/) & [`configs/`](configs/) — Stock diff + [`configs/aruba_airgap.fragment`](configs/aruba_airgap.fragment) (v4 absolute wireless-off Kconfig fragment + `CONFIG_USB_RTL8152=y`)
- [`hid-keychain/`](hid-keychain/) — Freestanding ARM64 static loopback-only (`127.0.0.1:8787`) 3-tab web UI (**Keychain** with LATAM/ES/US + `5–120 ms` delay slider + USB modes, **Radios** kernel Air-Gap kill-switch, and **Batería** 80% bypass / 100% calibration / SoH telemetry)
- [`device-scripts/`](device-scripts/) — ConfigFS gadget controller ([`setup-hid-gadget.sh`](device-scripts/setup-hid-gadget.sh)), minimal test typer ([`hid-type.sh`](device-scripts/hid-type.sh)), legacy 64-bit SELinux helper ([`ksu-sepol64.c`](device-scripts/ksu-sepol64.c)), and Out-of-the-Box factory-reset persistence scripts/assets ([`aruba-offgrid.rc`](device-scripts/aruba-offgrid.rc), [`aruba-oob-seed.sh`](device-scripts/aruba-oob-seed.sh), [`aruba-oob-setup.sh`](device-scripts/aruba-oob-setup.sh), [`oob-assets/`](device-scripts/oob-assets/))
- [`scripts/`](scripts/) — Portable kernel build, Boot v2 lossless repacker + AVB signer, `boot_a` `avb_keys=` ramdisk injector ([`repack_boot_avbkeys.py`](scripts/repack_boot_avbkeys.py)), fast zero-FDL2 ADB/`fastbootd` flasher & BCB wiper ([`flash-aruba-adb.sh`](scripts/flash-aruba-adb.sh)), rootless `super` + `dm-verity` OOB builder ([`build_super_offgrid.py`](scripts/build_super_offgrid.py), [`lp_tools.py`](scripts/lp_tools.py), [`edit_ext4.py`](scripts/edit_ext4.py), [`make_bootanimation.py`](scripts/make_bootanimation.py)), one-shot device provisioning ([`deploy-aruba-hid.sh`](scripts/deploy-aruba-hid.sh)), and reversible 3-tier off-grid debloat/hardening profile ([`aruba-offgrid-profile.sh`](scripts/aruba-offgrid-profile.sh))
- [`docs/`](docs/) — Step-by-step guides:
  - [Build from Source](docs/BUILD-FROM-SOURCE.md)
  - [Flashing & Recovery](docs/FLASH-AND-RECOVERY.md)
  - [Air-Gapped KeePassDX USB Keychain Setup](docs/KEYCHAIN-KEEPASSDX.md)
  - [Off-Grid Debloat & Hardening Profile](docs/OFFGRID-DEBLOAT.md)
  - [Out-of-the-Box `super + avb_keys` Factory-Reset Image (`dm-verity` Enforcing)](docs/SUPER-VBMETA-OOB.md)
  - [Upstream Findings Report for `moto-e20-aruba-unlock`](docs/UPSTREAM-ARUBA-UNLOCK-REPORT.md)

---

## Warning & Scope

- **Exact target only:** `aruba` (`XT2155-1` / `XT2155-3`), Unisoc UMS9230, eMMC, firmware `RONS31.267-94-14`, active slot `_a` (adjust `boot_a`/`boot_b` if your active slot is `_b`). Do not flash on other models or firmware builds without rebuilding from matching stock `boot.img` and kernel source.
- Always back up your full 64 MiB `boot_a` partition and verify SHA-256 readback before rebooting.
- This project is strictly for owner-controlled unlocked devices. It contains no private signing keys or personal device data.
