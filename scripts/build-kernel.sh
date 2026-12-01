#!/usr/bin/env bash
# Portable build script for Moto e20 (aruba / MMI-RONS31.267-94-14)
# KernelSU v0.9.5 + USB HID Gadget (CONFIG_USB_CONFIGFS_F_HID=y)
#
# Required environment variables (or defaults relative to WORKDIR):
#   WORKDIR    - directory containing kernel-sprd/, toolchain/clang-r383902/, out/
#   CLANG_BIN  - path to Android Clang r383902 bin directory
#   SYSROOT    - optional local sysroot if host lacks bison/flex/libssl-dev/binutils-aarch64
set -euo pipefail

WORKDIR="${WORKDIR:-$(pwd)}"
CLANG_BIN="${CLANG_BIN:-$WORKDIR/toolchain/clang-r383902/bin}"
OUT_DIR="${OUT_DIR:-$WORKDIR/out}"
JOBS="${JOBS:-$(nproc)}"

export PATH="$CLANG_BIN:${SYSROOT:+$SYSROOT/usr/bin:}$PATH"
if [ -n "${SYSROOT:-}" ]; then
  export LD_LIBRARY_PATH="$SYSROOT/usr/lib/x86_64-linux-gnu:$SYSROOT/lib/x86_64-linux-gnu:${LD_LIBRARY_PATH:-}"
  export BISON_PKGDATADIR="$SYSROOT/usr/share/bison"
  export C_INCLUDE_PATH="$SYSROOT/usr/include:$SYSROOT/usr/include/x86_64-linux-gnu"
  export LIBRARY_PATH="$SYSROOT/usr/lib/x86_64-linux-gnu"
  export PKG_CONFIG_PATH="$SYSROOT/usr/lib/x86_64-linux-gnu/pkgconfig"
  HOST_EXTRA=(
    "HOSTCFLAGS=-I$SYSROOT/usr/include -I$SYSROOT/usr/include/x86_64-linux-gnu"
    "HOSTLDFLAGS=-L$SYSROOT/usr/lib/x86_64-linux-gnu -Wl,-rpath,$SYSROOT/usr/lib/x86_64-linux-gnu"
  )
else
  HOST_EXTRA=()
fi

cd "$WORKDIR/kernel-sprd"

make -j"$JOBS" \
  O="$OUT_DIR" \
  ARCH=arm64 \
  CC=clang \
  LD=ld.lld \
  AR=llvm-ar \
  NM=llvm-nm \
  OBJCOPY=llvm-objcopy \
  OBJDUMP=llvm-objdump \
  STRIP=llvm-strip \
  CLANG_TRIPLE=aarch64-linux-gnu- \
  CROSS_COMPILE=aarch64-linux-gnu- \
  LOCALVERSION="+-ab8ddaf" \
  KSU_EXPECTED_SIZE="${KSU_EXPECTED_SIZE:-0x02e8}" \
  KSU_EXPECTED_HASH="${KSU_EXPECTED_HASH:-aefd00026b3486f740412bc4fb0605ff1bd84d23b41f1ca0760626e386d0dd3b}" \
  "${HOST_EXTRA[@]}" \
  Image Image.gz
