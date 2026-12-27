#!/usr/bin/env python3
"""Patch Xiaomi 15's dada92.efi loader inside dada-usb.img for arm64 kernels without __DATA,__pac_keys.

Usage: patch_loader.py ORIGINAL_dada-usb.img ORIGINAL_dada92.efi --mkbootimg PATH --output OUT.img
The two loader instructions changed:
  file 0x688: ldr x11,[x11,#0x10] -> nop              (secondary_cpu_entry PAC read)
  file 0x7f8: ldr x11,[x0,#16]    -> mov x11,x0       (other_cpu_entry PAC read)
Requires K90's prebuilt/uefi/mkbootimg.py (or any Android boot image v4 mkbootimg supporting --kernel/--ramdisk/--header_version 4).
"""
import argparse, gzip, os, struct, subprocess, tempfile, zlib

def align(v, a=4096): return (v + a - 1) // a * a

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("boot_img")
    ap.add_argument("efi")
    ap.add_argument("--mkbootimg", required=True)
    ap.add_argument("--output", "-o", required=True)
    a = ap.parse_args()
    d = open(a.boot_img, "rb").read()
    if d[:8] != b"ANDROID!":
        raise SystemExit("not an Android boot image")
    ksize, rsize = struct.unpack_from("<II", d, 8)
    page = 4096
    kd = d[page:page + ksize]
    ram_off = align(page + ksize)
    ramdisk = d[ram_off:ram_off + rsize]
    if not ramdisk:
        raise SystemExit("no ramdisk bytes in original image")
    z = zlib.decompressobj(31)
    blob = z.decompress(kd) + z.flush()
    if not z.eof:
        raise SystemExit("kernel area does not start with a complete gzip member")
    dtb = z.unused_data
    efi = bytearray(open(a.efi, "rb").read())
    if len(efi) != 89600:
        raise SystemExit(f"unexpected dada92.efi size {len(efi)}")
    if efi[0x688:0x68c] != bytes.fromhex("6b0940f9") or efi[0x7f8:0x7fc] != bytes.fromhex("0b0840f9"):
        raise SystemExit("loader bytes at 0x688/0x7f8 do not match expected original")
    struct.pack_into("<I", efi, 0x688, 0xd503201f)  # nop
    struct.pack_into("<I", efi, 0x7f8, 0xaa0003eb)  # mov x11, x0
    base = 0x3000d0
    if blob[base:base + 89600] != open(a.efi, "rb").read():
        raise SystemExit("efi is not at blob offset 0x3000d0; unexpected source image")
    patched = blob[:base] + bytes(efi) + blob[base + 89600:]
    with tempfile.TemporaryDirectory() as td:
        kp = os.path.join(td, "kernel.bin")
        rp = os.path.join(td, "ramdisk.bin")
        open(kp, "wb").write(gzip.compress(patched, compresslevel=6) + dtb)
        open(rp, "wb").write(ramdisk)
        subprocess.run([os.environ.get("PYTHON", "python3"), a.mkbootimg, "--kernel", kp,
                        "--ramdisk", rp, "--header_version", "4", "-o", a.output], check=True)
    print("wrote", a.output, os.path.getsize(a.output), "bytes")

if __name__ == "__main__":
    main()
