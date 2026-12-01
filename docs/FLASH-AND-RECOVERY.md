# Flashing & Recovery Guide (Moto E20 `aruba`)

## 1. Decompress and Verify the Release Image

```bash
xz -dk release/boot.img.xz
stat -c '%s' release/boot.img
# Expected: 67108864

sha256sum release/boot.img
# Expected: 4133b58bf02daf4fbdaee16de2414b4d311cd8af62bb71e6e9f2e2af0a948884
```

## 2. Pre-Flight Target Verification

With Android booted and USB debugging authorized:

```bash
adb shell getprop ro.product.device            # aruba
adb shell getprop ro.build.display.id          # RONS31.267-94-14
adb shell getprop ro.boot.slot_suffix          # _a (adjust boot_a -> boot_b if _b)
adb shell getprop ro.boot.flash.locked         # 0
adb shell getprop ro.boot.vbmeta.device_state  # unlocked
```

Stop on any mismatch. If your bootloader is still locked, complete [`daddyparodz/moto-e20-aruba-unlock`](https://github.com/daddyparodz/moto-e20-aruba-unlock) first.

---

## 3. Flashing Option A — Direct ADB + Existing Root (Fastest, Recommended on VMs)

If you already have root (e.g., from `moto-e20-aruba-unlock`):

```bash
# 1. Back up current 64 MiB boot_a
adb shell "su -c 'dd if=/dev/block/by-name/boot_a of=/data/local/tmp/boot_a-backup.img bs=1M && sha256sum /data/local/tmp/boot_a-backup.img'"
adb pull /data/local/tmp/boot_a-backup.img ./boot_a-backup.img

# 2. Push new boot.img and verify hash on device
adb push release/boot.img /data/local/tmp/boot-v2.img
adb shell "sha256sum /data/local/tmp/boot-v2.img"
# Require: 4133b58bf02daf4fbdaee16de2414b4d311cd8af62bb71e6e9f2e2af0a948884

# 3. Flash boot_a and verify full 64 MiB readback BEFORE rebooting
adb shell "su -c 'dd if=/data/local/tmp/boot-v2.img of=/dev/block/by-name/boot_a bs=1M conv=fsync && sync && sha256sum /dev/block/by-name/boot_a'"
# Require exact match: 4133b58bf02daf4fbdaee16de2414b4d311cd8af62bb71e6e9f2e2af0a948884

# 4. Clean up temp file and reboot
adb shell "rm -f /data/local/tmp/boot-v2.img"
adb reboot
```

---

## 4. Flashing Option B — Fastboot or FDL2 (`spd_dump`)

- **Fastboot** (bootloader unlocked):
  ```bash
  adb reboot bootloader
  fastboot getvar current-slot
  fastboot flash boot_a release/boot.img
  fastboot reboot
  ```
- **BootROM / FDL2 (`spd_dump`)**: follow `docs/ROOT_WITH_KERNELSU.md` in `daddyparodz/moto-e20-aruba-unlock`, substituting `release/boot.img` (`4133b58bf02daf4fbdaee16de2414b4d311cd8af62bb71e6e9f2e2af0a948884`). On Linux hosts, stop `ModemManager` (`sudo systemctl stop ModemManager`) before entering BootROM (`1782:4d00`).

---

## 5. Post-Boot Verification

```bash
adb shell uname -a
# Expected: 4.14.199+-ab8ddaf ...

adb shell "zcat /proc/config.gz | grep -E 'CONFIG_KSU|CONFIG_USB_CONFIGFS_F_HID|CONFIG_USB_F_HID'"
# Expected: all four =y

adb shell "su -c 'id; id -Z; grep CapEff /proc/self/status'"
# Expected: uid=0(root), u:r:su:s0, CapEff: ffffffffffffffff

# Verify native 32-bit ksud sepolicy works (zero 'sepol:' errors in dmesg)
adb shell "su -c '/data/adb/ksud sepolicy patch \"allow appdomain device chr_file { getattr }\" && dmesg | grep -i \"sepol:\" | tail -n 5'"
```

> **Note on KernelSU Manager first recognition:** If `manager.apk` was already installed before flashing this kernel, `track_throne` only re-scans when Android updates `packages.list`. If Manager briefly shows *Unsupported* / *Not installed*, run `adb shell "su -c '/data/adb/ksud debug set-manager'"` once (or install/update any APK).

---

## 6. Recovery / Rollback

Keep `boot_a-backup.img` and the stock `stock-boot.img` safe. If the device ever fails to boot, enter BootROM (`Vol+ + Vol-` while powered off) and restore `boot_a` via `spd_dump` (`w boot_a /path/to/stock-boot.img`, followed by `r boot_a` SHA-256 verification and `poweroff`).
