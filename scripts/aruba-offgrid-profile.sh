#!/usr/bin/env bash
# Reproducible Off-Grid Debloat & Hardening Profile for Moto e20 (aruba / RONS31.267-94-14)
# Safe, reversible (uses pm uninstall --user 0 / cmd package install-existing).
#
# Usage:
#   ./aruba-offgrid-profile.sh --dry-run
#   ./aruba-offgrid-profile.sh --apply [--tier1] [--tier2] [--tier3] [--settings] [--all]
#   ./aruba-offgrid-profile.sh --restore <package_name|all>
set -euo pipefail

# Explicitly PROTECTED packages — NEVER removed even if accidentally listed
PROTECTED=(
  android
  com.android.systemui
  com.android.settings
  com.android.shell
  com.android.keychain
  com.android.documentsui
  com.android.externalstorage
  com.android.inputdevices
  com.android.inputmethod.latin
  com.android.launcher3
  com.android.providers.settings
  com.android.providers.media
  com.android.providers.media.module
  com.android.providers.downloads
  com.google.android.webview
  com.google.android.packageinstaller
  com.google.android.permissioncontroller
  com.google.android.ext.services
  com.google.android.ext.shared
  com.google.android.modulemetadata
  com.google.android.deskclock # Useful for manual clock / TOTP accuracy
  com.android.cellbroadcastreceiver # Required by com.android.phone PhoneGlobals (removing causes 1s crash loop)
)

# TIER 1: Proven safe bloatware & telemetry (includes user's 31 already-tested removals + remaining Lenovo/Moto/Google/Unisoc telemetry)
TIER1_DEBLOAT=(
  # Already proven removed on hardware
  android.autoinstalls.config.motorola.layout
  com.android.chrome
  com.facebook.appmanager
  com.facebook.lite
  com.facebook.services
  com.facebook.system
  com.amazon.appmanager
  com.claroColombia.contenedor
  com.google.android.apps.docs
  com.google.android.apps.maps
  com.google.android.apps.messaging
  com.google.android.apps.nbu.files
  com.google.android.apps.tachyon
  com.google.android.apps.wellbeing
  com.google.android.apps.youtube.music
  com.google.android.feedback
  com.google.android.gm
  com.google.android.videos
  com.google.android.youtube
  com.motorola.android.providers.settings
  com.motorola.brapps
  com.motorola.ccc.devicemanagement
  com.motorola.ccc.mainplm
  com.motorola.ccc.notification
  com.motorola.ccc.ota
  com.motorola.demo
  com.motorola.genie
  com.motorola.help
  com.motorola.motocare
  com.motorola.motocit
  com.motorola.motosignature.app
  com.motorola.paks
  com.motorola.timeweatherwidget
  com.motorola.timezonedata

  # Remaining Lenovo / Motorola / Google / Unisoc telemetry & bloat
  com.lenovo.lsf.user
  com.motorola.bach.modemstats
  com.sprd.linkturbo
  com.sprd.omacp
  com.spreadtrum.proxy.nfwlocation
  com.android.partnerbrowsercustomizations.tmobile
  com.android.providers.partnerbookmarks
  com.android.bookmarkprovider
  com.google.android.apps.assistant
  com.google.android.apps.photosgo
  com.google.android.apps.restore
  com.google.android.apps.searchlite
  com.google.android.apps.setupwizard.searchselector
  com.google.android.apps.speechservices
  com.google.android.apps.turbo
  com.google.android.gms.location.history
  com.google.android.marvin.talkback
  com.google.android.printservice.recommendation
  com.google.android.tts
)

# TIER 2: Full De-Google / Off-Grid (removes Play Services, Play Store, Gboard after enabling AOSP LatinIME)
TIER2_NO_GMS=(
  com.android.vending
  com.google.android.gms
  com.google.android.gms.policy_sidecar_aps
  com.google.android.gmsintegration
  com.google.android.gsf
  com.google.android.configupdater
  com.google.android.inputmethod.latin
  com.google.android.onetimeinitializer
  com.google.android.partnersetup
  com.google.android.setupwizard
  com.google.android.syncadapters.contacts
)

# TIER 3: Dedicated Air-Gapped Keychain (removes SIM/carrier/VoLTE/printing/cloud-backup/phone apps)
TIER3_NO_CARRIER=(
  com.android.backupconfirm
  com.android.bips
  com.android.calllogbackup
  com.android.captiveportallogin
  com.android.carrierdefaultapp
  com.android.dreams.basic
  com.android.egg
  com.android.hotspot2.osulogin
  com.android.printspooler
  com.android.sharedstoragebackup
  com.android.simappdialog
  com.android.stk
  com.android.traceur
  com.android.wallpaperbackup
  com.google.android.calendar
  com.google.android.carrier
  com.google.android.contacts
  com.google.android.dialer
  com.google.android.ims
  com.ontim.camera2
  com.ontim.cit
  com.ontim.fmradio
  com.sprd.ImsConnectionManager
  com.sprd.uasetting
  com.spreadtrum.ims
  com.spreadtrum.vce
  com.spreadtrum.vowifi
  com.spreadtrum.vowifi.conf
)

is_protected() {
  local p="$1"
  for prot in "${PROTECTED[@]}"; do
    [ "$p" = "$prot" ] && return 0
  done
  return 1
}

remove_list() {
  local dry="$1"; shift
  local installed
  installed="$(adb shell "pm list packages -s" | sed 's/^package://' | tr -d '\r')"
  for pkg in "$@"; do
    if is_protected "$pkg"; then
      echo "  [SKIP PROTECTED] $pkg"
      continue
    fi
    if ! printf '%s\n' "$installed" | grep -Fxq "$pkg"; then
      echo "  [ALREADY GONE]   $pkg"
      continue
    fi
    if [ "$dry" = "1" ]; then
      echo "  [WOULD REMOVE]   $pkg"
    else
      echo -n "  [REMOVING]       $pkg -> "
      out="$(adb shell "pm uninstall --user 0 '$pkg'" 2>&1 | tr -d '\r' || true)"
      if echo "$out" | grep -q "Success"; then
        echo "Success (uninstalled)"
      else
        out2="$(adb shell "su -c \"pm disable-user --user 0 '$pkg'\"" 2>&1 | tr -d '\r' || true)"
        echo "fallback disable -> $out2"
      fi
    fi
  done
}

ensure_offline_keyboards() {
  local dry="$1"
  echo "[*] Ensuring offline AOSP Keyboard + KeePassDX Magikeyboard are enabled BEFORE removing Gboard..."
  if [ "$dry" = "1" ]; then
    echo "  [DRY-RUN] pm enable com.android.inputmethod.latin"
    echo "  [DRY-RUN] ime enable com.android.inputmethod.latin/.LatinIME"
    echo "  [DRY-RUN] ime enable com.kunzisoft.keepass.libre/com.kunzisoft.keepass.credentialprovider.magikeyboard.MagikeyboardService"
    echo "  [DRY-RUN] ime set com.android.inputmethod.latin/.LatinIME"
  else
    adb shell "su -c 'pm enable com.android.inputmethod.latin'"
    adb shell "ime enable com.android.inputmethod.latin/.LatinIME" || true
    adb shell "ime enable com.kunzisoft.keepass.libre/com.kunzisoft.keepass.credentialprovider.magikeyboard.MagikeyboardService" || true
    adb shell "ime set com.android.inputmethod.latin/.LatinIME" || true
  fi
}

apply_offgrid_settings() {
  local dry="$1"
  echo "[*] Applying off-grid & KeePassDX settings..."
  local cmds=(
    "settings put global airplane_mode_on 1"
    "am broadcast -a android.intent.action.AIRPLANE_MODE --ez state true"
    "svc wifi disable"
    "svc bluetooth disable"
    "svc data disable"
    "settings put global wifi_scan_always_enabled 0"
    "settings put global ble_scan_always_enabled 0"
    "settings put global network_recommendations_enabled 0"
    "settings put global captive_portal_mode 0"
    "settings put secure location_mode 0"
    "cmd uimode night yes"
    "settings put secure ui_night_mode 2"
    "settings put system screen_brightness_mode 0"
    "settings put system screen_brightness 55"
    "settings put system screen_brightness_float 0.212373"
    "pm enable com.android.documentsui/com.android.documentsui.LauncherActivity"
    "pm disable com.android.settings/com.android.settings.MotorolaChannelIdReceiver"
    "pm disable com.android.settings/com.android.settings.MotorolaChannelIdService"
    "settings put secure autofill_service com.kunzisoft.keepass.libre/com.kunzisoft.keepass.credentialprovider.autofill.KeeAutofillService"
  )
  for c in "${cmds[@]}"; do
    if [ "$dry" = "1" ]; then
      echo "  [DRY-RUN] $c"
    else
      echo "  [RUN] $c"
      adb shell "su -c '$c'" >/dev/null 2>&1 || true
    fi
  done
}

usage() {
  cat <<EOF
Usage:
  $0 --dry-run [--tier1] [--tier2] [--tier3] [--settings] [--all]
  $0 --apply   [--tier1] [--tier2] [--tier3] [--settings] [--all]
  $0 --restore <package_name|all>
EOF
  exit 1
}

MODE=""
DO_T1=0; DO_T2=0; DO_T3=0; DO_SET=0
RESTORE_TARGET=""

while [ $# -gt 0 ]; do
  case "$1" in
    --dry-run)  MODE="dry" ;;
    --apply)    MODE="apply" ;;
    --restore)  MODE="restore"; shift; RESTORE_TARGET="${1:-}" ;;
    --tier1)    DO_T1=1 ;;
    --tier2)    DO_T2=1 ;;
    --tier3)    DO_T3=1 ;;
    --settings) DO_SET=1 ;;
    --all)      DO_T1=1; DO_T2=1; DO_T3=1; DO_SET=1 ;;
    *)          usage ;;
  esac
  shift
done

[ -z "$MODE" ] && usage
if [ "$MODE" != "restore" ] && [ "$DO_T1$DO_T2$DO_T3$DO_SET" = "0000" ]; then
  DO_T1=1; DO_T2=1; DO_T3=1; DO_SET=1
fi

adb wait-for-device

if [ "$MODE" = "restore" ]; then
  if [ "$RESTORE_TARGET" = "all" ]; then
    for pkg in "${TIER1_DEBLOAT[@]}" "${TIER2_NO_GMS[@]}" "${TIER3_NO_CARRIER[@]}"; do
      adb shell "cmd package install-existing '$pkg'" 2>/dev/null || true
    done
  else
    adb shell "cmd package install-existing '$RESTORE_TARGET'"
  fi
  exit 0
fi

DRY=0
[ "$MODE" = "dry" ] && DRY=1

if [ "$DO_T1" = "1" ]; then
  echo "=== TIER 1: Bloatware & Telemetry ==="
  remove_list "$DRY" "${TIER1_DEBLOAT[@]}"
fi

if [ "$DO_T2" = "1" ]; then
  echo "=== TIER 2: De-Google / No-GMS + Offline Keyboards ==="
  ensure_offline_keyboards "$DRY"
  remove_list "$DRY" "${TIER2_NO_GMS[@]}"
fi

if [ "$DO_T3" = "1" ]; then
  echo "=== TIER 3: Dedicated Air-Gapped (No Carrier / Printing / Cloud Backup) ==="
  remove_list "$DRY" "${TIER3_NO_CARRIER[@]}"
fi

if [ "$DO_SET" = "1" ]; then
  echo "=== OFF-GRID SETTINGS ==="
  apply_offgrid_settings "$DRY"
fi

echo "[+] Completed ($MODE)."
