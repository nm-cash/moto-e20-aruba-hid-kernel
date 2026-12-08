#!/system/bin/sh
# Idempotent post-fs-data seeder: runs BEFORE SystemServer / WallpaperManagerService /
# InputMethodManagerService start. Restores /data/adb/, Aruba Vault homescreen +
# pitch-black lockscreen wallpapers, and AOSP Spanish subtype after Factory Reset.

SRC="/system_ext/share/aruba-oob"
DST="/data/adb"

[ -d "$SRC" ] || exit 0

# 1. Seed /data/adb/ (idempotent: never overwrites existing user config)
mkdir -p "$DST" "$DST/post-fs-data.d" "$DST/service.d" "$DST/modules"
chmod 0700 "$DST"
chmod 0755 "$DST/post-fs-data.d" "$DST/service.d" "$DST/modules"

copy_if_missing() {
    local rel="$1"
    local mode="$2"
    if [ -f "$SRC/$rel" ] && [ ! -f "$DST/$rel" ]; then
        cp -f "$SRC/$rel" "$DST/$rel"
        chmod "$mode" "$DST/$rel"
        chown 0:0 "$DST/$rel"
    fi
}

copy_if_missing "ksud" 0755
copy_if_missing "hid-keychaind" 0755
copy_if_missing "aruba-ctl" 0755
copy_if_missing "setup-hid-gadget.sh" 0755
copy_if_missing "hid-type.sh" 0755
copy_if_missing "aruba-health.conf" 0600
copy_if_missing "post-fs-data.d/10-usbhid-sepolicy.sh" 0755
copy_if_missing "service.d/disable-radios.sh" 0755

# 2. Seed Wallpapers (Homescreen = Aruba Vault, Lockscreen = pure #000000 black) on fresh wipe
if [ ! -f "$DST/.oob_applied" ]; then
    WP_DIR="/data/system/users/0"
    mkdir -p "$WP_DIR"
    chown 1000:1000 "$WP_DIR"
    chmod 0700 "$WP_DIR"

    if [ -f "$SRC/aruba-vault-wallpaper.png" ] && [ -f "$SRC/black-lockscreen.png" ]; then
        cp -f "$SRC/aruba-vault-wallpaper.png" "$WP_DIR/wallpaper"
        cp -f "$SRC/aruba-vault-wallpaper.png" "$WP_DIR/wallpaper_orig"
        cp -f "$SRC/black-lockscreen.png" "$WP_DIR/wallpaper_lock"
        cp -f "$SRC/black-lockscreen.png" "$WP_DIR/wallpaper_lock_orig"
        cp -f "$SRC/wallpaper_info.xml" "$WP_DIR/wallpaper_info.xml"
        chown 1000:1000 "$WP_DIR/wallpaper" "$WP_DIR/wallpaper_orig" "$WP_DIR/wallpaper_lock" "$WP_DIR/wallpaper_lock_orig" "$WP_DIR/wallpaper_info.xml"
        chmod 0600 "$WP_DIR/wallpaper" "$WP_DIR/wallpaper_orig" "$WP_DIR/wallpaper_lock" "$WP_DIR/wallpaper_lock_orig" "$WP_DIR/wallpaper_info.xml"
        restorecon "$WP_DIR/wallpaper" "$WP_DIR/wallpaper_orig" "$WP_DIR/wallpaper_lock" "$WP_DIR/wallpaper_lock_orig" "$WP_DIR/wallpaper_info.xml" 2>/dev/null || true
    fi

    # 3. Seed AOSP Keyboard Spanish (es_US:spanish with ñ) subtype before IMMS reads subtypes.xml
    IM_DIR="/data/system/inputmethod"
    mkdir -p "$IM_DIR"
    chown 1000:1000 "$IM_DIR"
    chmod 0700 "$IM_DIR"
    if [ -f "$SRC/subtypes.xml" ]; then
        cp -f "$SRC/subtypes.xml" "$IM_DIR/subtypes.xml"
        chown 1000:1000 "$IM_DIR/subtypes.xml"
        chmod 0600 "$IM_DIR/subtypes.xml"
        restorecon -R "$IM_DIR" 2>/dev/null || true
    fi
fi

exit 0
