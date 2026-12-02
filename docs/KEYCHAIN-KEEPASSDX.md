# Air-Gapped KeePassDX USB HID Password Keychain Setup

This setup turns the Moto E20 into an **offline, air-gapped hardware keyboard password manager**: your `.kdbx` vault never leaves the phone and never touches the host clipboard.

## Architecture

1. **Kernel (`f_hid` via ConfigFS):** Exposes `/dev/hidg0` as a standard 8-byte USB Boot Keyboard (`protocol=1, subclass=1, report_length=8`). Any host (Linux, Windows, macOS, BIOS/UEFI, LUKS/BitLocker, KVM) enumerates it as a generic physical USB keyboard with zero host software.
2. **Loopback Keychain Daemon (`hid-keychaind`):** A ~17 KiB freestanding ARM64 static binary bound strictly to **`127.0.0.1:8787`** (never listening on Wi-Fi/network interfaces), auto-started at boot via `/data/adb/service.d/95-hid-keychain.sh`.
3. **Interactive Vault UI (`KeePassDX` + `FOSS Browser`):**
   - **KeePassDX** manages your `.kdbx` database, generates strong passwords, and provides **Magikeyboard**.
   - A lightweight WebView browser (e.g., **FOSS Browser** from F-Droid, ~3.4 MB) opens `http://127.0.0.1:8787` (add it to your Home Screen for an app-like shortcut).
   - You choose the target host's keyboard layout (**LATAM**, **ES**, or **US**) and typing speed (**10 ms** Normal/OS, **45 ms** GRUB/UEFI/BIOS, **80 ms** Ultra-slow/strict BIOS), fill *Usuario* / *Contraseña* using **KeePassDX Magikeyboard**, and tap **Enviar Clave** (auto-clears the field immediately after typing).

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

- The UI includes a **Forzar UFP** button (`setup-hid-gadget.sh ufp`) that writes `sink`/`device` to `/sys/class/typec/port*` and `/sys/class/dual_role_usb/*`.
- **Moto E20 (`aruba`) hardware note:** On stock Unisoc `sc27xx_typec.c` (`SC2730` PMIC), `dr_set`/`pr_set` are stubbed (`/* TODO */ return 0;`) and `port_type_set` is not wired, so `aruba` cannot force a DRP role swap by itself on kernel v2. To make C-to-C reliable with another Android device:
  1. On the **target Android phone**, open the USB notification → **USB controlled by → This device** (switches the target to Host/DFP and `aruba` to Device/UFP), **or**
  2. Put a **USB-C OTG adapter (male C → female A)** on the target Android phone and connect `aruba` with a **USB-A to USB-C cable** — the OTG resistor forces deterministic Host/Device roles in hardware.

---

## Note on QEMU / VM Hosts

When `hid.0` is activated, a Linux host kernel binds `usbhid` immediately and exposes `/dev/input/by-id/usb-Unisoc_Unisoc_Phone_*-event-kbd`. SPICE/`virt-manager` USB redirection will refuse to steal a host-claimed HID keyboard — which is expected, because host keyboard events already flow into whichever window (host or VM) has focus. Tap **USB Stock** in `http://127.0.0.1:8787` whenever you want to reconnect ADB to a guest VM without rebooting.
