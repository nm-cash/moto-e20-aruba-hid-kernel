# Building the Moto E20 (`aruba`) KernelSU + USB HID Kernel from Source

This guide reproduces [`release/boot.img.xz`](../release/boot.img.xz) from official Motorola and KernelSU sources on x86-64 Linux.

## 1. Prerequisites

Host build tools:
```bash
sudo apt-get update
sudo apt-get install -y git build-essential bc bison flex libssl-dev libelf-dev \
  device-tree-compiler python3 lz4 cpio xz-utils m4 binutils-aarch64-linux-gnu curl
```

Android Clang `r383902` (exact LLVM `b397f81060ce6d701042b782172ed13bee898b79` used by Motorola's stock `RONS31.267-94-14` kernel) and `avbtool.py`:
```bash
mkdir -p work/toolchain/clang-r383902
curl -L "https://android.googlesource.com/platform/prebuilts/clang/host/linux-x86/+archive/refs/heads/android11-release/clang-r383902.tar.gz" \
  | tar -xz -C work/toolchain/clang-r383902
curl -sL "https://android.googlesource.com/platform/external/avb/+/refs/tags/android-mainline-12.0.0_r50/avbtool.py?format=TEXT" \
  | base64 -d > work/toolchain/avbtool.py
chmod +x work/toolchain/avbtool.py
```

## 2. Fetch Pinned Sources and Apply Patches

```bash
cd work
git clone --depth 1 --branch MMI-RONS31.267-94-14 https://github.com/MotorolaMobilityLLC/kernel-sprd.git
git clone --branch v0.9.5 https://github.com/tiann/KernelSU.git KernelSU-v0.9.5

# Verify pinned commits
git -C kernel-sprd rev-parse HEAD       # 3b4ca0fee2002a4940b0d9e86ebf8dac96eac418
git -C KernelSU-v0.9.5 rev-parse HEAD   # b766b98513b5a7eb33bc1c4a76b5702bf1288f07

# Symlink KernelSU and apply v2 + v3 patches
ln -sfn ../../KernelSU-v0.9.5/kernel kernel-sprd/drivers/kernelsu
git -C kernel-sprd apply /path/to/repo/patches/kernel-sprd-ksu-v2.patch
git -C kernel-sprd apply /path/to/repo/patches/kernel-sprd-v3-features.patch
git -C KernelSU-v0.9.5 apply /path/to/repo/patches/kernelsu-v095-aruba-v2.patch
```

## 3. Configure & Compile

Copy [`config/kernel.config`](../config/kernel.config) (exact stock `RONS31.267-94-14` `IKCONFIG` + `CONFIG_KSU=y`, `CONFIG_KSU_DEBUG=y`, `CONFIG_USB_F_HID=y`, `CONFIG_USB_CONFIGFS_F_HID=y`):

```bash
mkdir -p work/out
cp /path/to/repo/config/kernel.config work/out/.config

WORKDIR="$(pwd)/work" \
CLANG_BIN="$(pwd)/work/toolchain/clang-r383902/bin" \
  /path/to/repo/scripts/build-kernel.sh
```

> **Low-RAM hosts (<8 GiB RAM):** `patches/kernel-sprd-ksu-v2.patch` already includes `--thinlto-jobs=1` to keep `ld.lld` ThinLTO peak memory low. On Ubuntu with `systemd-oomd`, disable or relax `ManagedOOMMemoryPressureLimit` during ThinLTO linking if needed.

Verify output:
- `work/out/arch/arm64/boot/Image` (~25 MiB uncompressed ARM64 Image)
- `module_layout` CRC in build log: `0x36aac43d` (exact match with stock `/vendor/lib/modules/*.ko`)

## 4. Lossless Boot v2 Repack & AVB Signing

Requires the stock 64 MiB `stock-boot.img` from `RONS31.267-94-14` (e.g., from `daddyparodz/moto-e20-aruba-unlock/files/recovery/stock-boot.img`):

```bash
STOCK_BOOT=/path/to/stock-boot.img \
AVBTOOL="$(pwd)/work/toolchain/avbtool.py" \
  python3 /path/to/repo/scripts/repack_boot.py \
    work/out/arch/arm64/boot/Image \
    work/output/boot.img
```

This preserves the stock `ramdisk`, `dtb`, header padding, `cmdline`, `os_ver`, AVB `salt`, `rollback_index=3`, and `prop` descriptors while updating `kernel_size`, Boot v2 header ID, and signing with an ephemeral RSA-4096 key (never commit `avb-ephemeral-key.pem`).

## 5. Build Standalone Loopback Keychain Server (`hid-keychaind`)

```bash
CLANG="$(pwd)/work/toolchain/clang-r383902/bin/clang" \
LLD="$(pwd)/work/toolchain/clang-r383902/bin/ld.lld" \
  /path/to/repo/hid-keychain/build-keychaind.sh
```

Produces a ~51 KiB freestanding static ARM64 ELF binary (`hid-keychain/hid-keychaind`) with the 3-tab mobile UI (Keychain, Radios Air-Gap, Battery Protection & Calibration).
