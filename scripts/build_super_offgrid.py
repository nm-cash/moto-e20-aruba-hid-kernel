#!/usr/bin/env python3
"""
Portable, rootless builder for Moto E20 (aruba / RONS31.267-94-14) Off-Grid
Out-of-the-Box super + vbmeta_{system,system_ext,product}_a images with
dm-verity ENFORCING (paired with stock vbmeta_a + boot_a avb_keys=).

See docs/SUPER-VBMETA-OOB.md for full prerequisites and flashing instructions.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import zipfile

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.dirname(SCRIPT_DIR)
sys.path.insert(0, SCRIPT_DIR)
import edit_ext4
import lp_tools

SELINUX_SYS = "u:object_r:system_file:s0"

# Stock ext4 payload sizes inside RONS31.267-94-14 super.img
STOCK_EXT4_SIZES = {
    "system_a": 878010368,
    "system_ext_a": 309682176,
    "product_a": 1350680576,
}

# Preload / carrier / OEM bloat directories outside standard /app + /priv-app scan
EXTRA_EXT4_DIRS = {
    "system": [
        ("com.facebook.lite",            "/system/preloadapp/fblite-stub"),
        ("com.amazon.appmanager",        "/system/priv-app/AmazonMDIP"),
        ("com.claroColombia.contenedor", "/system/priv-app/ClaroContainer"),
        ("stub-ClaroContainer",          "/system/priv-app/stub-ClaroContainer"),
    ],
    "system_ext": [
        ("com.ontim.camera2",            "/app/OntimCamera2"),
    ],
    "product": [
        ("com.google.android.apps.work.oobconfig", "/priv-app/OobConfig"),
        ("com.motorola.timezonedata",              "/motoApp/priv-app/MotoTimeZoneDataStub"),
        ("com.motorola.sysdll",                    "/motoApp/priv-app/SysDLL"),
        ("com.motorola.homelayout",                "/motoApp/app/homelayout"),
    ],
}

# Complete RONS31.267-94-14 physical debloat directory map (87 verified packages)
DEBLOAT_DIRS = {
    "system": [
        "/system/app/PAIStub",
        "/system/app/facebook-appmanager",
        "/system/priv-app/facebook-services",
        "/system/priv-app/facebook-installer",
        "/system/priv-app/MotorolaSettingsProviderExternalPrebuilt",
        "/system/priv-app/BRAppsBox",
        "/system/priv-app/Notifications",
        "/system/priv-app/3c_ota",
        "/system/priv-app/MotoHelp",
        "/system/priv-app/MotoFeedback",
        "/system/priv-app/CQATest",
        "/system/app/MotoSignatureApp",
        "/system/app/TimeWeather",
        "/system/priv-app/LenovoID",
        "/system/priv-app/ChromeHomePage",
        "/system/priv-app/PartnerBookmarksProvider",
        "/system/app/BookmarkProvider",
        "/system/app/GooglePrintRecommendationService",
        "/system/priv-app/BackupRestoreConfirmation",
        "/system/priv-app/BuiltInPrintService",
        "/system/priv-app/CallLogBackup",
        "/system/app/PlatformCaptivePortalLogin",
        "/system/app/CarrierDefaultApp",
        "/system/app/BasicDreams",
        "/system/app/EasterEgg",
        "/system/app/PrintSpooler",
        "/system/priv-app/SharedStorageBackup",
        "/system/app/SimAppDialog",
        "/system/app/Traceur",
        "/system/app/WallpaperBackup",
        "/system/app/OntimCit",
        "/system/app/OntimFMRadio",
        "/system/preloadapp/fblite-stub",
        "/system/priv-app/AmazonMDIP",
        "/system/priv-app/ClaroContainer",
        "/system/priv-app/stub-ClaroContainer",
    ],
    "system_ext": [
        "/priv-app/GoogleFeedback",
        "/priv-app/devicemanagement",
        "/app/main",
        "/priv-app/DemoMode",
        "/priv-app/MotoCare",
        "/priv-app/MotoPAKS",
        "/priv-app/ModemStatsService",
        "/app/LinkTurbo",
        "/priv-app/Omacp",
        "/priv-app/GoogleServicesFramework",
        "/priv-app/GoogleOneTimeInitializer",
        "/priv-app/SetupWizard",
        "/app/Stk",
        "/priv-app/ImsCM",
        "/app/UASetting",
        "/priv-app/ims",
        "/app/VceDaemon",
        "/priv-app/SprdVoWifiService",
        "/priv-app/SprdVoWifiConfiguration",
        "/app/OntimCamera2",
    ],
    "product": [
        "/app/Chrome",
        "/app/Drive",
        "/app/Maps",
        "/app/Messages",
        "/priv-app/FilesByGoogle",
        "/app/Duo",
        "/priv-app/Wellbeing",
        "/app/YTMusic",
        "/app/Gmail2",
        "/app/Videos",
        "/app/YouTube",
        "/priv-app/AssistantGo",
        "/app/GalleryGo",
        "/priv-app/GoogleRestore",
        "/priv-app/GoogleSearchGo",
        "/priv-app/SearchSelector",
        "/priv-app/GoogleSpeechServices",
        "/priv-app/Turbo",
        "/app/GoogleLocationHistory",
        "/app/talkback",
        "/app/GoogleTTS",
        "/priv-app/Phonesky",
        "/priv-app/GmsCoreGo",
        "/priv-app/GmsCore",
        "/app/GmsSampleIntegrationGo_2GB",
        "/priv-app/ConfigUpdater",
        "/app/LatinImeGoogleGo",
        "/priv-app/GooglePartnerSetup",
        "/app/GoogleContactsSyncAdapter",
        "/app/CalendarGoogle",
        "/priv-app/CarrierSettings",
        "/app/GoogleContacts",
        "/priv-app/GoogleDialerGo",
        "/priv-app/CarrierServices",
        "/priv-app/OobConfig",
        "/motoApp/priv-app/MotoTimeZoneDataStub",
        "/motoApp/priv-app/SysDLL",
        "/motoApp/app/homelayout",
    ],
}


def run(cmd):
    print(f"  $ {' '.join(cmd)}")
    subprocess.run(cmd, check=True)


def debloat_image(img_path: str, dirs: list[str], label: str):
    print(f"\n=== [DEBLOAT] {label} ({len(dirs)} targets) ===")
    all_cmds = []
    removed = 0
    for d in dirs:
        cmds = edit_ext4.collect_rm_cmds(img_path, d)
        if cmds:
            all_cmds.extend(cmds)
            removed += 1
    if all_cmds:
        edit_ext4.run_debugfs_file(img_path, all_cmds)
    print(f"[+] {label}: physically removed {removed} directories.")


def preinstall_product(img_path: str, work_dir: str, apks: list[tuple[str, str]], bootanim_zip: str, latinime_apk: str = ""):
    print("\n=== [PREINSTALL + BOOTANIM] product_a.ext4 ===")
    stage = os.path.join(work_dir, "stage-product-libs")
    if os.path.exists(stage):
        shutil.rmtree(stage)
    os.makedirs(stage)

    mkdirs, files = [], []
    for app_name, apk_src in apks:
        app_dir = f"/app/{app_name}"
        mkdirs.append((app_dir, 0o755, SELINUX_SYS))
        files.append((apk_src, f"{app_dir}/{app_name}.apk", 0o644, SELINUX_SYS))
        with zipfile.ZipFile(apk_src) as zf:
            arm_libs = [n for n in zf.namelist() if n.startswith("lib/armeabi-v7a/") and n.endswith(".so")]
            if arm_libs:
                mkdirs.append((f"{app_dir}/lib", 0o755, SELINUX_SYS))
                mkdirs.append((f"{app_dir}/lib/arm", 0o755, SELINUX_SYS))
                ldir = os.path.join(stage, app_name)
                os.makedirs(ldir, exist_ok=True)
                for member in arm_libs:
                    so_name = os.path.basename(member)
                    lso = os.path.join(ldir, so_name)
                    with zf.open(member) as src, open(lso, "wb") as dst:
                        shutil.copyfileobj(src, dst)
                    files.append((lso, f"{app_dir}/lib/arm/{so_name}", 0o644, SELINUX_SYS))
        print(f"  + {app_name}: {os.path.basename(apk_src)}")

    if bootanim_zip and os.path.isfile(bootanim_zip):
        files.append((bootanim_zip, "/media/bootanimation.zip", 0o644, SELINUX_SYS))
        files.append((bootanim_zip, "/media/bootanimation_lnv.zip", 0o644, SELINUX_SYS))
        print(f"  + /media/bootanimation.zip ({os.path.getsize(bootanim_zip)/1024:.1f} KiB)")

    if latinime_apk and os.path.isfile(latinime_apk):
        oat_cmds = edit_ext4.collect_rm_cmds(img_path, "/app/LatinIMENoOverride/oat")
        if oat_cmds:
            edit_ext4.run_debugfs_file(img_path, oat_cmds)
        files.append((latinime_apk, "/app/LatinIMENoOverride/LatinIMENoOverride.apk", 0o644, SELINUX_SYS))
        print(f"  + /app/LatinIMENoOverride/LatinIMENoOverride.apk (AOSP ES/EN)")

    edit_ext4.apply_additions(img_path, mkdirs, files)


def install_oob_system_ext(img_path: str, ksud_bin: str, keychaind_bin: str, work_dir: str):
    print("\n=== [OOB PERSISTENCE] system_ext_a.ext4 ===")
    dev_scripts = os.path.join(REPO_ROOT, "device-scripts")
    assets = os.path.join(dev_scripts, "oob-assets")

    health_conf = os.path.join(work_dir, "aruba-health.conf")
    with open(health_conf, "w", newline="\n") as f:
        f.write(
            "airgap_wcn=1\nairgap_modem=1\nbatt_enabled=1\nbatt_limit=80\n"
            "batt_resume=75\ncal_interval_days=14\nlast_cal_epoch=0\n"
            "total_charged_uah=0\ncharged_since_cal_uah=0\ncal_count=0\nlast_soh_x10=1000\n"
        )
    sepol_sh = os.path.join(work_dir, "10-usbhid-sepolicy.sh")
    with open(sepol_sh, "w", newline="\n") as f:
        f.write("#!/system/bin/sh\n/data/adb/ksud sepolicy patch 'allow appdomain device chr_file { open read write ioctl getattr }'\n")

    mkdirs = [
        ("/share", 0o755, SELINUX_SYS),
        ("/share/aruba-oob", 0o755, SELINUX_SYS),
        ("/share/aruba-oob/post-fs-data.d", 0o755, SELINUX_SYS),
        ("/share/aruba-oob/service.d", 0o755, SELINUX_SYS),
    ]
    files = [
        (f"{dev_scripts}/aruba-offgrid.rc", "/etc/init/aruba-offgrid.rc", 0o644, SELINUX_SYS),
        (f"{dev_scripts}/aruba-oob-seed.sh", "/bin/aruba-oob-seed.sh", 0o755, SELINUX_SYS),
        (f"{dev_scripts}/aruba-oob-setup.sh", "/bin/aruba-oob-setup.sh", 0o755, SELINUX_SYS),
        (f"{dev_scripts}/aruba-ctl", "/bin/aruba-ctl", 0o755, SELINUX_SYS),
        (ksud_bin, "/share/aruba-oob/ksud", 0o755, SELINUX_SYS),
        (keychaind_bin, "/share/aruba-oob/hid-keychaind", 0o755, SELINUX_SYS),
        (f"{dev_scripts}/aruba-ctl", "/share/aruba-oob/aruba-ctl", 0o755, SELINUX_SYS),
        (f"{dev_scripts}/setup-hid-gadget.sh", "/share/aruba-oob/setup-hid-gadget.sh", 0o755, SELINUX_SYS),
        (f"{dev_scripts}/hid-type.sh", "/share/aruba-oob/hid-type.sh", 0o755, SELINUX_SYS),
        (health_conf, "/share/aruba-oob/aruba-health.conf", 0o600, SELINUX_SYS),
        (sepol_sh, "/share/aruba-oob/post-fs-data.d/10-usbhid-sepolicy.sh", 0o755, SELINUX_SYS),
        (f"{dev_scripts}/disable-radios.sh", "/share/aruba-oob/service.d/disable-radios.sh", 0o755, SELINUX_SYS),
        (f"{assets}/aruba-vault-wallpaper.png", "/share/aruba-oob/aruba-vault-wallpaper.png", 0o644, SELINUX_SYS),
        (f"{assets}/black-lockscreen.png", "/share/aruba-oob/black-lockscreen.png", 0o644, SELINUX_SYS),
        (f"{assets}/wallpaper_info.xml", "/share/aruba-oob/wallpaper_info.xml", 0o644, SELINUX_SYS),
        (f"{assets}/subtypes.xml", "/share/aruba-oob/subtypes.xml", 0o644, SELINUX_SYS),
        (f"{assets}/launcher.db", "/share/aruba-oob/launcher.db", 0o644, SELINUX_SYS),
    ]
    edit_ext4.apply_additions(img_path, mkdirs, files)
    print(f"[+] Installed {len(files)} OOB files into system_ext_a.")


def compact_ext4(img_path: str):
    res = subprocess.run(["/usr/sbin/e2fsck", "-fy", img_path], capture_output=True, text=True)
    if res.returncode not in (0, 1):
        raise RuntimeError(f"e2fsck pre-shrink failed: {res.stderr}")
    run(["/usr/sbin/resize2fs", "-M", img_path])
    res2 = subprocess.run(["/usr/sbin/e2fsck", "-fn", img_path], capture_output=True, text=True)
    if res2.returncode != 0:
        raise RuntimeError(f"e2fsck post-shrink failed: {res2.stderr}")
    print(f"[+] Compacted {os.path.basename(img_path)}: {os.path.getsize(img_path)/1024/1024:.2f} MiB")


def sign_avb_hashtree(ext4_path: str, out_img: str, out_vbmeta: str, part_name: str, avbtool: str, key_pem: str):
    shutil.copyfile(ext4_path, out_img)
    ext4_sz = os.path.getsize(out_img)
    raw_target = int(ext4_sz * 1.02) + 2 * 1024 * 1024
    part_sz = ((raw_target + 65535) // 65536) * 65536

    run([
        "python3", avbtool, "add_hashtree_footer",
        "--image", out_img,
        "--partition_name", part_name,
        "--partition_size", str(part_sz),
        "--hash_algorithm", "sha1",
        "--do_not_generate_fec",
        "--prop", f"com.android.build.{part_name}.fingerprint:motorola/aruba/aruba:11/RONS31.267-94-14/8ddaf:user/release-keys",
        "--prop", f"com.android.build.{part_name}.os_version:11",
        "--prop", f"com.android.build.{part_name}.security_patch:2023-09-05",
    ])
    run([
        "python3", avbtool, "make_vbmeta_image",
        "--output", out_vbmeta,
        "--include_descriptors_from_image", out_img,
        "--key", key_pem,
        "--algorithm", "SHA256_RSA4096",
        "--rollback_index", "3",
        "--padding_size", "4096",
    ])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--stock-super", required=True, help="Path to stock 4.0 GiB super.img dump")
    ap.add_argument("--work-dir", required=True, help="Scratch directory (needs ~10 GiB free)")
    ap.add_argument("--out-dir", required=True, help="Output directory for signed images")
    ap.add_argument("--avbtool", required=True, help="Path to avbtool.py")
    ap.add_argument("--key-pem", required=True, help="Path to RSA-4096 signing key (.pem)")
    ap.add_argument("--ksud", required=True, help="Path to ARMv7 ksud binary")
    ap.add_argument("--keychaind", required=True, help="Path to static ARM64 hid-keychaind binary")
    ap.add_argument("--bootanim", default="", help="Optional 720x1600 bootanimation.zip")
    ap.add_argument("--latinime-apk", default="", help="Optional patched AOSP LatinIMENoOverride.apk with ES/EN method.xml")
    ap.add_argument("--apk", action="append", default=[], metavar="NAME=PATH",
                    help="Repeatable preinstall app (e.g. --apk KeePassDX=KeePassDX.apk)")
    args = ap.parse_args()

    unpacked = os.path.join(args.work_dir, "unpacked")
    os.makedirs(args.work_dir, exist_ok=True)
    os.makedirs(args.out_dir, exist_ok=True)

    lp_tools.cmd_unpack(args.stock_super, unpacked)

    for name, orig_sz in STOCK_EXT4_SIZES.items():
        dst = os.path.join(args.work_dir, f"{name}.ext4")
        shutil.copyfile(os.path.join(unpacked, f"{name}.img"), dst)
        os.truncate(dst, orig_sz)

    debloat_image(os.path.join(args.work_dir, "system_a.ext4"), DEBLOAT_DIRS["system"], "system_a")
    debloat_image(os.path.join(args.work_dir, "system_ext_a.ext4"), DEBLOAT_DIRS["system_ext"], "system_ext_a")
    debloat_image(os.path.join(args.work_dir, "product_a.ext4"), DEBLOAT_DIRS["product"], "product_a")

    apks = [tuple(kv.split("=", 1)) for kv in args.apk]
    preinstall_product(os.path.join(args.work_dir, "product_a.ext4"), args.work_dir, apks, args.bootanim, args.latinime_apk)
    install_oob_system_ext(os.path.join(args.work_dir, "system_ext_a.ext4"), args.ksud, args.keychaind, args.work_dir)

    for part in ("system", "system_ext", "product"):
        ext4 = os.path.join(args.work_dir, f"{part}_a.ext4")
        compact_ext4(ext4)
        sign_avb_hashtree(
            ext4,
            os.path.join(args.out_dir, f"{part}_a.img"),
            os.path.join(args.out_dir, f"vbmeta_{part}_a.img"),
            part,
            args.avbtool,
            args.key_pem,
        )

    lp_tools.cmd_repack(
        args.stock_super,
        os.path.join(args.out_dir, "super-custom.img"),
        {
            "system_a": os.path.join(args.out_dir, "system_a.img"),
            "system_ext_a": os.path.join(args.out_dir, "system_ext_a.img"),
            "vendor_a": os.path.join(unpacked, "vendor_a.img"),
            "product_a": os.path.join(args.out_dir, "product_a.img"),
        },
    )
    print("\n[SUCCESS] Custom super + vbmeta_{system,system_ext,product}_a built cleanly!")


if __name__ == "__main__":
    main()
