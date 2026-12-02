#!/usr/bin/env python3
"""
Losslessly patch Moto E20 (aruba) boot.img first_stage_ramdisk in-place (rootless):
  1. Injects first_stage_ramdisk/avb/aruba-v3.avbpubkey
  2. Adds avb_keys=/avb/aruba-v3.avbpubkey to system, system_ext, and product
     in first_stage_ramdisk/fstab.* (leaving vendor on stock vbmeta_vendor)
  3. Repacks Android boot v2 header + kernel + new ramdisk + DTB identically
  4. Re-signs with your RSA-4096 AVB key (rollback_index=3, stock props)

This lets Unisoc TrustZone/U-Boot keep the 100% stock Motorola vbmeta_a
untouched while Android first_stage_init enforces dm-verity on custom
system_a, system_ext_a, and product_a partitions using the ramdisk pubkey.

Usage:
  repack_boot_avbkeys.py --boot-in boot.img --boot-out boot-avbkeys.img \
    --key-pem key.pem --key-pub key.avbpubkey --avbtool avbtool.py
"""
import argparse
import gzip
import os
import struct
import subprocess
import tempfile


def align4(n):
    return (n + 3) & ~3


def align_p(n, p):
    return ((n + p - 1) // p) * p


def parse_cpio_newc(buf: bytes):
    entries = []
    pos = 0
    while pos < len(buf):
        magic = buf[pos:pos + 6]
        assert magic == b"070701", f"Bad cpio magic at {pos}: {magic!r}"
        vals = [int(buf[pos + 6 + i * 8:pos + 14 + i * 8], 16) for i in range(13)]
        hdr = {
            "ino": vals[0], "mode": vals[1], "uid": vals[2], "gid": vals[3],
            "nlink": vals[4], "mtime": vals[5], "filesize": vals[6],
            "devmajor": vals[7], "devminor": vals[8], "rdevmajor": vals[9],
            "rdevminor": vals[10], "namesize": vals[11], "check": vals[12],
        }
        name_start = pos + 110
        name = buf[name_start:name_start + hdr["namesize"]].rstrip(b"\x00")
        data_start = align4(name_start + hdr["namesize"])
        data = buf[data_start:data_start + hdr["filesize"]]
        pos = align4(data_start + hdr["filesize"])
        entries.append((hdr, name, data))
        if name == b"TRAILER!!!":
            break
    return entries


def build_cpio_newc(entries) -> bytes:
    out = bytearray()
    for hdr, name, data in entries:
        name_nul = name + b"\x00"
        hdr["namesize"] = len(name_nul)
        hdr["filesize"] = len(data)
        h = (
            b"070701"
            + f"{hdr['ino']:08x}{hdr['mode']:08x}{hdr['uid']:08x}{hdr['gid']:08x}"
              f"{hdr['nlink']:08x}{hdr['mtime']:08x}{hdr['filesize']:08x}"
              f"{hdr['devmajor']:08x}{hdr['devminor']:08x}{hdr['rdevmajor']:08x}"
              f"{hdr['rdevminor']:08x}{hdr['namesize']:08x}{hdr['check']:08x}".encode("ascii")
        )
        out.extend(h)
        out.extend(name_nul)
        while len(out) % 4:
            out.append(0)
        out.extend(data)
        while len(out) % 4:
            out.append(0)
    while len(out) % 512:
        out.append(0)
    return bytes(out)


def patch_fstab(txt: str) -> str:
    out_lines = []
    for line in txt.splitlines(keepends=True):
        s = line.strip()
        if s.startswith("system ") and "avb_keys=" in s and "/avb/aruba-v3.avbpubkey" not in s:
            line = line.replace("avb_keys=", "avb_keys=/avb/aruba-v3.avbpubkey:")
        elif s.startswith("system_ext ") and "avb=vbmeta_system_ext" in s and "avb_keys=" not in s:
            line = line.replace("avb=vbmeta_system_ext", "avb=vbmeta_system_ext,avb_keys=/avb/aruba-v3.avbpubkey")
        elif s.startswith("product ") and "avb=vbmeta_product" in s and "avb_keys=" not in s:
            line = line.replace("avb=vbmeta_product", "avb=vbmeta_product,avb_keys=/avb/aruba-v3.avbpubkey")
        out_lines.append(line)
    return "".join(out_lines)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--boot-in", required=True)
    ap.add_argument("--boot-out", required=True)
    ap.add_argument("--key-pem", required=True)
    ap.add_argument("--key-pub", required=True)
    ap.add_argument("--avbtool", required=True)
    args = ap.parse_args()

    with open(args.boot_in, "rb") as f:
        boot = f.read()
    part_size = len(boot)

    magic, ksz, kaddr, rsz, raddr, ssz, saddr, tags, pagesz, hdr_ver = struct.unpack_from("<8sIIIIIIII I", boot, 0)
    assert magic == b"ANDROID!" and hdr_ver == 2
    rec_dtbo_sz = struct.unpack_from("<I", boot, 1632)[0]
    dtb_sz = struct.unpack_from("<I", boot, 1648)[0]

    k_off = pagesz
    r_off = k_off + align_p(ksz, pagesz)
    s_off = r_off + align_p(rsz, pagesz)
    rd_off = s_off + align_p(ssz, pagesz)
    dtb_off = rd_off + align_p(rec_dtbo_sz, pagesz)

    kernel_bytes = boot[k_off:k_off + ksz]
    ramdisk_gz = boot[r_off:r_off + rsz]
    second_bytes = boot[s_off:s_off + ssz]
    rec_dtbo_bytes = boot[rd_off:rd_off + rec_dtbo_sz]
    dtb_bytes = boot[dtb_off:dtb_off + dtb_sz]

    raw_cpio = gzip.decompress(ramdisk_gz)
    entries = parse_cpio_newc(raw_cpio)
    max_ino = max(h["ino"] for h, _, _ in entries)
    template_hdr = None
    patched_fstabs = 0

    new_entries = []
    for hdr, name, data in entries:
        if name == b"first_stage_ramdisk/avb/q-gsi.avbpubkey":
            template_hdr = dict(hdr)
        if name == b"first_stage_ramdisk/avb/aruba-v3.avbpubkey":
            continue
        if name.startswith(b"first_stage_ramdisk/fstab."):
            patched = patch_fstab(data.decode("utf-8")).encode("utf-8")
            if patched != data:
                patched_fstabs += 1
                data = patched
        if name == b"TRAILER!!!":
            assert template_hdr is not None, "q-gsi.avbpubkey template not found"
            with open(args.key_pub, "rb") as kf:
                pub_bytes = kf.read()
            new_hdr = dict(template_hdr)
            new_hdr["ino"] = max_ino + 1
            new_entries.append((new_hdr, b"first_stage_ramdisk/avb/aruba-v3.avbpubkey", pub_bytes))
        new_entries.append((hdr, name, data))

    print(f"[+] Patched {patched_fstabs} first_stage_ramdisk/fstab.* files + injected aruba-v3.avbpubkey")
    new_cpio = build_cpio_newc(new_entries)
    new_ramdisk_gz = gzip.compress(new_cpio, compresslevel=9, mtime=0)

    new_hdr_page = bytearray(boot[:pagesz])
    struct.pack_into("<I", new_hdr_page, 16, len(new_ramdisk_gz))

    out_buf = bytearray()
    out_buf.extend(new_hdr_page)
    out_buf.extend(kernel_bytes)
    out_buf.extend(b"\x00" * (align_p(len(kernel_bytes), pagesz) - len(kernel_bytes)))
    out_buf.extend(new_ramdisk_gz)
    out_buf.extend(b"\x00" * (align_p(len(new_ramdisk_gz), pagesz) - len(new_ramdisk_gz)))
    if second_bytes:
        out_buf.extend(second_bytes)
        out_buf.extend(b"\x00" * (align_p(len(second_bytes), pagesz) - len(second_bytes)))
    if rec_dtbo_bytes:
        out_buf.extend(rec_dtbo_bytes)
        out_buf.extend(b"\x00" * (align_p(len(rec_dtbo_bytes), pagesz) - len(rec_dtbo_bytes)))
    if dtb_bytes:
        out_buf.extend(dtb_bytes)
        out_buf.extend(b"\x00" * (align_p(len(dtb_bytes), pagesz) - len(dtb_bytes)))

    with open(args.boot_out, "wb") as f:
        f.write(out_buf)

    subprocess.run([
        "python3", args.avbtool, "add_hash_footer",
        "--image", args.boot_out,
        "--partition_size", str(part_size),
        "--partition_name", "boot",
        "--hash_algorithm", "sha256",
        "--salt", "115cba3d01d679f174727889dca7c9a9ac4807f10b62023e182cc630b1cdd2dd",
        "--rollback_index", "3",
        "--key", args.key_pem,
        "--algorithm", "SHA256_RSA4096",
        "--prop", "com.android.build.boot.fingerprint:motorola/aruba/aruba:11/RONS31.267-94-14/8ddaf:user/release-keys",
        "--prop", "com.android.build.boot.os_version:11",
    ], check=True)

    with tempfile.TemporaryDirectory() as td:
        vlink = os.path.join(td, "boot.img")
        os.symlink(os.path.abspath(args.boot_out), vlink)
        subprocess.run([
            "python3", args.avbtool, "verify_image",
            "--image", vlink,
            "--key", args.key_pem,
        ], check=True)
    print(f"[+] SUCCESS: {args.boot_out} ({os.path.getsize(args.boot_out)} B)")


if __name__ == "__main__":
    main()
