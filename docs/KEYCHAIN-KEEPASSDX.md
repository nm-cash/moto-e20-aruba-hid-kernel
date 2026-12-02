# Air-Gapped KeePassDX USB HID Password Keychain Setup

This setup turns the Moto E20 into an **offline, air-gapped hardware keyboard password manager**: your `.kdbx` vault never leaves the phone and never touches the host clipboard.

## Architecture

1. **Kernel (`f_hid` via ConfigFS):** Exposes `/dev/hidg0` as a standard 8-byte USB Boot Keyboard (`protocol=1, subclass=1, report_length=8`). Any host (Linux, Windows, macOS, BIOS/UEFI, LUKS/BitLocker, KVM) enumerates it as a generic physical USB keyboard with zero host software.
2. **Loopback Control & Keychain Daemon (`hid-keychaind`):** A ~51 KiB freestanding ARM64 static binary bound strictly to **`127.0.0.1:8787`** (never listening on Wi-Fi/network interfaces), auto-started at boot via `/data/adb/service.d/95-hid-keychain.sh`, serving a 3-tab mobile UI (**`Keychain`** | **`Radios`** | **`Batería`**) and running a 60-second background battery health & calibration scheduler persisted to `/data/adb/aruba-health.conf`.
3. **Interactive Vault UI (`KeePassDX` + `FOSS Browser`):**
   - **KeePassDX** manages your `.kdbx` database, generates strong passwords, and provides **Magikeyboard**.
   - A lightweight WebView browser (e.g., **FOSS Browser** from F-Droid, ~3.4 MB) opens `http://127.0.0.1:8787` (add it to your Home Screen for an app-like shortcut).
   - In the **`Keychain`** tab, choose the target host's keyboard layout (**LATAM**, **ES**, or **US**) and typing delay via the **continuous slider (`5–120 ms`, step `5 ms`)** or quick presets (**SO 10 ms**, **GRUB 45 ms**, **BIOS 80 ms**), fill *Usuario* / *Contraseña* using **KeePassDX Magikeyboard**, and tap **Enviar Clave**.

---

## One-Shot Provisioning (Also Works Right After a Factory Reset)

1. Build `hid-keychain/hid-keychaind` (see [Build from Source](BUILD-FROM-SOURCE.md#5-build-standalone-loopback-keychain-server-hid-keychaind)).
2. Place your offline APKs (optional) in `apks/`:
   - `KeePassDX` Libre (`Kunzisoft/KeePassDX`)
   - `FOSS Browser` (`de.baumann.browser` on F-Droid)
   - Optional: `Termux` (`armeabi-v7a`) and `USB HID Client` (`Arian04/android-hid-client`)
3. Run:
   ```bash
   ARUBA_UNLOCK_DIR=/path/to/moto-e20-aruba-unlock \
     ./scripts/deploy-aruba-hid.sh
   ```

---

## Daily Use

1. Connect the Moto E20 to any target host via USB.
2. Open **`http://127.0.0.1:8787`** on the phone.
3. Select the host's keyboard layout:
   - **Español Latinoamérica (`latam`)**
   - **Español España (`es`)**
   - **Inglés US (`us`)**
4. Tap **HID+ADB** (for testing/maintenance) or **Solo HID (UEFI)** (pure single-interface USB Boot Keyboard with `os_desc/use=0`, `bcdUSB=0x0200`, and `bDeviceClass/SubClass/Protocol=0` for daily use, BIOS/UEFI, or strict hosts).
   - Tap **Forzar UFP** to request USB-C Peripheral/Sink role when connecting over C-to-C.
   - Tap **USB Stock** at any time to return to normal Android USB / ADB without rebooting.
5. Focus the login box on the host PC, tap *Usuario* or *Contraseña* on the phone, switch to **KeePassDX Magikeyboard**, fill the credential, and tap **Enviar Usuario**, **Enviar Clave**, or **Usuario + Tab + Clave + Enter**.

---

## GRUB EFI / LUKS Pre-Boot (`Enter passphrase for hd0,gpt2`)

UEFI firmware and GRUB EFI (`cryptomount`) have stricter USB HID requirements than a running OS:

1. Switch the Moto E20 to **Solo HID (UEFI)** *before* booting (or reconnect the cable once GRUB is up). Composite `HID+ADB` gadgets are often skipped by UEFI Boot Protocol drivers.
2. Select layout **`Inglés Estados Unidos (US / GRUB / BIOS)`** — GRUB defaults to a US keymap prior to OS boot.
3. Select typing speed **`GRUB / UEFI / BIOS (45 ms)`** (or **`80 ms`** on stricter UEFI stacks). UEFI USB polling intervals (~16–32 ms) drop characters if reports are sent at 10 ms.
4. Note that GRUB's `Enter passphrase for ...` prompt echoes **nothing** (no asterisks) while typing; tap **Clave + Enter** and wait ~2 seconds for key derivation.

---

## Android-to-Android over USB-C to USB-C

When plugging two Dual-Role (DRP) Android phones directly with a USB-C to USB-C cable, USB-C CC negotiation randomly decides which phone becomes Host (DFP) and which becomes Peripheral (UFP).

- The UI includes a **Forzar UFP** button (`setup-hid-gadget.sh ufp`) that writes `sink` to `/sys/class/typec/port0/port_type`.
- **Kernel v3 (`sc27xx_typec_port_type_set`):** Directly updates the SC2730 PMIC `SC27XX_MODE` register (`0x20d4` = `SNK` / `0x20d6` = `DRP`), forcing hardware CC `Rd` (UFP/Sink) so the target Android phone enumerates `aruba` as a physical USB Keyboard. Tap **USB Stock** to restore `[dual]` DRP mode.

---

## Kernel Air-Gap Radio Kill-Switch (`Radios` Tab)

Kernel v3 exposes `/sys/kernel/aruba_airgap/{wcn_block,modem_block,all,status}` with **both radios blocked (`1`) by default from millisecond 0 of boot — even right after a factory reset** (overrideable via kernel cmdline `aruba.airgap=0` or dynamically toggled in the **`Radios`** tab):
- **WCN (Marlin3 — Wi-Fi / Bluetooth / FM / GNSS):** Blocks `marlin_set_power(..., true)` with `-EPERM` and keeps hardware rails unpowered (`wcn_power_state=0x0`), even if `svc wifi enable` is run as root.
- **Cellular Baseband (`cptl` — LTE / 3G / 2G):** Runs hardware reset + deep sleep + `CPROC_CTRL_SHUT_DOWN` at 0.8 s of boot (`modem_status=stopped`), blocks all firmware segment loads, and stops `vendor.modem_control`/`vendor.ril-daemon` cleanly (restarting them automatically if you toggle `modem_block=0` so cellular comes back online without rebooting).

---

## Adaptive Battery Protection (`Batería` Tab — Android 15/16/17-Style)

Kernel v3 integrates hardware-enforced charging protection directly inside `charger-manager.c` + `bq2560x-charger.c` (`/sys/kernel/aruba_battery/`):
- **80% Limit + 75% Resume Hysteresis + 4.15 V Cell Cap:** Caps BQ2560x `VREG` to `4.144 V` (`REG_0x04=0x48`) and halts battery charging (`CHG_CONFIG=0`, `/CE=HIGH`) while keeping `EN_HIZ=0` for **VBUS→SYS power-path bypass**.
- **Dynamic Thermal Protection:** Throttles current to `500 mA` above `38.0 °C` and pauses charging above `42.0 °C` (resuming `< 39.0 °C`) or below `5.0 °C`.
- **Automatic 100% Fuel-Gauge Calibration:** `hid-keychaind` tracks cumulative Coulomb throughput (`charge_counter`) and calendar time in `/data/adb/aruba-health.conf`. Every **14 days or 10 equivalent full cycles** (or on-demand via **`Calibrar 100% una vez`**), the kernel temporarily restores `4.40 V` at gentle `<= 800 mA` until 100% + **15-minute top-off absorption**, recalibrating `sc27xx-fgu` before automatically returning to 80% bypass.

---

## Note on QEMU / VM Hosts

When `hid.0` is activated, a Linux host kernel binds `usbhid` immediately and exposes `/dev/input/by-id/usb-Unisoc_Unisoc_Phone_*-event-kbd`. SPICE/`virt-manager` USB redirection will refuse to steal a host-claimed HID keyboard — which is expected, because host keyboard events already flow into whichever window (host or VM) has focus. Tap **USB Stock** in `http://127.0.0.1:8787` whenever you want to reconnect ADB to a guest VM without rebooting.
