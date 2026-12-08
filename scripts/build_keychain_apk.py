#!/usr/bin/env python3
"""
Builds ArubaKeychain.apk (com.aruba.keychain) from keychain-app/ for Android 11 (API 30).
Uses JDK 17 + Android SDK + Build-Tools aapt2/d8/zipalign + apksigner (zero Gradle).
Verifies APK signature and asserts ZERO android.permission.INTERNET declaration.
"""

import argparse
import os
import shutil
import subprocess
import zipfile
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
REPO_ROOT = SCRIPT_DIR.parent

DEFAULT_JDK_BIN = Path(os.environ.get("JDK_BIN", "/usr/bin"))
DEFAULT_SDK_ROOT = Path(os.environ.get("ANDROID_SDK_ROOT", os.environ.get("ANDROID_HOME", "./android-sdk")))
DEFAULT_APKTOOLS = Path(os.environ.get("APKTOOLS_DIR", "./apktools"))


def run(cmd, env=None):
    res = subprocess.run([str(c) for c in cmd], env=env, capture_output=True, text=True)
    if res.returncode != 0:
        raise RuntimeError(f"Failed: {' '.join(str(c) for c in cmd)}\nSTDOUT:\n{res.stdout}\nSTDERR:\n{res.stderr}")
    return res.stdout


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--src-dir", default=str(REPO_ROOT / "keychain-app"))
    ap.add_argument("--work-dir", default=str(REPO_ROOT / "out/aruba-keychain-build"))
    ap.add_argument("--out-apk", default=str(REPO_ROOT / "out/ArubaKeychain.apk"))
    ap.add_argument("--jdk-bin", default=str(DEFAULT_JDK_BIN))
    ap.add_argument("--sdk-root", default=str(DEFAULT_SDK_ROOT))
    ap.add_argument("--apktools", default=str(DEFAULT_APKTOOLS))
    args = ap.parse_args()

    jdk_bin = Path(args.jdk_bin)
    sdk_root = Path(args.sdk_root)
    android_jar = sdk_root / "platforms/android-32/android.jar"
    build_tools = sdk_root / "build-tools/34.0.0"
    apktools = Path(args.apktools)

    src_dir = Path(args.src_dir)
    work = Path(args.work_dir)
    if work.exists():
        shutil.rmtree(work)
    work.mkdir(parents=True)

    # 1. Compile resources + generate R.java via aapt2 (Android 11 = API 30)
    res_zip = work / "res.zip"
    run([build_tools / "aapt2", "compile", "--dir", src_dir / "res", "-o", res_zip])

    gen_dir = work / "gen"
    gen_dir.mkdir()
    base_apk = work / "base.apk"
    run([
        build_tools / "aapt2", "link",
        "-o", base_apk,
        "-I", android_jar,
        "--manifest", src_dir / "AndroidManifest.xml",
        "--java", gen_dir,
        "--min-sdk-version", "30",
        "--target-sdk-version", "30",
        res_zip,
    ])

    # 2. Compile Java sources + generated R.java
    classes_dir = work / "classes"
    classes_dir.mkdir()
    java_files = sorted((src_dir / "src").rglob("*.java")) + sorted(gen_dir.rglob("*.java"))
    run([
        jdk_bin / "javac",
        "-source", "11", "-target", "11",
        "-classpath", android_jar,
        "-d", classes_dir,
        *java_files,
    ])

    # 3. Dex via d8 (min-api 30)
    dex_dir = work / "dex"
    dex_dir.mkdir()
    class_files = sorted(classes_dir.rglob("*.class"))
    env = os.environ.copy()
    env["JAVA_HOME"] = str(jdk_bin.parent)
    env["PATH"] = f"{jdk_bin}:{env['PATH']}"
    run([
        build_tools / "d8",
        "--min-api", "30",
        "--lib", android_jar,
        "--output", dex_dir,
        *class_files,
    ], env=env)

    # 4. Merge classes.dex + zipalign + sign
    merged_apk = work / "merged.apk"
    shutil.copy2(base_apk, merged_apk)
    with zipfile.ZipFile(merged_apk, "a", compression=zipfile.ZIP_STORED) as zf:
        zf.write(dex_dir / "classes.dex", "classes.dex")

    aligned_apk = work / "aligned.apk"
    run([build_tools / "zipalign", "-f", "-p", "4", merged_apk, aligned_apk])

    out_apk = Path(args.out_apk)
    out_apk.parent.mkdir(parents=True, exist_ok=True)
    run([
        jdk_bin / "java", "-jar", apktools / "usr/share/java/apksigner-35.0.2.jar",
        "sign",
        "--key", apktools / "apk-sign.pk8",
        "--cert", apktools / "apk-sign.crt",
        "--out", out_apk,
        aligned_apk,
    ])
    run([jdk_bin / "java", "-jar", apktools / "usr/share/java/apksigner-35.0.2.jar", "verify", out_apk])

    # 5. Security assertion: ZERO INTERNET permission
    perms = run([build_tools / "aapt2", "dump", "permissions", out_apk])
    assert "INTERNET" not in perms, f"Unexpected INTERNET permission in ArubaKeychain.apk!\n{perms}"
    print(f"[+] Built & verified {out_apk} ({out_apk.stat().st_size:,} bytes) — API 30, ZERO INTERNET permission confirmed.")


if __name__ == "__main__":
    main()
