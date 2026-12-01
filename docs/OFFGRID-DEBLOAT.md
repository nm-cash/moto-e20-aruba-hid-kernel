# Off-Grid Debloat & Hardening Profile (`aruba` / `RONS31.267-94-14`)

[`scripts/aruba-offgrid-profile.sh`](../scripts/aruba-offgrid-profile.sh) provides a modular, reversible, hardware-verified debloat and off-grid hardening profile for the Motorola Moto E20 (`aruba`, Android 11 `RONS31.267-94-14`) repurposed as an air-gapped USB HID password keychain.

Verified on `XT2155-1`: reduces active stock system packages from **244 → 154** (89 packages removed for `user 0`) while keeping the system fast, bootable, and fully functional with **KeePassDX**, **FOSS Browser** (`http://127.0.0.1:8787`), **AOSP Keyboard**, and **USB HID Gadget**.

---

## Explicitly Protected Packages (Never Removed)

The script enforces a built-in denylist protecting core Android and keychain components:
- Core OS & UI: `android`, `com.android.systemui`, `com.android.settings`, `com.android.shell`, `com.android.keychain`, `com.android.documentsui`, `com.android.externalstorage`, `com.android.inputdevices`, `com.android.launcher3`, `com.android.providers.*`
- WebView & Installer: `com.google.android.webview` (required by WebView browsers for `127.0.0.1:8787`), `com.google.android.packageinstaller`, `com.google.android.permissioncontroller`, `com.google.android.ext.services`, `com.google.android.ext.shared`, `com.google.android.modulemetadata`
- Offline Input & TOTP utilities: `com.android.inputmethod.latin` (offline AOSP Keyboard), `com.ontim.camera2` (useful for scanning TOTP QR codes in KeePassDX), `com.google.android.deskclock` (manual clock for TOTP accuracy)

---

## Profile Tiers

- **Tier 1 (`--tier1`) — Bloatware & Telemetry (50 packages):**
  Removes Facebook stubs, Motorola/Lenovo telemetry & OTA (`motocare`, `ccc.*`, `com.lenovo.lsf.user`, `com.motorola.bach.modemstats`), Unisoc network/OMA CP bloat (`linkturbo`, `omacp`, `proxy.nfwlocation`), and Google consumer apps (`chrome`, `youtube`, `maps`, `gmail`, `assistant`, `searchlite`, `photosgo`, `speechservices`, `tts`, `location.history`, etc.).
- **Tier 2 (`--tier2`) — Full De-Google + Offline Keyboards (11 packages):**
  1. Re-enables the ROM's built-in offline AOSP keyboard (`com.android.inputmethod.latin`) and selects it alongside **KeePassDX Magikeyboard** *before* touching Gboard.
  2. Removes `com.google.android.gms` (Play Services), `com.android.vending` (Play Store), `com.google.android.gsf`, `com.google.android.inputmethod.latin` (Gboard), `setupwizard`, `partnersetup`, `configupdater`, etc.
- **Tier 3 (`--tier3`) — Dedicated Air-Gapped Keychain (28 packages):**
  Removes SIM/carrier/VoLTE/VoWiFi services (`spreadtrum.ims/vowifi/vce`, `stk`, `simappdialog`, `cellbroadcastreceiver`, `dialer`, `contacts`, `calendar`), printing (`bips`, `printspooler`), FM radio (`ontim.fmradio`), captive portals, and cloud backups.
- **Off-Grid Settings (`--settings`):**
  Enables Airplane Mode, disables Wi-Fi / Bluetooth / Mobile Data / Location / background Wi-Fi & BLE scanning / captive portal checks, and sets Android Autofill to **KeePassDX** (`KeeAutofillService`).

---

## Usage

```bash
# Preview changes without modifying the device
./scripts/aruba-offgrid-profile.sh --dry-run --all

# Apply all tiers + off-grid settings
./scripts/aruba-offgrid-profile.sh --apply --all

# Or run full post-factory-reset provisioning + off-grid profile in one command
./scripts/deploy-aruba-hid.sh --offgrid

# Restore a single package or all packages if needed
./scripts/aruba-offgrid-profile.sh --restore com.google.android.dialer
./scripts/aruba-offgrid-profile.sh --restore all
```

---

## What Survives a Factory Reset vs. What Gets Wiped

- **Survives factory reset (`boot_a` partition):** The v2 kernel (`CONFIG_USB_CONFIGFS_F_HID=y`, KernelSU v0.9.5, `CapEff=ffffffffffffffff` for `adb shell`, 32/64-bit `ksud sepolicy` compat, built-in `/dev/hidg*` SELinux rules, and `/data/adb/ksud` → `/system/bin/sh` fallback).
- **Wiped by factory reset (`/data` partition):** User APKs, `/data/adb/` scripts & `hid-keychaind`, KeePassDX `.kdbx` vaults (**always back up externally first!**), and `user 0` package removals / `settings` values. Re-enable USB Debugging once after reset and run `./scripts/deploy-aruba-hid.sh --offgrid` to restore the complete setup in under a minute.
