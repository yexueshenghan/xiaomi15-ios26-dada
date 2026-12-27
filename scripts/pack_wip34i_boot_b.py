#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Pack and fully verify a 96 MiB boot_b image from a template image + XNUP payload.

This is the generalized version of the script that produced
dada-boot-b-ios-wip34i-apfs-5g-volte-v4.img (and, with the wip35i payload,
the wip35i boot_b image). It reuses the loader region [0..4 MiB) and the last
64 bytes (AVBf footer) of an existing, verified 96 MiB boot_b image and embeds
a new uncompressed XNUP payload at 4 MiB, then checks:

  * total size == 96 MiB (100,663,296 B), zero margin between payload end and AVBf
  * loader region and AVBf footer byte-identical to the template
  * AVBf footer fields (version 1.0, original_image_size, vbmeta offset/size)
  * AVB0 vbmeta hash descriptor digest == sha256(salt || image[0:original_image_size))
  * XNUP parse_payload() simulation on the embedded payload (16-byte stride)

Example (reproducing the wip34i APFS image):
  python3 pack_wip34i_boot_b.py \\
      --template ../macos-build/dada-boot-b-ios-wip31-5g-volte-v4.img \\
      --payload ../scratch/wip26-work/wip34i-apfs.bin \\
      -o ../macos-build/dada-boot-b-ios-wip34i-apfs-5g-volte-v4.img \\
      --expect-template-sha 8119eaba057085c348d7240582f09465f7179451e1e38f7d5524f6557bfa417c \\
      --expect-payload-sha d0504763a4735303c650e3b0aff646aa6433f6516ca0e470b545e03554740346 \\
      --expect-payload-size 92908520
"""
import argparse
import hashlib
import struct
import sys
from pathlib import Path


def parse_payload(data, base=0, label="slice", check=None):
    """Mirror the XNUP 16-byte-stride loader parse_payload() on data[base:]."""
    p = base + 8                      # skip magic + declared body size
    pend = base + len(data)
    print(f"--- XNUP parse_payload on {label} (base=0x{base:x}, len={len(data)}, pend=0x{pend:x}) ---")
    check(data[base:base + 4] == b"XNUP", f"{label}: magic == b'XNUP'")
    decl = struct.unpack_from("<I", data, base + 4)[0]
    check(decl == len(data) - 8, f"{label}: header payload_size {decl} == len-8 {len(data) - 8}")
    ended = 0
    bad = 0
    while p + 24 <= pend:
        entry_off = p
        name = data[p:p + 16].rstrip(b"\0")
        size = struct.unpack_from("<I", data, p + 16)[0]
        if not name and data[p:p + 24] == b"\0" * 24:
            ended = 1
            print(f"  terminator @ {entry_off} (rel 0x{entry_off - base:x}): all-zero=True")
            p += 24
            break
        data_off = p + 24
        pad = ((size + 15) & ~15) - size
        if data_off + size > pend:
            bad += 1
            print(f"  entry {name!r} size {size} data_off {data_off} overruns pend")
            break
        sha = hashlib.sha256(data[data_off:data_off + size]).hexdigest()
        print(f"  payload entry {name.decode('ascii', 'replace')!r} size 0x{size:x} ({size}) "
              f"@ entry_off={entry_off} (rel 0x{entry_off - base:x}) "
              f"data_off={data_off} (rel 0x{data_off - base:x}) pad16={pad} sha256={sha}")
        p = data_off + ((size + 15) & ~15)
    check(ended == 1, f"{label}: zero sentinel terminator found")
    check(bad == 0, f"{label}: no overrunning entries")
    check(p == pend, f"{label}: parser stopped exactly at pend (p={p}, pend={pend})")
    print(f"  loader stops: p={p}, pend={pend}, ended={ended}, bad={bad}")
    return ended == 1 and bad == 0 and p == pend


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--template", required=True, help="existing verified 96 MiB boot_b image (loader + AVBf reused)")
    ap.add_argument("--payload", required=True, help="XNUP payload to embed at 4 MiB")
    ap.add_argument("-o", "--output", required=True, help="output boot_b image")
    ap.add_argument("--payload-offset", type=lambda s: int(s, 0), default=0x400000)
    ap.add_argument("--partition-size", type=lambda s: int(s, 0), default=100663296)
    ap.add_argument("--expect-template-sha", default=None, help="optional expected template SHA-256")
    ap.add_argument("--expect-payload-sha", default=None, help="optional expected payload SHA-256")
    ap.add_argument("--expect-payload-size", type=lambda s: int(s, 0), default=None,
                    help="optional expected payload size in bytes (decimal or 0x hex)")
    a = ap.parse_args()

    template = Path(a.template)
    payload_path = Path(a.payload)
    out_path = Path(a.output)
    size = a.partition_size
    payload_off = a.payload_offset
    tail_off = size - 64

    failures = []

    def check(cond, msg):
        print(("PASS  " if cond else "FAIL  ") + msg)
        if not cond:
            failures.append(msg)

    tpl = template.read_bytes()
    payload = payload_path.read_bytes()
    print(f"template: {template}")
    print(f"  size={len(tpl)} sha256={hashlib.sha256(tpl).hexdigest()}")
    print(f"payload:  {payload_path}")
    print(f"  size={len(payload)} sha256={hashlib.sha256(payload).hexdigest()}")
    print()

    check(len(tpl) == size, f"template size == {size}")
    if a.expect_template_sha:
        check(hashlib.sha256(tpl).hexdigest() == a.expect_template_sha,
              f"template SHA-256 == {a.expect_template_sha[:8]}…")
    if a.expect_payload_size is not None:
        check(len(payload) == a.expect_payload_size, f"payload size == {a.expect_payload_size}")
    if a.expect_payload_sha:
        check(hashlib.sha256(payload).hexdigest() == a.expect_payload_sha,
              f"payload SHA-256 == {a.expect_payload_sha[:8]}…")
    check(payload[:4] == b"XNUP", "payload magic == b'XNUP'")
    check(payload_off + len(payload) <= tail_off,
          f"payload fits: 0x{payload_off:x}+{len(payload)}={payload_off + len(payload)} <= {tail_off}")
    if failures:
        sys.exit("input preconditions failed")

    # ---- Build ----
    out = bytearray(size)
    out[0:payload_off] = tpl[0:payload_off]              # [0..payload_off) byte-identical
    # [payload_off..tail_off) is already zero-filled
    out[payload_off:payload_off + len(payload)] = payload
    out[tail_off:size] = tpl[tail_off:size]              # last 64 B AVBf footer byte-identical
    assert len(out) == size

    tmp = out_path.with_name(out_path.name + ".tmp")
    if tmp.exists():
        tmp.unlink()
    tmp.write_bytes(out)
    tmp.replace(out_path)
    print(f"\nwrote: {out_path} ({out_path.stat().st_size} B = {out_path.stat().st_size / 1048576:.1f} MiB)")
    print(f"  sha256={hashlib.sha256(bytes(out)).hexdigest()}\n")

    # ---- Verify ----
    print("================ VERIFICATION ================")
    img = out_path.read_bytes()
    check(len(img) == size, f"total size == {size} ({size // 1048576} MiB), got {len(img)}")
    check(img[0:payload_off] == tpl[0:payload_off],
          f"[0..0x{payload_off:x}) byte-identical to template")
    check(img[payload_off:payload_off + len(payload)] == payload,
          f"[0x{payload_off:x}..0x{payload_off + len(payload):x}) byte-identical to payload")
    margin = img[payload_off + len(payload):tail_off]
    check(all(b == 0 for b in margin),
          f"[0x{payload_off + len(payload):x}..{tail_off:x}) 100% zero margin "
          f"({len(margin)} B = {len(margin) / 1048576:.4f} MiB)")
    check(img[tail_off:size] == tpl[tail_off:size],
          f"[{tail_off}..{size}) last 64 B AVBf footer byte-identical to template")

    # ---- AVB footer ----
    print("\n--- AVBf footer @ -64 ---")
    f = img[-64:]
    magic = f[0:4]
    ver_maj, ver_min = struct.unpack_from(">II", f, 4)
    orig_size, vb_off, vb_size = struct.unpack_from(">QQQ", f, 12)
    reserved = f[36:64]
    check(magic == b"AVBf", f"footer magic == b'AVBf' (got {magic!r})")
    check(ver_maj == 1 and ver_min == 0, f"footer version == {ver_maj}.{ver_min}")
    check(orig_size == 0x225000, f"original_image_size == 0x{orig_size:x} ({orig_size})")
    check(vb_off == 0x225000, f"vbmeta_offset == 0x{vb_off:x} ({vb_off})")
    check(vb_size == 0x280, f"vbmeta_size == 0x{vb_size:x} ({vb_size})")
    check(all(b == 0 for b in reserved), "footer reserved[28] all zero")
    print(f"  footer: magic={magic!r} v{ver_maj}.{ver_min} "
          f"original_image_size=0x{orig_size:x} vbmeta_offset=0x{vb_off:x} vbmeta_size=0x{vb_size:x}")

    # ---- AVB0 vbmeta ----
    print("\n--- AVB0 vbmeta @ 0x225000 ---")
    vb = img[vb_off:vb_off + vb_size]
    check(len(vb) == 0x280, f"vbmeta slice length == 0x280 ({len(vb)})")
    check(vb[0:4] == b"AVB0", f"vbmeta magic == b'AVB0' (got {vb[0:4]!r})")
    hdr_fmt = ">4sIIQQIQQQQQQQQQQQII48sI"
    vals = struct.unpack_from(hdr_fmt, vb, 0)
    (m, req_maj, req_min, auth_sz, aux_sz, alg_type, hash_off, hash_sz,
     sig_off, sig_sz, pk_off, pk_sz, pkm_off, pkm_sz, desc_off, desc_sz,
     rollback_index, flags, riloc, release, reserved_flags) = vals
    print(f"  required_libavb_version={req_maj}.{req_min} auth_size={auth_sz} aux_size={aux_sz} "
          f"algorithm_type={alg_type}")
    print(f"  descriptors_offset={desc_off} descriptors_size={desc_sz} "
          f"rollback_index={rollback_index} flags={flags} rollback_index_location={riloc}")
    release_s = release.rstrip(b"\0")
    print(f"  release_string={release_s!r} reserved_flags={reserved_flags:#x}")
    check(req_maj == 1 and req_min == 0, "AVB0 version 1.0")
    check(auth_sz == 0 and aux_sz == 0x180, "auth_size == 0, aux_size == 384")
    check(alg_type == 0, "algorithm_type == 0 (NONE)")
    check(desc_sz == 360, "descriptors_size == 360")
    check(pk_sz == 0 and sig_sz == 0 and hash_sz == 0, "no pubkey/signature/hash blocks (algorithm NONE)")

    aux_start = 256 + auth_sz
    desc_start = aux_start + desc_off
    desc = vb[desc_start:desc_start + desc_sz]
    print(f"  descriptors @ vbmeta+0x{desc_start:x} (aux_start=0x{aux_start:x} + desc_off={desc_off})")

    # ---- Hash descriptor (tag 2) ----
    print("\n--- AVB0 hash descriptor ---")
    fmt = "!QQQ32sLLLL60s"
    (tag, nbf, image_size, algo, pnlen, saltlen, digestlen, dflags, _res) = struct.unpack_from(fmt, desc, 0)
    algo_s = algo.rstrip(b"\0").decode("ascii")
    off = 132
    pn = desc[off:off + pnlen]; off += pnlen
    salt = desc[off:off + saltlen]; off += saltlen
    digest = desc[off:off + digestlen]; off += digestlen
    print(f"  tag={tag} num_bytes_following={nbf} image_size=0x{image_size:x} ({image_size}) "
          f"hash_algorithm={algo_s!r} partition_name={pn!r} salt_len={saltlen} digest_len={digestlen} flags={dflags}")
    print(f"  salt   = {salt.hex()}")
    print(f"  digest = {digest.hex()}")
    check(tag == 2, "descriptor tag == 2 (AVB_HASH_DESCRIPTOR_TAG)")
    expected_nbf = ((132 - 16 + pnlen + saltlen + digestlen + 7) // 8) * 8
    check(nbf == expected_nbf, f"num_bytes_following == {expected_nbf}")
    check(algo_s == "sha256", "hash algorithm == sha256")
    check(pn == b"boot", "partition_name == b'boot'")
    check(image_size == orig_size, f"descriptor image_size (0x{image_size:x}) == footer original_image_size (0x{orig_size:x})")
    check(image_size <= len(img), f"image_size {image_size} <= file size {len(img)}")

    h_salted = hashlib.sha256(salt + img[:image_size]).hexdigest()
    h_raw = hashlib.sha256(img[:image_size]).hexdigest()
    print(f"  sha256(salt || image[0:0x{image_size:x}]) = {h_salted}")
    print(f"  sha256(image[0:0x{image_size:x}])         = {h_raw}")
    if saltlen:
        check(h_salted == digest.hex(), "AVB hash digest MATCHES sha256(salt || image[0:original_image_size))")
        print("  => AVB HASH CHECK: MATCH (salted, as avbtool computes it)")
    else:
        check(h_raw == digest.hex(), "AVB hash digest MATCHES sha256(image[0:original_image_size))")
        print("  => AVB HASH CHECK: MATCH (unsalted)")

    # ---- XNUP parse_payload on embedded slice ----
    print()
    slice_payload = img[payload_off:payload_off + len(payload)]
    parse_payload(slice_payload, base=0, label="embedded payload @0x400000", check=check)

    print("\n================ SUMMARY ================")
    print(f"output: {out_path}")
    print(f"size:   {len(img)} B ({len(img) / 1048576:.1f} MiB)")
    print(f"sha256: {hashlib.sha256(img).hexdigest()}")
    print(f"margin: {len(margin)} B zero from 0x{payload_off + len(payload):x} to 0x{tail_off:x}")
    if failures:
        print(f"\nFINAL: FAIL ({len(failures)} checks failed)")
        for f_ in failures:
            print("  -", f_)
        sys.exit(1)
    print("\nFINAL: ALL PASS")


if __name__ == "__main__":
    main()
