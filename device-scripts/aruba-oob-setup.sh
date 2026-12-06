#!/system/bin/sh
# Idempotent boot_completed OOB provisioner for Aruba Air-Gap Keychain.
# Runs once after Factory Reset (guarded by /data/adb/.oob_applied).

SRC="/system_ext/share/aruba-oob"
FLAG="/data/adb/.oob_applied"

[ -f "$FLAG" ] && exit 0

# Wait briefly for PackageManager / Settings / Launcher3 / UIMode services on cold first boot
sleep 6

# 1. Bypass removed SetupWizard so Android 11 boots directly to Launcher3
settings put global device_provisioned 1
settings put secure user_setup_complete 1

# 2. Disable orphaned Motorola channel-id telemetry service/receiver inside Settings
#    (prevents "Settings keeps stopping" popup after physical removal of MotorolaSettingsProvider)
pm disable com.android.settings/com.android.settings.MotorolaChannelIdReceiver 2>/dev/null || true
pm disable com.android.settings/com.android.settings.MotorolaChannelIdService 2>/dev/null || true

# 3. Enable Dark Mode ON, manual 70% brightness (auto-brightness OFF), & Vibrate-only silent profile (no Motorola ringtone)
cmd uimode night yes 2>/dev/null || true
settings put secure ui_night_mode 2
settings put system screen_brightness_mode 0
settings put system screen_brightness 55
settings put system screen_brightness_float 0.212373
settings put global mode_ringer 1
settings put global zen_mode_ringer_level 1
cmd media_session volume --stream 2 --set 0 2>/dev/null || true
settings put system ringtone null
settings put system ringtone1 null
settings put system notification_sound null
settings put system alarm_alert null
settings put system ringtone_set 1
settings put system ringtone_set1 1
settings put system notification_sound_set 1
settings put system alarm_alert_set 1
settings put system sound_effects_enabled 0
settings put system lockscreen_sounds_enabled 0
settings put system dtmf_tone 0

# 4. Enable Native Android Files (DocumentsUI) in the app drawer
pm enable com.android.documentsui/com.android.documentsui.LauncherActivity 2>/dev/null || true

# 5. Enforce Off-Grid / Air-Gap network & sensor settings
settings put global airplane_mode_on 1
am broadcast -a android.intent.action.AIRPLANE_MODE --ez state true --user 0 2>/dev/null || true
svc wifi disable 2>/dev/null || true
svc bluetooth disable 2>/dev/null || true
svc data disable 2>/dev/null || true
settings put global wifi_scan_always_enabled 0
settings put global ble_scan_always_enabled 0
settings put global network_recommendations_enabled 0
settings put global captive_portal_mode 0
settings put secure location_mode 0

# Disable Unisoc accelerometer buffer
echo 0 > /sys/devices/platform/sprd-sensorhub/iio:device0/scan_elements/in_accel_x_en 2>/dev/null || true
echo 0 > /sys/devices/platform/sprd-sensorhub/iio:device0/scan_elements/in_accel_y_en 2>/dev/null || true
echo 0 > /sys/devices/platform/sprd-sensorhub/iio:device0/scan_elements/in_accel_z_en 2>/dev/null || true
echo 0 > /sys/bus/iio/devices/iio:device0/buffer/enable 2>/dev/null || true

# Release leaked modem_control sysfs wakelock so Deep Sleep works immediately
echo modem_control > /sys/power/wake_unlock 2>/dev/null || true

# 6. Pre-configure AOSP Keyboard (native English US + Spanish Latin America with ñ, Globe switch to Magikeyboard, Dark theme)
L_UID=$(pm list packages -U com.android.inputmethod.latin 2>/dev/null | sed -n 's/.*uid:\([0-9]*\).*/\1/p')
if [ -n "$L_UID" ]; then
    L_PREF_DIR="/data/user_de/0/com.android.inputmethod.latin/shared_prefs"
    mkdir -p "$L_PREF_DIR"
    cat > "$L_PREF_DIR/com.android.inputmethod.latin_preferences.xml" <<'XML'
<?xml version='1.0' encoding='utf-8' standalone='yes' ?>
<map>
    <boolean name="pref_show_language_switch_key" value="true" />
    <boolean name="pref_include_other_imes_in_language_switch_list" value="true" />
    <boolean name="pref_suppress_language_switch_key" value="false" />
    <string name="pref_keyboard_theme_20140509">4</string>
</map>
XML
    chown -R "$L_UID:$L_UID" "$L_PREF_DIR"
    chmod 0771 "$L_PREF_DIR"
    chmod 0660 "$L_PREF_DIR/com.android.inputmethod.latin_preferences.xml"
    restorecon -R "/data/user_de/0/com.android.inputmethod.latin" 2>/dev/null || true
fi

pm enable com.android.inputmethod.latin 2>/dev/null || true
# Native AOSP subtypes: en_US (-921088104) + es_419 (-1572971239) + KeePassDX Magikeyboard
settings put secure enabled_input_methods "com.android.inputmethod.latin/.LatinIME;-921088104;-1572971239:com.kunzisoft.keepass.libre/com.kunzisoft.keepass.credentialprovider.magikeyboard.MagikeyboardService"
settings put secure default_input_method "com.android.inputmethod.latin/.LatinIME"
settings put secure autofill_service "com.kunzisoft.keepass.libre/com.kunzisoft.keepass.credentialprovider.autofill.KeeAutofillService"

# 7. Pre-configure FOSS Browser: homepage = http://127.0.0.1:8787, single bookmark = Aruba Vault (Ninja4.db v4)
F_UID=$(pm list packages -U de.baumann.browser 2>/dev/null | sed -n 's/.*uid:\([0-9]*\).*/\1/p')
if [ -n "$F_UID" ]; then
    am force-stop de.baumann.browser 2>/dev/null || true
    F_BASE="/data/user/0/de.baumann.browser"
    mkdir -p "$F_BASE/shared_prefs" "$F_BASE/databases"
    cat > "$F_BASE/shared_prefs/de.baumann.browser_preferences.xml" <<'XML'
<?xml version='1.0' encoding='utf-8' standalone='yes' ?>
<map>
    <string name="favoriteURL">http://127.0.0.1:8787</string>
    <string name="start_tab">0</string>
    <string name="openTabs">http://127.0.0.1:8787/</string>
    <string name="mCurrentUrl">http://127.0.0.1:8787/</string>
    <string name="searchInput">http://127.0.0.1:8787</string>
    <boolean name="profileStandard_javascript" value="true" />
    <boolean name="profileStandard_cookies" value="true" />
    <boolean name="profileStandard_dom" value="true" />
    <boolean name="profileStandard_images" value="true" />
    <boolean name="profileStandard_night" value="true" />
    <boolean name="profileStandard_location" value="false" />
    <boolean name="profileStandard_camera" value="false" />
    <boolean name="profileStandard_microphone" value="false" />
    <boolean name="profileStandard_cookiesThirdParty" value="false" />
    <boolean name="sp_autofill" value="true" />
    <boolean name="show_overview" value="false" />
    <string name="saved_menu">yes</string>
    <string name="saved_redirect_ok">yes</string>
    <string name="saved_key_ok">yes</string>
    <string name="profile">profileStandard</string>
</map>
XML
    if [ -f "$SRC/Ninja4.db" ]; then
        cp -f "$SRC/Ninja4.db" "$F_BASE/databases/Ninja4.db"
        rm -f "$F_BASE/databases/Ninja4.db-journal"
    fi
    chown -R "$F_UID:$F_UID" "$F_BASE/shared_prefs" "$F_BASE/databases"
    chmod 0771 "$F_BASE/shared_prefs" "$F_BASE/databases"
    chmod 0660 "$F_BASE/shared_prefs/de.baumann.browser_preferences.xml"
    [ -f "$F_BASE/databases/Ninja4.db" ] && chmod 0660 "$F_BASE/databases/Ninja4.db"
    restorecon -R "$F_BASE" 2>/dev/null || true
fi

# 8. Pre-configure Launcher3: clean empty desktop + Settings & FOSS Browser side-by-side bottom-right
LN_UID=$(pm list packages -U com.android.launcher3 2>/dev/null | sed -n 's/.*uid:\([0-9]*\).*/\1/p')
if [ -n "$LN_UID" ] && [ -f "$SRC/launcher.db" ]; then
    am force-stop com.android.launcher3 2>/dev/null || true
    LN_BASE="/data/user/0/com.android.launcher3"
    mkdir -p "$LN_BASE/databases" "$LN_BASE/shared_prefs"
    cp -f "$SRC/launcher.db" "$LN_BASE/databases/launcher.db"
    rm -f "$LN_BASE/databases/launcher.db-journal"
    cat > "$LN_BASE/shared_prefs/com.android.launcher3.prefs.xml" <<'XML'
<?xml version='1.0' encoding='utf-8' standalone='yes' ?>
<map>
    <string name="migration_src_workspace_size">5,5</string>
    <boolean name="launcher.apps_view_shown" value="true" />
    <boolean name="pref_add_icon_to_home" value="false" />
    <int name="migration_src_hotseat_count" value="5" />
    <string name="sdcard_apps">[]</string>
    <boolean name="launcher.first_load_complete" value="true" />
    <string name="idp_grid_name">5_by_5</string>
    <boolean name="launcher.shelf_bounce_seen" value="true" />
</map>
XML
    chown -R "$LN_UID:$LN_UID" "$LN_BASE/databases" "$LN_BASE/shared_prefs"
    chmod 0771 "$LN_BASE/databases" "$LN_BASE/shared_prefs"
    chmod 0660 "$LN_BASE/databases/launcher.db" "$LN_BASE/shared_prefs/com.android.launcher3.prefs.xml"
    restorecon -R "$LN_BASE" 2>/dev/null || true
    am force-stop com.android.launcher3 2>/dev/null || true
fi

# 9. Bind KernelSU Manager UID
KSU_UID=$(pm list packages -U me.weishu.kernelsu 2>/dev/null | sed -n 's/.*uid:\([0-9]*\).*/\1/p')
if [ -n "$KSU_UID" ] && [ -x /data/adb/ksud ]; then
    /data/adb/ksud debug set-manager me.weishu.kernelsu 2>/dev/null || true
fi

date +%s > "$FLAG"
chmod 0600 "$FLAG"
exit 0
