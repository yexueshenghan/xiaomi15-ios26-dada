#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Build the 96 MiB boot_b image for Xiaomi 15 (dada) from a loader image + XNUP payload.

Layout (same as the verified dada-boot-b-ios-wip35i-apfs-24mhz-audio-v4.img):
  [0x000000 .. ~2.14 MiB) : ANDROID! boot v4 loader image (BootShim + UEFI FD
                            + loader-dada-menu-v4.efi + DTB), rsize=0,
                            os_version=0x1e0001a8 (15.0.0 / 2026-08)
  [0x223000-ish]          : AOSP AVB hash footer (vbmeta + footer), computed
                            over the loader image only ("Original image size"
                            = loader size); partition_size 100663296
  [0x400000 .. +88 MiB)   : full uncompressed XNUP payload
  [end - 4096 .. end)     : AVB footer block (AVBf at end - 64)

Requires avbtool.py from the K90 XNU tree (prebuilt/avb/avbtool.py); pass it
with --avbtool (or the AVBTOOL environment variable).
"""
import argparse
import hashlib
import os
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
PAYLOAD_OFFSET = 0x400000  # 4 MiB
PARTITION_SIZE = 100663296  # 96 MiB
PARTITION_NAME = "boot"
SALT = "3ea8e88cc67b206de0c1753b2abd7c8a42eb68fee0e4d9bd5985abdd4b9ed87a"
ROLLBACK_INDEX = 1785542400
ROLLBACK_INDEX_LOCATION = 0
OS_VERSION = 0x1E0001A8  # 15.0.0 / 2026-08
PROPS = (
    "com.android.build.boot.os_version:15",
    "com.android.build.boot.security_patch:2026-08-01",
)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--loader-img", default=str(HERE / "dada-menu-loader-v4.img"),
                    help="2.14 MiB ANDROID! v4 loader image (default: dada-menu-loader-v4.img next to this script)")
    ap.add_argument("--payload", required=True, help="full uncompressed XNUP payload (.bin)")
    ap.add_argument("-o", "--output", default=str(HERE / "dada-boot-b-ios.img"))
    ap.add_argument("--avbtool", default=os.environ.get("AVBTOOL", str(HERE / "avbtool.py")),
                    help="path to avbtool.py (or set AVBTOOL); e.g. <k90-port>/prebuilt/avb/avbtool.py")
    args = ap.parse_args()

    avbtool = args.avbtool
    if not Path(avbtool).is_file():
        sys.exit(f"avbtool not found: {avbtool} (pass --avbtool or set AVBTOOL)")

    loader = bytearray(Path(args.loader_img).read_bytes())
    payload = Path(args.payload).read_bytes()
    out_path = Path(args.output)

    if loader[:8] != b"ANDROID!":
        sys.exit("loader-img is not ANDROID!")
    ksize, rsize, os_ver, hdr_size = struct.unpack_from("<4I", loader, 8)
    hdr_ver = struct.unpack_from("<I", loader, 40)[0]
    if hdr_ver != 4:
        sys.exit(f"expected ANDROID! header v4, got {hdr_ver}")
    if rsize != 0:
        # mk_dada_standalone_img.py copies this reference header field; force 0 and trim to kernel end.
        struct.pack_into("<I", loader, 12, 0)
        rsize = 0
    kpages = (ksize + 4095) // 4096
    trim_len = 4096 + kpages * 4096
    if len(loader) > trim_len:
        del loader[trim_len:]
    elif len(loader) < trim_len:
        loader.extend(b"\0" * (trim_len - len(loader)))
    if len(loader) > PAYLOAD_OFFSET:
        sys.exit(f"loader-img ({len(loader)} B) exceeds 4 MiB payload offset")
    if payload[:4] != b"XNUP":
        sys.exit("payload is not XNUP!")
    decl = struct.unpack_from("<I", payload, 4)[0]
    if decl != len(payload) - 8:
        sys.exit(f"XNUP declared {decl} != actual {len(payload) - 8}")
    if PAYLOAD_OFFSET + len(payload) > PARTITION_SIZE - 4096:
        sys.exit(f"payload ({len(payload)} B) does not fit in {PARTITION_SIZE} B partition")

    # Exact os_version (15.0.0 / 2026-08) at header offset 16.
    struct.pack_into("<I", loader, 16, OS_VERSION)
    if struct.unpack_from("<I", loader, 16)[0] != OS_VERSION:
        sys.exit("failed to set os_version")

    tmp_path = out_path.with_name(out_path.name + ".tmp")
    if tmp_path.exists():
        tmp_path.unlink()
    try:
        # 1) AVB hash footer over the loader image only; the tool zero-pads to
        #    partition_size and places vbmeta right after the original image.
        tmp_path.write_bytes(loader)
        cmd = [
            sys.executable, "-I", avbtool, "add_hash_footer",
            "--image", str(tmp_path),
            "--partition_size", str(PARTITION_SIZE),
            "--partition_name", PARTITION_NAME,
            "--hash_algorithm", "sha256",
            "--salt", SALT,
            "--algorithm", "NONE",
            "--rollback_index", str(ROLLBACK_INDEX),
            "--rollback_index_location", str(ROLLBACK_INDEX_LOCATION),
        ]
        for prop in PROPS:
            cmd += ["--prop", prop]
        subprocess.check_call(cmd)

        if tmp_path.stat().st_size != PARTITION_SIZE:
            sys.exit(f"AVB image size {tmp_path.stat().st_size} != {PARTITION_SIZE}")

        # 2) Write the full uncompressed XNUP payload at 4 MiB (after vbmeta).
        with open(tmp_path, "r+b") as f:
            f.seek(PAYLOAD_OFFSET)
            f.write(payload)

        final = tmp_path.read_bytes()
        if len(final) != PARTITION_SIZE:
            sys.exit(f"final size {len(final)} != {PARTITION_SIZE}")
        if bytes(loader) != final[:len(loader)]:
            sys.exit("loader region corrupted!")
        if final[PAYLOAD_OFFSET:PAYLOAD_OFFSET + len(payload)] != payload:
            sys.exit("payload region corrupted!")
        if final[-64:-60] != b"AVBf":
            sys.exit("missing AVBf footer!")

        # 3) Read back and verify the AVB footer.
        info = subprocess.check_output(
            [sys.executable, "-I", avbtool, "info_image", "--image", str(tmp_path)],
            text=True,
        )
        expected = [
            "Footer version:           1.0",
            f"Image size:               {PARTITION_SIZE} bytes",
            f"Original image size:      {len(loader)} bytes",
            f"Partition Name:        {PARTITION_NAME}",
            f"Salt:                  {SALT}",
            f"Rollback Index:           {ROLLBACK_INDEX}",
            "Prop: com.android.build.boot.os_version -> '15'",
            "Prop: com.android.build.boot.security_patch -> '2026-08-01'",
        ]
        for needle in expected:
            if needle not in info:
                sys.exit(f"AVB info_image verification failed, missing: {needle!r}\n{info}")
        print(info.strip())

        os.replace(tmp_path, out_path)
    finally:
        if tmp_path.exists():
            tmp_path.unlink()

    final = out_path.read_bytes()
    sha = hashlib.sha256(final).hexdigest()
    print()
    print(f"OK: {out_path} ({len(final)} B = {len(final) / 1048576:.1f} MiB)")
    print(f"    loader  [0x000000..0x{len(loader):x})  ({len(loader)} B, ksize={ksize}, rsize={rsize}, "
          f"os_version=0x{OS_VERSION:08x})")
    print(f"    XNUP    [0x{PAYLOAD_OFFSET:x}..0x{PAYLOAD_OFFSET + len(payload):x})  ({len(payload)} B, decl={decl})")
    print(f"    AVBf    @ 0x{len(final) - 64:x}")
    print(f"    sha256={sha}")


if __name__ == "__main__":
    main()
