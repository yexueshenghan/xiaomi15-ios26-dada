#!/usr/bin/env python3
"""Install the iOS DSU system image on the Xiaomi 15 through Android's own DSU installer.

Works on Windows (Python 3.8+) and macOS/Linux.
The phone must be booted into Android with USB debugging enabled and authorized.

Example (Windows PowerShell):
  python install_dsu.py --gz "D:\\...\\macos-build\\dsu-system-template-23G90.gz" ^
                        --adb "C:\\platform-tools\\adb.exe"
"""
import argparse
import subprocess
import sys
import time
from pathlib import Path

SLOT = 25769803776  # 24 GiB, same as base-dada/base/tools/dada-dsu.sh default DSU_SIZE


def adb(adb_path, *args, timeout=60, check=True):
    r = subprocess.run([adb_path, *args], capture_output=True, text=True,
                       encoding='utf-8', errors='replace', timeout=timeout)
    if check and r.returncode != 0:
        raise RuntimeError('adb %s: %s' % (args, r.stderr.strip()))
    return r


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--gz', required=True, help='padded gzip DSU archive (dsu-system-template-23G90.gz)')
    ap.add_argument('--adb', default='adb', help='path to adb executable')
    ap.add_argument('--status', action='store_true', help='only print gsi_tool status')
    ap.add_argument('--no-push', action='store_true', help='skip adb push (already on phone)')
    args = ap.parse_args()

    devs = adb(args.adb, 'devices', check=False).stdout.strip().splitlines()[1:]
    devs = [d for d in devs if d.strip().endswith('\tdevice')]
    if not devs:
        sys.exit('no Android device in adb (check USB cable / USB debugging authorization)')
    print('device:', devs[0])
    print(adb(args.adb, 'shell', 'gsi_tool', 'status', check=False).stdout.strip())
    if args.status:
        return

    if not args.no_push:
        gz = Path(args.gz)
        print('archive:', gz, gz.stat().st_size, 'bytes')
        print('pushing to /sdcard/Download/dsu-system.gz (about 11 GB, takes several minutes) ...', flush=True)
        t0 = time.time()
        r = subprocess.run([args.adb, 'push', str(gz), '/sdcard/Download/dsu-system.gz'])
        if r.returncode != 0:
            sys.exit('adb push failed')
        print('pushed in %.0f s' % (time.time() - t0), flush=True)

    adb(args.adb, 'shell', 'setprop', 'persist.sys.fflag.override.settings_dynamic_system', 'true', check=False)
    out = adb(args.adb, 'shell', 'am', 'start-activity', '-W',
              '-n', 'com.android.dynsystem/com.android.dynsystem.VerificationActivity',
              '-a', 'android.os.image.action.START_INSTALL',
              '-d', 'file:///storage/emulated/0/Download/dsu-system.gz',
              '--el', 'KEY_SYSTEM_SIZE', str(SLOT),
              '--el', 'KEY_USERDATA_SIZE', '2147483648', check=False)
    print('installer:', (out.stdout + out.stderr).strip()[:400], flush=True)

    busy = False
    for i in range(1, 361):
        time.sleep(5)
        n = adb(args.adb, 'shell',
                'dumpsys notification --noredact 2>/dev/null | grep -A30 "pkg=com.android.dynsystem" | grep -m1 "android.text="',
                check=False).stdout.strip()
        low = n.lower()
        if '准备就绪' in n or 'ready' in low:
            if busy:
                print('installer ready after ~%d s' % (i * 5), flush=True)
                break
        elif n:
            busy = True
        if i % 6 == 0:
            print('[%d s] %s' % (i * 5, n[:160]), flush=True)
    else:
        print('never saw the installer finish; check with --status', flush=True)
    print(adb(args.adb, 'shell', 'gsi_tool', 'status', check=False).stdout.strip())
    adb(args.adb, 'shell', 'rm', '-f', '/sdcard/Download/dsu-system.gz', check=False)


if __name__ == '__main__':
    main()
