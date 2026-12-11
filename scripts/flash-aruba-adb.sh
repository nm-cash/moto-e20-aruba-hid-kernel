#!/usr/bin/env bash
# Fast programmatic flasher/wiper for Moto E20 (aruba / XT2155-1) over ADB + fastbootd.
# Eliminates FDL2 / spd_dump completely for kernel updates, super updates, and clean wipes.
#
# Usage:
#   ./scripts/flash-aruba-adb.sh --boot /path/to/boot_a-v4-avbkeys.img [--yes]
#   ./scripts/flash-aruba-adb.sh --super /path/to/output-super-dir [--wipe] [--yes]
#   ./scripts/flash-aruba-adb.sh --product /path/to/output-super-dir [--wipe] [--yes]
#   ./scripts/flash-aruba-adb.sh --wipe-only [--yes]
#
# Safety guarantees:
#   - NEVER touches stock vbmeta_a (preserves Motorola DHTB trailer at 0x0FFE00) or vendor_a.
#   - Verifies active slot is _a and full 64 MiB SHA-256 readback after flashing boot_a.
#   - Clears package_cache + dalvik-cache before non-wipe super/product updates to prevent bootloops.
#   - Uses stock recovery BCB (--wipe_data in misc) when --wipe is requested so FBE/inlinecrypt f2fs stays valid.

set -euo pipefail

BOOT_IMG=""
SUPER_DIR=""
MODE=""
WIPE=0
YES=0

usage() {
    sed -n '2,16p' "$0"
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --boot)
            BOOT_IMG="${2:?Missing boot image path}"
            [[ -z "$MODE" ]] && MODE="boot"
            shift 2
            ;;
        --super)
            SUPER_DIR="${2:?Missing super output directory}"
            MODE="super"
            shift 2
            ;;
        --product)
            SUPER_DIR="${2:?Missing super output directory}"
            MODE="product"
            shift 2
            ;;
        --wipe)
            WIPE=1
            shift
            ;;
        --wipe-only)
            MODE="wipe-only"
            WIPE=1
            shift
            ;;
        --yes)
            YES=1
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "Unknown option: $1" >&2
            usage >&2
            exit 1
            ;;
    esac
done

[[ -n "$MODE" ]] || { usage >&2; exit 1; }

FASTBOOT="$(command -v fastboot || true)"
if [[ -z "$FASTBOOT" && -x /home/student/Downloads/borag-aosp-latinime/android-sdk/platform-tools/fastboot ]]; then
    FASTBOOT="/home/student/Downloads/borag-aosp-latinime/android-sdk/platform-tools/fastboot"
fi

make_misc_wipe_bin() {
    local out="$1"
    python3 - "$out" << 'PY'
import sys
buf = bytearray(4096)
cmd = b"boot-recovery\x00"
rec = b"recovery\n--wipe_data\n"
buf[0:len(cmd)] = cmd
buf[64:64+len(rec)] = rec
with open(sys.argv[1], "wb") as f:
    f.write(buf)
PY
}

echo "=== ARUBA FAST ADB/FASTBOOTD FLASH PLAN (ZERO FDL2) ==="
echo "  Mode        : $MODE"
[[ -n "$BOOT_IMG" ]] && echo "  boot_a      : $BOOT_IMG"
[[ -n "$SUPER_DIR" ]] && echo "  super dir   : $SUPER_DIR"
echo "  Clean wipe  : $([[ "$WIPE" -eq 1 ]] && echo 'YES (stock recovery BCB --wipe_data via misc)' || echo 'NO (preserves KeePassDX & userdata)')"
echo ""

if [[ -n "$BOOT_IMG" ]]; then
    [[ -f "$BOOT_IMG" ]] || { echo "ERROR: boot image not found: $BOOT_IMG" >&2; exit 1; }
    BSZ="$(stat -c%s "$BOOT_IMG")"
    if [[ "$BSZ" -ne 67108864 ]]; then
        echo "ERROR: boot_a image must be exactly 67108864 bytes (64 MiB), got $BSZ" >&2
        exit 1
    fi
fi

if [[ "$YES" -ne 1 ]]; then
    echo "Dry-run only. Re-run with --yes to execute."
    exit 0
fi

echo "[*] Checking ADB connection, root shell, and active slot..."
adb get-state >/dev/null
adb shell "su -c 'id'" | grep -q "uid=0"
SLOT="$(adb shell "getprop ro.boot.slot_suffix" | tr -d '\r\n')"
if [[ "$SLOT" != "_a" ]]; then
    echo "ERROR: Expected active slot _a, got '$SLOT'. Aborting for safety." >&2
    exit 1
fi
echo "[+] ADB root OK, active slot = $SLOT"

if [[ -n "$BOOT_IMG" ]]; then
    EXP_SHA="$(sha256sum "$BOOT_IMG" | awk '{print $1}')"
    echo "[*] Flashing boot_a (64 MiB) via ADB su + dd..."
    adb push "$BOOT_IMG" /data/local/tmp/boot_a_new.img
    adb shell "su -c 'dd if=/data/local/tmp/boot_a_new.img of=/dev/block/by-name/boot_a bs=4194304 conv=fsync && sync && rm -f /data/local/tmp/boot_a_new.img'"
    echo "[*] Verifying full 64 MiB SHA-256 readback from /dev/block/by-name/boot_a..."
    ACT_SHA="$(adb shell "su -c 'sha256sum /dev/block/by-name/boot_a'" | awk '{print $1}')"
    if [[ "$EXP_SHA" != "$ACT_SHA" ]]; then
        echo "CRITICAL: boot_a SHA-256 mismatch! expected=$EXP_SHA actual=$ACT_SHA" >&2
        echo "DO NOT REBOOT YET — reflash a known-good boot_a backup immediately!" >&2
        exit 1
    fi
    echo "[+] boot_a readback verified: $ACT_SHA"
fi

if [[ "$MODE" == "boot" && "$WIPE" -eq 0 ]]; then
    echo "[*] Rebooting into Android (zero wipe)..."
    adb reboot
    echo "[+] Done! Wait ~30s for boot_completed."
    exit 0
fi

if [[ "$MODE" == "wipe-only" ]]; then
    MISC_TMP="$(mktemp /tmp/aruba-misc-wipe.XXXXXX.bin)"
    trap 'rm -f "$MISC_TMP"' EXIT
    make_misc_wipe_bin "$MISC_TMP"
    echo "[*] Writing BCB --wipe_data to /dev/block/by-name/misc and rebooting to stock recovery..."
    adb push "$MISC_TMP" /data/local/tmp/misc-wipe.bin
    adb shell "su -c 'dd if=/data/local/tmp/misc-wipe.bin of=/dev/block/by-name/misc bs=4096 conv=fsync && sync && rm -f /data/local/tmp/misc-wipe.bin'"
    adb reboot recovery
    echo "[+] Triggered clean stock recovery factory reset (no FDL2 needed)."
    exit 0
fi

# Super or product update via userspace fastbootd
[[ -n "$FASTBOOT" ]] || { echo "ERROR: fastboot binary not found in PATH." >&2; exit 1; }

if [[ "$WIPE" -eq 0 ]]; then
    echo "[*] Clearing package_cache & dalvik-cache for clean in-place update (zero wipe)..."
    adb shell "su -c 'rm -rf /data/system/package_cache/* /data/dalvik-cache/arm/* /data/dalvik-cache/arm64/* && sync'"
fi

echo "[*] Rebooting into userspace fastbootd..."
adb reboot fastboot
sleep 4
IS_US="$("$FASTBOOT" getvar is-userspace 2>&1 || true)"
if ! echo "$IS_US" | grep -qi "is-userspace: yes"; then
    echo "ERROR: Device did not enter userspace fastbootd (got: $IS_US)." >&2
    exit 1
fi
echo "[+] In userspace fastbootd (vbmeta_a & vendor_a left 100% stock)."

if [[ "$MODE" == "product" ]]; then
    "$FASTBOOT" flash vbmeta_product_a "$SUPER_DIR/vbmeta_product_a.img"
    "$FASTBOOT" flash product_a "$SUPER_DIR/product_a.sparse.img"
elif [[ "$MODE" == "super" ]]; then
    "$FASTBOOT" flash vbmeta_system_a "$SUPER_DIR/vbmeta_system_a.img"
    "$FASTBOOT" flash vbmeta_system_ext_a "$SUPER_DIR/vbmeta_system_ext_a.img"
    "$FASTBOOT" flash vbmeta_product_a "$SUPER_DIR/vbmeta_product_a.img"
    "$FASTBOOT" flash system_a "$SUPER_DIR/system_a.sparse.img"
    "$FASTBOOT" flash system_ext_a "$SUPER_DIR/system_ext_a.sparse.img"
    "$FASTBOOT" flash product_a "$SUPER_DIR/product_a.sparse.img"
fi

if [[ "$WIPE" -eq 1 ]]; then
    MISC_TMP="$(mktemp /tmp/aruba-misc-wipe.XXXXXX.bin)"
    trap 'rm -f "$MISC_TMP"' EXIT
    make_misc_wipe_bin "$MISC_TMP"
    echo "[*] Flashing misc-wipe.bin for clean stock recovery --wipe_data..."
    "$FASTBOOT" flash misc "$MISC_TMP"
fi

echo "[*] Rebooting..."
"$FASTBOOT" reboot
echo "[+] Flash complete!"
