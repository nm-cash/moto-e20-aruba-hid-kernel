#!/usr/bin/env bash
# Portable one-shot post-flash / post-factory-reset provisioning script
# for Moto e20 (aruba / XT2155-1 & XT2155-3) USB HID Password Manager.
#
# Optional env vars:
#   ARUBA_UNLOCK_DIR - path to cloned daddyparodz/moto-e20-aruba-unlock (for files/root/ksud & manager.apk)
#   APKS_DIR         - directory containing KeePassDX / FOSS Browser / Termux / USB HID Client APKs
set -euo pipefail

REPO_DIR="$(cd "$(dirname "$0")/.." && pwd)"
ARUBA_UNLOCK_DIR="${ARUBA_UNLOCK_DIR:-$(dirname "$REPO_DIR")/moto-e20-aruba-unlock}"
APKS_DIR="${APKS_DIR:-$REPO_DIR/apks}"
KEYCHAIND_BIN="${KEYCHAIND_BIN:-$REPO_DIR/hid-keychain/hid-keychaind}"

if [ ! -f "$KEYCHAIND_BIN" ]; then
  echo "[!] Missing compiled $KEYCHAIND_BIN. Run hid-keychain/build-keychaind.sh first." >&2
  exit 1
fi

echo "[1/5] Waiting for ADB device..."
adb wait-for-device
adb devices -l

echo "[2/5] Pushing scripts and hid-keychaind..."
ARUBA_ROOT="$ARUBA_UNLOCK_DIR/files/root"
[ -f "$ARUBA_ROOT/ksud" ] && adb push "$ARUBA_ROOT/ksud" /data/local/tmp/ksud-armv7
adb push "$REPO_DIR/device-scripts/setup-hid-gadget.sh" /data/local/tmp/setup-hid-gadget.sh
adb push "$REPO_DIR/device-scripts/hid-type.sh" /data/local/tmp/hid-type.sh
adb push "$KEYCHAIND_BIN" /data/local/tmp/hid-keychaind

echo "[3/5] Installing into /data/adb and configuring boot hooks..."
adb shell "su -c '
mkdir -p /data/adb/ksu/bin /data/adb/post-fs-data.d /data/adb/service.d

if [ ! -f /data/adb/ksud ] && [ -f /data/local/tmp/ksud-armv7 ]; then
    cp /data/local/tmp/ksud-armv7 /data/adb/ksud
    chown 0:0 /data/adb/ksud
    chmod 0755 /data/adb/ksud
fi

pkill -x hid-keychaind 2>/dev/null || true
cp /data/local/tmp/setup-hid-gadget.sh /data/adb/setup-hid-gadget.sh
cp /data/local/tmp/hid-type.sh /data/adb/hid-type.sh
cp /data/local/tmp/hid-keychaind /data/adb/hid-keychaind
chmod 0755 /data/adb/setup-hid-gadget.sh /data/adb/hid-type.sh /data/adb/hid-keychaind

[ -f /data/adb/ksud ] && ln -sf /data/adb/ksud /data/adb/ksu/bin/ksud

cat <<\"EOF\" > /data/adb/post-fs-data.d/10-ksud-path.sh
#!/system/bin/sh
[ -f /data/adb/ksud ] && ln -sf /data/adb/ksud /data/adb/ksu/bin/ksud
EOF
chmod 0755 /data/adb/post-fs-data.d/10-ksud-path.sh

cat <<\"EOF\" > /data/adb/service.d/95-hid-keychain.sh
#!/system/bin/sh
pkill -x hid-keychaind 2>/dev/null || true
nohup /data/adb/hid-keychaind </dev/null >/dev/null 2>&1 &
EOF
chmod 0755 /data/adb/service.d/95-hid-keychain.sh

sh /data/adb/service.d/95-hid-keychain.sh
sleep 1
ps -ef | grep hid-keychaind | grep -v grep || true
'"

echo "[4/5] Installing optional APKs (if present)..."
for apk in \
    "$ARUBA_ROOT/manager.apk" \
    "$APKS_DIR"/KeePassDX*.apk \
    "$APKS_DIR"/foss-browser*.apk \
    "$APKS_DIR"/android-hid-client*.apk \
    "$APKS_DIR"/termux*.apk; do
    if [ -f "$apk" ]; then
        echo "  Installing $(basename "$apk")..."
        adb install -r "$apk"
    fi
done

echo "[5/5] Enabling KeePassDX Magikeyboard (if installed)..."
adb shell "ime enable com.kunzisoft.keepass.libre/com.kunzisoft.keepass.credentialprovider.magikeyboard.MagikeyboardService" 2>/dev/null || true

if [ "${1:-}" = "--offgrid" ] && [ -x "$REPO_DIR/scripts/aruba-offgrid-profile.sh" ]; then
    echo "[+] Applying off-grid debloat & hardening profile..."
    "$REPO_DIR/scripts/aruba-offgrid-profile.sh" --apply --all
fi

echo ""
echo "[+] DONE! Open http://127.0.0.1:8787 in the phone browser."
echo "    Optional: run $REPO_DIR/scripts/aruba-offgrid-profile.sh --apply --all for full off-grid debloat."
