# Out-of-the-Box Off-Grid `super + avb_keys` Image (Factory-Reset Persistent)

This guide documents the hardware-verified workflow to bake the full **Aruba Vault** off-grid configuration directly into the Moto E20 (`aruba`, `RONS31.267-94-14`) dynamic partitions (`system_a`, `system_ext_a`, `product_a`) while **keeping `dm-verity` `ENFORCING`** and leaving `vbmeta_a` and `vendor_a` 100% stock.

After flashing this image, even a full **Factory Reset (`userdata` wipe)** boots directly into a ready-to-use air-gapped USB HID keychain without ever needing a PC or ADB again.

---

## Key Architectural Finding: Unisoc TrustZone & `avb_keys=`

On Moto E20 (`aruba`, Unisoc UMS9230):
1. **Do NOT replace `vbmeta_a`:** Unisoc U-Boot / TrustZone (`trustos_a`) requires `vbmeta_a` to carry Motorola's proprietary 66-byte `DHTB` trailer at offset `0x0FFE00` (inside `1 MiB`) and rejects non-OEM root `vbmeta_a` images before even reaching `fastbootd`.
2. **Use Android's official GSI `avb_keys=` mechanism in `boot_a`:** Because the unlocked bootloader already boots our custom-signed v3 `boot_a`, we inject our RSA-4096 public key (`/avb/aruba-v3.avbpubkey`) into `boot_a`'s `first_stage_ramdisk` and add `avb_keys=/avb/aruba-v3.avbpubkey` to `system`, `system_ext`, and `product` in `first_stage_ramdisk/fstab.*` via [`scripts/repack_boot_avbkeys.py`](../scripts/repack_boot_avbkeys.py).
3. **`first_stage_init` (`AvbHandle::LoadAndVerifyVbmeta`)** cryptographically verifies our custom-signed `vbmeta_system_a`, `vbmeta_system_ext_a`, and `vbmeta_product_a` against `/avb/aruba-v3.avbpubkey` and mounts `/`, `/system_ext`, `/product`, and stock `/vendor` with **`ro.boot.veritymode=enforcing`**.

---

## What Is Baked Into `super` (Survives Factory Reset)

| Layer | Partition | Contents |
|---|---|---|
| Physical debloat (94+ dirs) | `system_a`, `system_ext_a`, `product_a` | Removes GMS, Play Store, Chrome, YouTube, Gboard, SetupWizard, Facebook/Facebook Lite (`fblite-stub`), AmazonMDIP, ClaroContainer, Moto/Lenovo telemetry, `OobConfig`, `motoApp`, `OntimCamera2`, IMS/VoWiFi/carrier stubs. Keeps `CellBroadcastAppPlatform` (`com.android.cellbroadcastreceiver`) intact because `com.android.phone` crashes every 1 s if missing. `vendor_a` stays 100% stock. |
| Offline app suite | `product_a` (`/product/app/`) | Preinstalls **Aruba Keychain** (native Material 3 USB HID + Kernel Air-Gap + 80% Battery app, zero `INTERNET` permission, built via [`scripts/build_keychain_apk.py`](../scripts/build_keychain_apk.py)), **KeePassDX**, **Binary Eye**, **KernelSU Manager**, and **Termux** (with extracted `armeabi-v7a` `lib/arm/*.so` and exact `u:object_r:system_file:s0` SELinux xattrs). No web browser installed. |
| Pure AOSP Keyboard | `product_a` (`/product/app/LatinIMENoOverride/`) | Replaces Motorola's stripped `LatinIMENoOverride.apk` with a pure upstream Google AOSP Android 12 `LatinIME` (`versionName=12`, universal `arm64-v8a` + `armeabi-v7a`, native Spanish/English subtypes & dictionaries, working *Show app icon* toggle) built from [`nm-cash/aosp-latinime-standalone`](https://github.com/nm-cash/aosp-latinime-standalone). |
| Custom bootanimation | `product_a` (`/product/media/`) | Replaces 23.6 MiB Motorola animations with procedural 720×1600 OLED **Aruba Vault** animation ([`scripts/make_bootanimation.py`](../scripts/make_bootanimation.py), 2.9 MiB). |
| Native `init` daemon | `system_ext_a` (`/system_ext/etc/init/aruba-offgrid.rc`) | Runs `hid-keychaind` (`127.0.0.1:8787`) as a persistent `init`-managed service (`service aruba_keychaind`, `u:r:su:s0`) so it starts automatically on every boot, stops spinning Unisoc modem/WCN/log daemons (while keeping `vendor.ril-daemon`, `gpsd`, and `vendor.gnss_service_sprd` idle at 0% CPU so `com.android.phone` / `system_server` never spin or ANR), and releases the leaked `modem_control` sysfs wakelock (`/sys/power/wake_unlock`) for true overnight Deep Sleep. |
| OOB first-boot seeder | `system_ext_a` (`/system_ext/bin/aruba-oob-seed.sh`) | Runs in `on post-fs-data` (before `SystemServer`): restores `/data/adb/` (`ksud`, `hid-keychaind`, `setup-hid-gadget.sh`, `hid-type.sh`, `aruba-health.conf`, `disable-radios.sh`) and seeds **Aruba Vault** homescreen wallpaper + pitch-black `#000000` lockscreen wallpaper. |
| OOB first-boot setup | `system_ext_a` (`/system_ext/bin/aruba-oob-setup.sh`) | Runs once on `sys.boot_completed=1` (guarded by `/data/adb/.oob_applied`): sets `device_provisioned=1` & `user_setup_complete=1`, disables orphaned `com.android.settings/.MotorolaChannelId{Service,Receiver}` (eliminating *"Settings keeps stopping"*), enables Dark Mode, sets manual 70% brightness (`screen_brightness_mode=0`, `screen_brightness=55`, `screen_brightness_float=0.212373`), sets Vibrate-only silent profile with `None` (`null`) ringtone/notification/alarm sounds, enables native Android **Files** (`DocumentsUI`) in the app drawer, disables radios & Unisoc accelerometer, releases `modem_control` wakelock, configures AOSP Keyboard + KeePassDX Magikeyboard/Autofill, and seeds clean **Launcher3** desktop (empty wallpaper + Settings & **Aruba Keychain** bottom-right). |

### Footprint Reduction (Hardware-Verified)

| Partition | Stock (`RONS31.267-94-14`) | Custom Off-Grid OOB |
|---|---:|---:|
| `system_a` | 851 MiB | **786 MiB** |
| `system_ext_a` | 300 MiB | **198 MiB** |
| `product_a` | 1,309 MiB | **787 MiB** |
| `vendor_a` | 369 MiB | **369 MiB** (stock untouched) |
| **Total in `super` (`4.0 GiB`)** | **2.76 GiB** | **2.09 GiB** (~685 MiB lighter) |

---

## Step-by-Step Build & Flash Workflow

### 1. Back Up Stock Partitions (Mandatory Safety Gate)
```bash
mkdir -p backups-stock
for p in super boot_a vbmeta_a vbmeta_system_a vbmeta_system_ext_a vbmeta_product_a vbmeta_vendor_a; do
  adb exec-out "su -c 'cat /dev/block/by-name/$p'" > "backups-stock/${p}.img"
done
sha256sum backups-stock/*.img > backups-stock/SHA256SUMS.txt
```

### 2. Generate Your RSA-4096 AVB Key (Keep Private — Never Commit)
```bash
openssl genrsa -out avb-key.pem 4096
python3 avbtool.py extract_public_key --key avb-key.pem --output avb-key.avbpubkey
```

### 3. Inject `avb_keys=` Into Your v3 `boot_a.img`
```bash
python3 scripts/repack_boot_avbkeys.py \
  --boot-in backups-stock/boot_a.img \
  --boot-out out/boot_a-v3-avbkeys.img \
  --key-pem avb-key.pem \
  --key-pub avb-key.avbpubkey \
  --avbtool /path/to/avbtool.py
```

### 4. Generate Custom Bootanimation & Build `super` + `vbmeta_*_a` (100% Rootless)
Requires `python3`, `Pillow`, `e2fsprogs` (`debugfs`, `e2fsck`, `resize2fs`), and `img2simg` (no `sudo` or loop mounts needed):
```bash
python3 scripts/make_bootanimation.py --out out/bootanimation.zip --work-dir work/bootanim

python3 scripts/build_super_offgrid.py \
  --stock-super backups-stock/super.img \
  --work-dir work/super \
  --out-dir out/super \
  --avbtool /path/to/avbtool.py \
  --key-pem avb-key.pem \
  --ksud /path/to/ksud \
  --keychaind /path/to/hid-keychaind \
  --bootanim out/bootanimation.zip \
  --latinime-apk /path/to/LatinIME-aosp12.apk \
  --apk KeePassDX=/path/to/KeePassDX-4.5.9-libre.apk \
  --apk ArubaKeychain=/path/to/ArubaKeychain.apk \
  --apk BinaryEye=/path/to/BinaryEye-1.76.1.apk \
  --apk KernelSU=/path/to/manager.apk \
  --apk Termux=/path/to/termux-app-armeabi-v7a.apk

img2simg out/super/system_a.img     out/super/system_a.sparse.img
img2simg out/super/system_ext_a.img out/super/system_ext_a.sparse.img
img2simg out/super/product_a.img    out/super/product_a.sparse.img
```

### 5. Flash via `fastbootd` (Never `dd` Over Mounted `super`)
```bash
adb reboot fastboot
fastboot getvar is-userspace   # must be "yes"

# Keep vbmeta_a 100% stock!
fastboot flash boot_a              out/boot_a-v3-avbkeys.img
fastboot flash vbmeta_system_a     out/super/vbmeta_system_a.img
fastboot flash vbmeta_system_ext_a out/super/vbmeta_system_ext_a.img
fastboot flash vbmeta_product_a    out/super/vbmeta_product_a.img
fastboot flash system_a            out/super/system_a.sparse.img
fastboot flash system_ext_a        out/super/system_ext_a.sparse.img
fastboot flash product_a           out/super/product_a.sparse.img

# Trigger stock recovery --wipe_data (preserves FBE/inlinecrypt f2fs properly)
fastboot flash misc /path/to/misc-wipe.bin
fastboot reboot
```

### 6. Rollback / Recovery
- **Via `fastbootd`:** Reflash `backups-stock/boot_a.img`, `vbmeta_{system,system_ext,product}_a.img`, and `super.img`.
- **Via BootROM (`spd_dump`):** If `vbmeta_a` is ever overwritten by mistake, restore `backups-stock/vbmeta_a.img` (`1 MiB`, with `DHTB`) from `FDL2 >` via `w vbmeta_a /path/to/backups-stock/vbmeta_a.img` + `reset`.
