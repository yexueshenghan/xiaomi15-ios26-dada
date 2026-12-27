#!/usr/bin/env python3
"""Replace the ramdisk segment of a xnuloader XNUP payload, keeping kernel/cmdline intact."""
import argparse, hashlib, struct, sys

def parse(data):
    if data[:4] != b"XNUP":
        raise SystemExit("not an XNUP payload")
    body_len = struct.unpack_from("<I", data, 4)[0]
    if body_len != len(data) - 8:
        raise SystemExit("unexpected XNUP body length")
    off = 8
    segs = []
    while off + 24 <= 8 + body_len:
        name = data[off:off + 16].rstrip(b"\0").decode("latin1")
        length, _ = struct.unpack_from("<II", data, off + 16)
        if length == 0:
            break
        segs.append((name, data[off + 24:off + 24 + length]))
        off += 24 + ((length + 15) // 16) * 16
    return segs

def pack(segs):
    body = bytearray()
    for name, payload in segs:
        body += name.encode("latin1").ljust(16, b"\0")
        body += struct.pack("<II", len(payload), 0)
        body += payload
        body += b"\0" * ((-len(payload)) % 16)
    body += b"\0" * 24
    return b"XNUP" + struct.pack("<I", len(body)) + bytes(body)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("base")
    ap.add_argument("--ramdisk", required=True)
    ap.add_argument("--output", "-o", required=True)
    a = ap.parse_args()
    base = open(a.base, "rb").read()
    segs = parse(base)
    if pack(segs) != base:
        raise SystemExit("base payload round-trip mismatch; refusing to rewrite")
    ramdisk = open(a.ramdisk, "rb").read()
    names = [n for n, _ in segs]
    if names != ["kernel", "ramdisk", "cmdline"]:
        raise SystemExit(f"unexpected segment order: {names}")
    out = pack([(n, ramdisk if n == "ramdisk" else d) for n, d in segs])
    open(a.output, "wb").write(out)
    print(f"{a.output}: {len(out)} bytes sha256 {hashlib.sha256(out).hexdigest()}")

if __name__ == "__main__":
    main()
