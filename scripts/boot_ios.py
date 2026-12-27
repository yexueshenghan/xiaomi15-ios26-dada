#!/usr/bin/env python3
"""Boot iOS on the Xiaomi 15 from the installed DSU image (DSU=2 profile, prebuilt V97i payload).

Works on Windows (Python 3.8+) and macOS/Linux.

Steps: phone in Android (USB debugging authorized) or fastboot ->
  adb reboot bootloader -> fastboot boot dada-usb.img -> wait for product xnuloader ->
  fastboot stage dada97i-dsu.bin -> fastboot oem run -> poll logs.

Example (Windows PowerShell):
  python boot_ios.py --usb "D:\\...\\macos-build\\dada-usb.img" ^
                     --payload "D:\\...\\macos-build\\dada97i-dsu.bin" ^
                     --adb "C:\\platform-tools\\adb.exe" --fastboot "C:\\platform-tools\\fastboot.exe"
"""
import argparse
import subprocess
import sys
import time
from datetime import datetime
from pathlib import Path

HERE = Path(__file__).resolve().parent


def run(cmd, timeout=30):
    try:
        return subprocess.run(cmd, capture_output=True, text=True,
                              encoding='utf-8', errors='replace', timeout=timeout)
    except subprocess.TimeoutExpired:
        return subprocess.CompletedProcess(cmd, 124, '', 'timeout')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--name', default='dsu-ios')
    ap.add_argument('--budget', type=int, default=180)
    ap.add_argument('--usb', required=True, help='dada-usb.img (UEFI + V92 loader with oem dsu)')
    ap.add_argument('--payload', required=True, help='dada97i-dsu.bin (prebuilt V97i DSU XNUP payload)')
    ap.add_argument('--adb', default='adb')
    ap.add_argument('--fastboot', default='fastboot')
    ap.add_argument('--keep', action='store_true', help='leave the loader running at the end')
    ap.add_argument('--no-run', action='store_true', help='bring the loader up only')
    ap.add_argument('--logs', default=str(HERE / 'logs'))
    args = ap.parse_args()

    logs = Path(args.logs)
    logs.mkdir(parents=True, exist_ok=True)
    stamp = datetime.now().strftime('%H%M%S')
    live = logs / ('%s-%s.log' % (args.name, stamp))

    def adb_device():
        r = run([args.adb, 'devices'])
        return any(line.strip().endswith('\tdevice') for line in r.stdout.splitlines()[1:])

    def fb_product():
        r = run([args.fastboot, 'getvar', 'product'])
        for line in (r.stderr + r.stdout).splitlines():
            if line.startswith('product:'):
                return line.split(':', 1)[1].strip()
        return None

    def fetch_log(dest):
        r = run([args.fastboot, 'oem', 'log'], timeout=15)
        if 'OKAY' not in (r.stdout + r.stderr):
            return False
        try:
            dest.unlink()
        except FileNotFoundError:
            pass
        r = run([args.fastboot, 'get_staged', str(dest)], timeout=30)
        return r.returncode == 0 and dest.exists() and dest.stat().st_size > 0

    # 1. get to the loader
    if adb_device():
        print('phone: android -> reboot bootloader', flush=True)
        run([args.adb, 'reboot', 'bootloader'], timeout=20)
        time.sleep(6)
    prod = None
    for _ in range(40):
        prod = fb_product()
        if prod is not None:
            break
        time.sleep(3)
    if prod is None:
        sys.exit('phone not answering fastboot (is the bootloader unlocked and USB connected?)')
    print('fastboot product:', prod, flush=True)
    if 'xnuloader' not in prod:
        r = run([args.fastboot, 'boot', args.usb], timeout=60)
        print('fastboot boot:', (r.stdout + r.stderr).strip()[-200:], flush=True)
        for _ in range(40):
            time.sleep(3)
            prod = fb_product()
            if prod and 'xnuloader' in prod:
                break
        else:
            sys.exit('loader did not come up')
    print('phone: xnuloader ready', flush=True)
    if args.no_run:
        return

    # 2. stage the prebuilt V97i DSU payload and run it
    r = run([args.fastboot, 'stage', args.payload], timeout=300)
    if r.returncode != 0:
        sys.exit('stage failed: %s' % (r.stdout + r.stderr).strip()[-200:])
    r = run([args.fastboot, 'oem', 'run'], timeout=20)
    print('oem run:', (r.stdout + r.stderr).strip()[-120:], flush=True)
    print('run started: budget %d s, log -> %s' % (args.budget, live), flush=True)

    # 3. poll the loader
    time.sleep(10)
    fails = 0
    result = ''
    t = 10
    while t < args.budget + 200:
        time.sleep(4)
        t += 4
        r = run([args.fastboot, 'getvar', 'result'], timeout=15)
        res = ''
        for line in (r.stderr + r.stdout).splitlines():
            if line.startswith('result:'):
                res = line.split(':', 1)[1].strip()
                break
        if not res:
            fails += 1
            print('[%d s] no answer (%d)' % (t, fails), flush=True)
            if fails >= 2 and adb_device():
                print('[%d s] phone is back in Android (watchdog reset it)' % t, flush=True)
                result = 'reset-to-android'
                break
            if fails >= 20:
                break
            continue
        fails = 0
        result = res
        if 'running' in res:
            if fetch_log(live):
                print('[%d s] running, log %d bytes' % (t, live.stat().st_size), flush=True)
            else:
                print('[%d s] running (log fetch failed)' % t, flush=True)
        else:
            print('[%d s] result: %s' % (t, res), flush=True)
            break

    if live.exists():
        data = live.read_bytes()
        print('--- log tail ---')
        print(data[-1500:].decode('utf-8', 'replace'))
        for line in data.decode('utf-8', 'replace').splitlines():
            if any(k in line for k in ('== PANIC', 'STOPPED', 'EARLY KERNEL', 'stage0dsu', 'init:')):
                print('|', line[:200])
    print('final result:', result or 'unknown')
    if not args.keep:
        print('resetting phone via watchdog ...', flush=True)
        run([args.fastboot, 'oem', 'stop'], timeout=15)
        run([args.fastboot, 'oem', 'hang'], timeout=15)
        for i in range(60):
            if adb_device():
                print('phone back in Android after ~%d s' % (i * 5))
                break
            time.sleep(5)
        else:
            print('phone not back in Android after 300 s')


if __name__ == '__main__':
    main()
