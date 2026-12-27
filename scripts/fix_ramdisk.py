#!/usr/bin/env python3
"""Apply the Xiaomi 15 K90-stack ramdisk fixes to a directory extracted with extract_apfs.py.

Usage: fix_ramdisk.py --root DIR --manifest MANIFEST [--assets ASSETS_DIR]
Fixes:
  * replace etc/var.skel with a <= 16383-byte skeleton (adds annibale cache dirs + plists)
  * seed CAEnableIOSurfaceCompression=false for SpringBoard/backboardd/global preferences
  * add the two new plist files to the mkapfs manifest
"""
import argparse, os, plistlib, shutil, sys
HERE = os.path.dirname(os.path.abspath(__file__))
pref_files = ["com.apple.springboard.plist", ".GlobalPreferences.plist",
              "com.apple.backboardd.plist", "backboardd.plist"]
new_plists = ["var/mobile/Library/Preferences/com.apple.backboardd.plist",
              "var/mobile/Library/Preferences/backboardd.plist"]

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    ap.add_argument("--manifest", required=True)
    ap.add_argument("--assets", default=os.path.join(HERE, "..", "assets"))
    a = ap.parse_args()
    root, assets = os.path.abspath(a.root), os.path.abspath(a.assets)
    skel = open(os.path.join(assets, "var.skel"), "rb").read()
    if len(skel) > 16383:
        raise SystemExit("var.skel too large")
    open(os.path.join(root, "etc", "var.skel"), "wb").write(skel)
    prefdir = os.path.join(root, "var", "mobile", "Library", "Preferences")
    os.makedirs(prefdir, exist_ok=True)
    for name in pref_files:
        dst = os.path.join(prefdir, name)
        src = os.path.join(assets, "Preferences", name)
        if name in ("com.apple.springboard.plist", ".GlobalPreferences.plist") and os.path.exists(dst):
            data = plistlib.load(open(dst, "rb"))
            data["CAEnableIOSurfaceCompression"] = False
            fmt = plistlib.FMT_BINARY if name == ".GlobalPreferences.plist" else plistlib.FMT_XML
            open(dst, "wb").write(plistlib.dumps(data, fmt=fmt))
        else:
            shutil.copyfile(src, dst)
        os.chmod(dst, 0o644)
    lines = open(a.manifest, "rb").read().splitlines()
    have = {l.split(b"\t")[-1] for l in lines if b"\t" in l}
    add = [b"100664\t0\t0\t" + p.encode() for p in new_plists if p.encode() not in have]
    if add:
        lines.extend(add)
        open(a.manifest, "wb").write(b"\n".join(lines) + b"\n")
    print(f"fixed {root}: var.skel {len(skel)} bytes, manifest {len(lines)} lines")

if __name__ == "__main__":
    main()
