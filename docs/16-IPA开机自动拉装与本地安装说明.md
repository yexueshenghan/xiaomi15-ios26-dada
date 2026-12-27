# 16 — 小米 15 iOS 26：IPA 开机自动拉装与安装说明

> 本文档记录已实机验证通过的 **Mac → 小米 15（iOS 26）免打字自动拉装 `.ipa` / `.tipa`** 标准流程，供用户与后续接手 Agent 直接复现。
> 已实机成功拉装案例：`Tools_2.2.0.ipa`（16 MB）、`QQ_9.5.0.ipa`（385 MB）、`LocalSend_1.19.1.ipa`（27 MB）、`Filza.tipa`（13.9 MB）。

---

## 一、核心原理与安全性

1. **为什么不用浏览器下载或 TrollStore 手打网址**：
   - iOS 26 上 `NSURLSession` 默认受 ATS 拦截明文 `http://`，且在手机上输入带下划线的长文件名不便。
   - ramdisk 内置了纯 POSIX TCP socket 编写的 `/redwood/bin/dada-fetch-install`：开机后轮询等待局域网 Wi-Fi 就绪，直接以 HTTP/1.0 流式下载到 `/private/var/tmp/fetch_install.ipa`（不占用大内存，385 MB 包实测约 30 秒下完），校验 ZIP `PK` 头后调用 `/redwood/bin/trollstorehelper install` 永久安装到 **52 GiB 原生 HFSX `/private/var`**。
2. **开机免点自动连 Wi-Fi**：
   - `wip25` 及后续内核已集成 K90 同款 `/private/var/db/wifi.standing` 自动重连机制，冷启动后无需触屏即可自动连上已保存 Wi-Fi 并获取 DHCP IP。
3. **零分区风险（不动 `boot_b` 双系统）**：
   - 全程通过 `fastboot boot dada-usb-k90stack.img` 内存零写入引导临时载荷，**不刷写 `boot_a`/`boot_b` 或任何原厂分区**。安装完成后重启即可无缝回到 `boot_b`（`wip31` 5G VoLTE 双系统），已安装 App 永久保留在 52 GiB HFSX 硬盘中。

---

## 二、前置核验（必做）

1. **确认 `.ipa` / `.tipa` 已砸壳（`cryptid=0`）或为开源免加密包**：
   ```bash
   python3 - <<'PY'
   import zipfile, plistlib, struct, sys
   path = '<HOME>/Downloads/目标文件.ipa'
   z = zipfile.ZipFile(path)
   ip = [n for n in z.namelist() if n.endswith('.app/Info.plist') and n.count('/') == 2][0]
   pl = plistlib.loads(z.read(ip))
   exe = pl['CFBundleExecutable']
   print('BundleID:', pl.get('CFBundleIdentifier'), 'Ver:', pl.get('CFBundleShortVersionString'), 'MinOS:', pl.get('MinimumOSVersion'))
   d = z.read(ip.rsplit('/', 1)[0] + '/' + exe)
   if struct.unpack_from('<I', d, 0)[0] == 0xcafebabe:
       off = struct.unpack_from('>5I', d, 8)[2]
       d = d[off:]
   nc = struct.unpack_from('<I', d, 16)[0]
   o = 32
   for _ in range(nc):
       c, s = struct.unpack_from('<II', d, o)
       if c in (0x21, 0x2c):
           print('cryptid =', struct.unpack_from('<III', d, o + 8)[2])
       o += s
   PY
   ```
   - `cryptid = 0`（或无加密段）才可被 TrollStore 正常启动。
   - **包体大小限制**：`dada-fetch-install` 要求文件大于 100 KB（过小的 23 KB 包会被判定为无效响应而重试）。

---

## 三、标准操作步骤（4 步）

### 第 1 步：在 Mac 开启局域网 HTTP 服务
查看 Mac 当前局域网 IP（通常为 `192.168.1.10`）：
```bash
ipconfig getifaddr en0 || ipconfig getifaddr en1
```
二选一开启下载目录共享：
- **方式 A（命令行临时服务，推荐）**：
  ```bash
  python3 -m http.server 8088 --bind 0.0.0.0 --directory <HOME>/Downloads
  ```
  对应下载地址：`http://<Mac_IP>:8088/<文件名.ipa>`
- **方式 B（已打开 `~/Applications/DadaTransfer.app`）**：
  默认监听 `8765` 端口，对应下载地址：`http://<Mac_IP>:8765/f/<文件名.ipa>`

自检返回 `200`：
```bash
curl -s -o /dev/null -w "%{http_code}\n" http://127.0.0.1:8088/<文件名.ipa>
```

---

### 第 2 步：往 ramdisk 的 `etc/rc.jobs` 追加拉装行并打一次性 XNUP 载荷

`dada-fetch-install` 调用格式：
```text
/redwood/bin/dada-fetch-install <http://IP:端口/路径/文件名.ipa> <持久化防重标记文件路径>
```
- 防重标记必须放在 `/private/var/db/.dada_<自定义名>_installed`（位于持久化 HFSX，安装一次后自动跳过，不会重复下载）。
- 打包完**必须立即恢复 `etc/rc.jobs`**，避免污染干净基线目录；一次性载荷放到 `macos-build/archive/`。

> [!IMPORTANT]
> **文件系统匹配（必看）**：打包一次性拉装载荷时，所选 `BASE_BIN` 及其 ramdisk 必须与手机当前 `/private/var` 的文件系统一致：
> - 若当前为 **HFSX 卷（`var_fs=hfs`，如 `wip25`/`wip31`）**，使用 `wip25`/`wip31` 基线；
> - 若已升级为 **原生可写 APFS 卷（`var_fs=apfs`，如 `wip34h-apfs.bin` 及后续基线）**，请把下面脚本中的 `BASE_BIN`、`RROOT`、`MANIFEST` 替换为当前最新的 APFS 基线（并沿用 `mkapfs.py -z --plain fw`），切勿用旧 `var_fs=hfs` 载荷去挂载 APFS 卷。

完整打包脚本示例（替换 `IPA_URL`、`MARKER`、`OUT_NAME`）：
```bash
set -e
IPA_URL="http://192.168.1.10:8088/Example.ipa"
MARKER="/private/var/db/.dada_example_installed"
OUT_BIN="<WORKSPACE>/Xiaomi15-iOS26-Handoff/macos-build/archive/dada97i-temp-install.bin"

MAC_KIT="<HOME>/ios26-dada-work/mac-kit-bb-pref"
RROOT="$MAC_KIT/ramdisk-root-ramdisk-k90stack-pref-wip23"
MANIFEST="$MAC_KIT/ramdisk-k90stack-pref-wip23c.manifest"
MKAPFS="<HOME>/ios26-dada-work/k90-full/hackios-xnu-userland-k90-port/tools/apfs/mkapfs.py"
BASE_BIN="<WORKSPACE>/Xiaomi15-iOS26-Handoff/macos-build/dada97i-k90stack-fb120-pref-wip25-hfs-wifi-bt-torch.bin"

cp "$RROOT/etc/rc.jobs" /tmp/rc.jobs.install.bak
printf '/redwood/bin/dada-fetch-install %s %s\n' "$IPA_URL" "$MARKER" >> "$RROOT/etc/rc.jobs"
python3 "$MKAPFS" -o "$MAC_KIT/out/ramdisk-temp-install.apfs" "redwood=$RROOT,manifest=$MANIFEST"
cp /tmp/rc.jobs.install.bak "$RROOT/etc/rc.jobs"

python3 - "$BASE_BIN" "$MAC_KIT/out/ramdisk-temp-install.apfs" "$OUT_BIN" <<'PY'
import sys, struct, hashlib
def parse(d):
    bl = struct.unpack_from("<I", d, 4)[0]; off = 8; s = []
    while off + 24 <= 8 + bl:
        n = d[off:off+16].rstrip(b"\0").decode()
        l, _ = struct.unpack_from("<II", d, off+16)
        if l == 0: break
        s.append((n, d[off+24:off+24+l]))
        off += 24 + ((l + 15) // 16) * 16
    return s
def pack(segs):
    b = bytearray()
    for n, p in segs:
        b += n.encode().ljust(16, b"\0") + struct.pack("<II", len(p), 0) + p + b"\0" * ((-len(p)) % 16)
    b += b"\0" * 24
    return b"XNUP" + struct.pack("<I", len(b)) + bytes(b)
base = dict(parse(open(sys.argv[1], "rb").read()))
rd = open(sys.argv[2], "rb").read()
out = pack([("kernel", base["kernel"]), ("ramdisk", rd), ("cmdline", base["cmdline"])])
open(sys.argv[3], "wb").write(out)
print("OUT:", sys.argv[3], len(out), hashlib.sha256(out).hexdigest()[:16])
PY
```

---

### 第 3 步：零写入冷启动手机并自动拉装

> [!IMPORTANT]
> **双系统 `boot_b` 必读坑**：手机已刷入 `boot_b` 免电脑双系统菜单（`wip31`）后，直接执行 `fastboot oem hang` 会默认重启回 `boot_b` 里的旧 iOS 而不是安卓！
> 因此务必先让手机**切回安卓（开机菜单选 `[2]`）或直接长按「电源 + 音量下」进原厂 Fastboot**，再执行以下命令：

```bash
FB=<HOME>/ios26-dada-work/tools/platform-tools/platform-tools/fastboot
ADB=<HOME>/ios26-dada-work/tools/platform-tools/platform-tools/adb
IMG=<WORKSPACE>/Xiaomi15-iOS26-Handoff/macos-build/dada-usb-k90stack.img
OUT=<WORKSPACE>/Xiaomi15-iOS26-Handoff/macos-build/archive/dada97i-temp-install.bin

# 若当前在安卓，先切入 Bootloader Fastboot
$ADB get-state 2>/dev/null | grep -q device && $ADB reboot bootloader
while ! $FB devices | grep -q fastboot; do sleep 1; done

# 零写入加载 xnuloader
$FB boot "$IMG"
while ! $FB getvar product 2>&1 | grep -q xnuloader; do sleep 1; done

# 推送并运行一次性拉装载荷
$FB stage "$OUT"
$FB oem run
```

---

### 第 4 步：抓日志核验安装成功并收尾

启动约 60–90 秒后抓 `oem log` 核验：
```bash
$FB oem log
$FB get_staged /tmp/ipa-install.log
grep -iE "wifi: loaded|dwlan: join finished|dada-fetch-install:|trollstorehelper install exited" /tmp/ipa-install.log
```
看到以下三类日志即表示 **100% 永久安装成功**：
1. `wifi: loaded standing network "<SSID>" (sec=1) from /private/var/db/wifi.standing` → `dwlan: join finished: result=0`
2. `dada-fetch-install: downloaded <字节数> bytes (PK valid) on attempt <N>`
3. `dada-fetch-install: trollstorehelper install exited 0`

**收尾**：
- 关闭 Mac 端临时 HTTP 进程；
- 重启手机即可自动回到日常的 `boot_b`（`wip31` 5G VoLTE 双系统），新装 App 已持久化在 52 GiB HFSX 硬盘中，重启不丢。

---

## 四、免电脑日常方案（已装好 LocalSend + Filza 后）

由于现已通过上述流程将 **LocalSend 1.19.1** 和 **Filza 4.0** 永久装入系统，日常传装新 IPA 可以直接免电脑：
1. 在另一台 iPhone / Mac / Windows 上用 **LocalSend** 把砸壳 `.ipa` 传到小米 15；
2. 若 iOS Share Sheet 分享面板白屏，直接打开小米 15 桌面 **Filza**，在 LocalSend 的 App 数据目录（`/var/mobile/Containers/Data/Application/<UUID>/Documents/`）里找到收到的 `.ipa`，直接用 Filza / TrollStore 打开安装。

---

## 五、历史实机成功日志索引

| IPA | 大小 | 实机日志路径 |
|---|---|---|
| `Tools_2.2.0.ipa` | 16 MB | `logs/wip22d-hfs-mac/after-install.log` |
| `QQ_9.5.0.ipa` | 385 MB | `logs/wip25b-mac/after-qq-done.log` |
| `LocalSend_1.19.1.ipa` | 27 MB | `logs/wip25c-mac/install-done.log` |
| `Filza.tipa` | 13.9 MB | `logs/wip25d-mac/install-live.log` |
