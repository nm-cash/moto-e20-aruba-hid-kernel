#!/usr/bin/env python3
"""
Lossless Android Boot v2 kernel-only repacker + AVB hash footer signer
for Motorola Moto e20 (aruba / XT2155-1 / XT2155-3 / RONS31.267-94-14).
"""
import hashlib
import os
import shutil
import struct
import subprocess
import sys

STOCK_BOOT = os.environ.get("STOCK_BOOT", "stock-boot.img")
AVBTOOL = os.environ.get("AVBTOOL", "avbtool.py")
PARTITION_SIZE = 67108864


def align(n: int, page: int = 2048) -> int:
    return ((n + page - 1) // page) * page


def main():
    if len(sys.argv) != 3:
        print(f"Usage: {sys.argv[0]} <path/to/Image> <output_boot.img>", file=sys.stderr)
        sys.exit(1)

    new_kernel_path = sys.argv[1]
    out_boot_path = sys.argv[2]

    stock = open(STOCK_BOOT, "rb").read()
    assert len(stock) == PARTITION_SIZE, f"Unexpected stock boot size: {len(stock)}"

    # Parse stock AVB footer to get stock original_image_size
    footer = stock[-64:]
    assert footer[:4] == b"AVBf", "Missing AVBf footer in stock-boot.img"
    _, _, _, stock_orig_size, _, _ = struct.unpack(">4sIIQQQ", footer[:36])

    # Parse Boot v2 header
    magic, ksize, kaddr, rsize, raddr, ssize, saddr, tags, psize, hdr_ver, os_ver = struct.unpack(
        "<8sIIIIIIIIII", stock[:48]
    )
    assert magic == b"ANDROID!", f"Bad magic: {magic}"
    assert hdr_ver == 2 and psize == 2048, f"Unexpected header v{hdr_ver} psize={psize}"
    rec_dtbo_size, rec_dtbo_off, hdr_size, dtb_size, dtb_addr = struct.unpack("<IQIIQ", stock[1632:1660])
    assert hdr_size == 1660

    koff = psize
    roff = koff + align(ksize, psize)
    soff = roff + align(rsize, psize)
    dtoff = soff + align(ssize, psize)
    dtboff = dtoff + align(rec_dtbo_size, psize)
    dtb_end = dtboff + dtb_size

    # Extract preserved regions from stock
    header_core = bytearray(stock[:hdr_size])
    header_padding = stock[hdr_size:psize]
    ramdisk_and_tail = stock[roff:stock_orig_size]
    ramdisk = stock[roff : roff + rsize]
    second = stock[soff : soff + ssize]
    rec_dtbo = stock[dtoff : dtoff + rec_dtbo_size]
    dtb = stock[dtboff:dtb_end]

    # Load new uncompressed ARM64 Image
    new_kernel = open(new_kernel_path, "rb").read()
    assert new_kernel[0x38:0x3C] == b"ARMd", "New kernel does not have ARM64 Image magic 'ARMd' at 0x38!"
    new_ksize = len(new_kernel)
    new_kpad_len = align(new_ksize, psize) - new_ksize

    # Update kernel_size in header_core
    struct.pack_into("<I", header_core, 8, new_ksize)

    # Recompute boot_header_id (SHA-1 of kernel, ramdisk, second, recovery_dtbo, dtb + their sizes)
    h = hashlib.sha1()
    for blob, sz in [
        (new_kernel, new_ksize),
        (ramdisk, rsize),
        (second, ssize),
        (rec_dtbo, rec_dtbo_size),
        (dtb, dtb_size),
    ]:
        h.update(blob)
        h.update(struct.pack("<I", sz))
    new_id = h.digest() + b"\x00" * 12
    header_core[576:608] = new_id

    # Assemble clean payload (before AVB)
    payload = bytes(header_core) + header_padding + new_kernel + (b"\x00" * new_kpad_len) + ramdisk_and_tail
    os.makedirs(os.path.dirname(os.path.abspath(out_boot_path)), exist_ok=True)
    with open(out_boot_path, "wb") as f:
        f.write(payload)

    print(f"Clean payload size: {len(payload)} bytes")
    print(f"New kernel size:    {new_ksize} bytes (SHA-256: {hashlib.sha256(new_kernel).hexdigest().upper()})")
    print(f"New boot header ID: {new_id.hex().upper()}")

    # Generate ephemeral RSA-4096 key (outside output or kept in build dir)
    key_dir = os.path.dirname(os.path.abspath(out_boot_path))
    priv_key = os.path.join(key_dir, "avb-ephemeral-key.pem")
    pub_key = os.path.join(key_dir, "avb-public-key.avbpubkey")
    if not os.path.exists(priv_key):
        subprocess.run(["openssl", "genrsa", "-out", priv_key, "4096"], check=True)
    subprocess.run(
        ["python3", AVBTOOL, "extract_public_key", "--key", priv_key, "--output", pub_key],
        check=True,
    )

    # Add AVB hash footer matching stock RONS31.267-94-14 parameters
    subprocess.run(
        [
            "python3",
            AVBTOOL,
            "add_hash_footer",
            "--image",
            out_boot_path,
            "--partition_size",
            str(PARTITION_SIZE),
            "--partition_name",
            "boot",
            "--hash_algorithm",
            "sha256",
            "--algorithm",
            "SHA256_RSA4096",
            "--key",
            priv_key,
            "--salt",
            "115CBA3D01D679F174727889DCA7C9A9AC4807F10B62023E182CC630B1CDD2DD",
            "--rollback_index",
            "3",
            "--flags",
            "0",
            "--internal_release_string",
            "avbtool 1.1.0",
            "--prop",
            "com.android.build.boot.fingerprint:motorola/aruba/aruba:11/RONS31.267-94-14/8ddaf:user/release-keys",
            "--prop",
            "com.android.build.boot.os_version:11",
        ],
        check=True,
    )

    # Verify image
    subprocess.run(["python3", AVBTOOL, "verify_image", "--image", out_boot_path, "--key", priv_key], check=True)
    subprocess.run(["python3", AVBTOOL, "info_image", "--image", out_boot_path], check=True)

    final_size = os.path.getsize(out_boot_path)
    final_sha256 = hashlib.sha256(open(out_boot_path, "rb").read()).hexdigest().upper()
    assert final_size == PARTITION_SIZE, f"Final image size mismatch: {final_size}"
    print(f"FINAL_BOOT_IMG={out_boot_path}")
    print(f"FINAL_BOOT_SIZE={final_size}")
    print(f"FINAL_BOOT_SHA256={final_sha256}")


if __name__ == "__main__":
    main()
