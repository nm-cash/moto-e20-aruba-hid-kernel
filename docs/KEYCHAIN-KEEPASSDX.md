# Air-Gapped KeePassDX USB HID Password Keychain Setup

This setup turns the Moto E20 into an **offline, air-gapped hardware keyboard password manager**: your `.kdbx` vault never leaves the phone and never touches the host clipboard.

## Architecture

1. **Kernel (`f_hid` via ConfigFS):** Exposes `/dev/hidg0` as a standard 8-byte USB Boot Keyboard (`protocol=1, subclass=1, report_length=8`). Any host (Linux, Windows, macOS, BIOS/UEFI, LUKS/BitLocker, KVM) enumerates it as a generic physical USB keyboard with zero host software.
2. **Loopback Keychain Daemon (`hid-keychaind`):** A 16 KiB freestanding ARM64 static binary bound strictly to **`127.0.0.1:8787`** (never listening on Wi-Fi/network interfaces), auto-started at boot via `/data/adb/service.d/95-hid-keychain.sh`.
3. **Interactive Vault UI (`KeePassDX` + `FOSS Browser`):**
   - **KeePassDX** manages your `.kdbx` database, generates strong passwords, and provides **Magikeyboard**.
   - A lightweight WebView browser (e.g., **FOSS Browser** from F-Droid, ~3.4 MB) opens `http://127.0.0.1:8787` (add it to your Home Screen for an app-like shortcut).
   - You choose the target host's keyboard layout (**LATAM**, **ES**, or **US**), fill *Usuario* / *Contraseña* using **KeePassDX Magikeyboard**, and tap **Enviar Clave** (auto-clears the field immediately after typing).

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
4. Tap **Activar HID+ADB** (for testing/maintenance) or **Solo HID** (pure USB keyboard for daily use, BIOS/UEFI, or strict hosts).
   - Tap **USB Stock** at any time to return to normal Android USB / ADB without rebooting.
5. Focus the login box on the host PC, tap *Usuario* or *Contraseña* on the phone, switch to **KeePassDX Magikeyboard**, fill the credential, and tap **Enviar Usuario**, **Enviar Clave**, or **Usuario + Tab + Clave + Enter**.

---

## Note on QEMU / VM Hosts

When `hid.0` is activated, a Linux host kernel binds `usbhid` immediately and exposes `/dev/input/by-id/usb-Unisoc_Unisoc_Phone_*-event-kbd`. SPICE/`virt-manager` USB redirection will refuse to steal a host-claimed HID keyboard — which is expected, because host keyboard events already flow into whichever window (host or VM) has focus. Tap **USB Stock** in `http://127.0.0.1:8787` whenever you want to reconnect ADB to a guest VM without rebooting.
