# 06 · macOS 构建结果与 Windows 继续操作（2026-12-21）

> 这一份接着 `logs/handoff-back.md`（Windows 解锁记录）往下写：
> 在 macOS 上用「复用 V97i 预编译内核/RAM 盘 + 自行编译 loader/UEFI + 自建 DSU 系统卷」的路线，
> 已把所有本机可离线完成的产物做好并校验；**尚未在手机上安装 DSU、也尚未真机启动 iOS**，
> 因为 Mac 的 USB 总线上没有枚举到手机（手机只有充电提示，见文末“已知问题”）。

---

## 一、这一阶段拿了什么、做了什么

| 产物 | 位置（本文件夹） | 大小 | SHA-256 |
|---|---|---:|---|
| DSU 安装包（24 GiB 槽位填充 + gzip） | `macos-build/dsu-system-template-23G90.gz` | 11,203,806,658 B | `dae4ae39e991e7780efa90a54da9c8dd3b6efdcef3dfa062029f6d0d1a42b309` |
| 未压缩的 iOS 系统卷（可选，留作 patch/重建） | `macos-build/system.apfs` | 11,475,243,008 B | `9be2ad32ac7e28ba90bc9e180f9f7b8ccfb4bc978a723565d0b5a4e5960040e7` |
| 临时引导器（UEFI + V92 loader，支持 `oem dsu`） | `macos-build/dada-usb.img` | 2,240,512 B | 见 `macos-build/SHA256SUMS.txt` |
| 引导器内的 XNU loader EFI | `macos-build/dada92.efi` | 89,600 B | 同上 |
| **V97i DSU 启动载荷（XNUP：kernel + ramdisk + cmdline）** | `macos-build/dada97i-dsu.bin` | 98,985,880 B | `bfeb69c8346824628bb9d5e1831dfad005f464f5eea255bb3af2765b45ab93bc` |
| 日用版启动载荷（备用） | `macos-build/dada97i-daily.bin` | 98,985,944 B | `77d615419b323bde0bd9cb4313141b5472abbd72b93c10f00eec8479a5207346` |
| 日用版 RAM 盘（备用/核对） | `macos-build/dada97i-daily.apfs` | 79,929,344 B | `6a7bcea1309762b03722382dd6d251235c4c17044d2f3b0f55cabb930d56febe` |

产物来源与核对：

- **V97i DSU 启动载荷**：由 `tools/build_v97i_dsu.py` 从作者发布的日用包重建（去掉 `ufs_native=1 ufs_write=1 var_store=1 dada_system=darwin var_fs=hfs`，保留 `ufs=2 rd=md0 … core0_idle=2`），SHA-256 与 `1xmxl/xiaomi15-dada-ios26` 仓库 `releases/v97i-dsu/manifest.json` 完全一致；kernel 散列 `192787a7…`、ramdisk 散列 `6a7bcea1…` 均与 `verified97i.json` 一致。
- **系统卷 `system.apfs`**：按 `base-dada/userland/userland/build.sh` 的系统卷流程组装：
  - Apple iPhone18,1 iOS 26.6.2 `23G90` Restore IPSW（11,518,964,040 B，SHA-256 `0ca5a8e3…`）解密后的 `os.dmg` / `systemos.dmg` / `cryptex-app` / `exclave`；
  - 根文件系统 14 GB（246,122 文件、246,032 目录、2,710 符号链接）由 K90 移植的 `ios26/fetch.sh` + `full-system.py` 提取并生成 `system.manifest`；
  - `/sbin/launchd` 换成自编译 `stage0`（宿主机 Apple clang 21，34,520 B，`/dev/md1`→`/redwood/sbin/init` 流程），`/sbin/launchd.ios` 为 Apple 原 launchd；
  - `/System/Library/LaunchDaemons` 用 V97i 日用 RAM 盘里的 564 个 plist；`/fw` 用日用 RAM 盘里的 134 个 adsp 固件文件；
  - `/System/Cryptexes/OS` = OS cryptex（含 86 个 `dyld_shared_cache_arm64e*`），`/System/Cryptexes/App` = App cryptex，`/private/preboot/Cryptexes/ExclaveOS` = ExclaveOS；
  - `private/var/staged_system_apps` 移到 `/Applications`，删除 `private/var`；建立 `System/Library/Audio/Plug-Ins/HAL/RedwoodAudio.driver -> /redwood/lib/RedwoodAudio.driver`、`System/Library/Extensions/RedwoodMetal.bundle -> /redwood/lib/RedwoodMetal.bundle`、`/redwood`、`/System/Volumes/iOS`；
  - 由 `mkapfs.py -z` 生成（耗时 262 s）：11.48 GB，2,801,573 块，已用自带的 `apfs.py` 回读校验卷名 `System`、关键路径、LaunchDaemons 数量等；
  - 由 `early-build/prepare_dsu_install_archive.py --slot-gib 24` 填充到 24 GiB 并 gzip（内置两次 SHA-256 校验 + 零填充校验通过）。
- **引导器 `dada-usb.img`**：
  - UEFI 固件：`7Night-kqx/uefi-dada` 固定提交 `794a84469fa576489a9fe4877ae6505478c8b126`，已应用 `base-dada/uefi-dada/uefi-dada.patch`，Docker（Ubuntu 24.04 + 清华源镜像 `hakios-uefi`）离线编译 `build_uefi.py -d dada -r RELEASE`，50 个镜像后校验通过，`Build/dadaPkg/RELEASE_CLANGPDB/FV/SILICIUM_UEFI.fd`（3,145,728 B）；
  - Loader：`versions/dada-port92/dada92.c`（带 `oem dsu` 与 `core0_idle` PSCI OSI 支持）用 Docker 内 clang 编译为 `dada92.efi`（PE32+ EFI AArch64，imagebase 0xA1000000，含 `oem dsu`、`hakios,psci-osi`、`core0_idle=` 等字符串）；
  - 用 `mkpayload.py --usb` + `mkxnuimg.py`（`UEFI_TARGET=dada FD_BASE=0xA7100000 FD_SIZE=0x300000 PAYLOAD_BASE=0xA8000000 HEADER_VERSION=4`）打包成 Android bootimg v4；布局与作者发布的 `dada92-usb.img` 一致：XNUP 位于 0x3000b0，载荷项 `loader.efi` + `usb=1`。

---

## 二、Windows 侧继续操作（手机已在 Android 且 `adb devices` 能看到）

> 所有工具都在本文件夹 `win-tools/`：
> - `win-tools/platform-tools/adb.exe`、`fastboot.exe`（Google 官方 Platform-Tools 37.0.3 Windows 版，含 DLL）
> - `win-tools/install_dsu.py`（把 11.2 GB gz 推到手机并调用 Android 自带 DSU 安装器）
> - `win-tools/boot_ios.py`（自动重启到 bootloader → `fastboot boot` 起 loader → stage 载荷 → `oem run` → 轮询日志）
>
> 下面的 `X:` 代表数据盘盘符（本文件夹所在盘）。建议先把 `macos-build\dsu-system-template-23G90.gz`（11.2 GB）复制到 Windows 本机硬盘再 push，外置盘直接读也可以，只是慢一点。

### 2.0 先确认手机状态

```bat
cd /d X:\Xiaomi15-iOS26-Handoff\win-tools
platform-tools\adb.exe devices
```

- 必须看到 `一串序列号    device`。若是 `unauthorized`：解锁手机点“允许 USB 调试”。
- 若像 Mac 一样完全看不到设备：换数据线、直插主板 USB 口，确认手机通知栏 USB 用途是“传输文件”而不是“仅充电”。之前 Windows 解锁时能用，说明线和口没问题。
- 确认手机剩余空间 ≥ 30 GB（之前 `/data` 有 214 GB 空闲，够）。
- 建议：**先把手机充满电或至少 50%**，安装过程不要拔线。

### 2.1 安装 DSU 系统镜像（约 11.2 GB 传输 + 10~30 分钟安装）

```powershell
cd X:\Xiaomi15-iOS26-Handoff\win-tools
python install_dsu.py --gz "X:\Xiaomi15-iOS26-Handoff\macos-build\dsu-system-template-23G90.gz" --adb "X:\Xiaomi15-iOS26-Handoff\win-tools\platform-tools\adb.exe"
```

脚本依次执行：

1. `adb push` 到 `/sdcard/Download/dsu-system.gz`；
2. `setprop persist.sys.fflag.override.settings_dynamic_system true`；
3. `am start-activity -W -n com.android.dynsystem/com.android.dynsystem.VerificationActivity -a android.os.image.action.START_INSTALL -d file:///storage/emulated/0/Download/dsu-system.gz --el KEY_SYSTEM_SIZE 25769803776 --el KEY_USERDATA_SIZE 2147483648`；
4. 每 5 秒查通知栏里 `com.android.dynsystem` 的进度，看到“准备就绪/Ready”后打印 `gsi_tool status` 并删掉手机上的 gz。

验收：`gsi_tool status` 里应出现 `installed`（以及 24 GiB 的 system slot）。**不要**在通知栏或 设置 → 开发者选项 → DSU 里点“启动/启用 DSU”，iOS 不走 Android 的 DSU 启动，而是下面用 fastboot 起。

如果脚本中途失败，可单独查看：

```bat
platform-tools\adb.exe shell gsi_tool status
platform-tools\adb.exe shell dumpsys notification --noredact | findstr /C:"com.android.dynsystem"
```

### 2.2 引导 iOS（DSU=2 路线）

手机保持 Android、USB 调试已授权，直接运行：

```powershell
cd X:\Xiaomi15-iOS26-Handoff\win-tools
python boot_ios.py ^
  --usb "X:\Xiaomi15-iOS26-Handoff\macos-build\dada-usb.img" ^
  --payload "X:\Xiaomi15-iOS26-Handoff\macos-build\dada97i-dsu.bin" ^
  --adb "X:\Xiaomi15-iOS26-Handoff\win-tools\platform-tools\adb.exe" ^
  --fastboot "X:\Xiaomi15-iOS26-Handoff\win-tools\platform-tools\fastboot.exe"
```

脚本做的事（等价手写命令）：

1. `adb reboot bootloader`，等 fastboot 出现；
2. `fastboot boot dada-usb.img`，等待 `fastboot getvar product` 返回 `xnuloader`；
3. `fastboot stage dada97i-dsu.bin`（约 99 MB），`fastboot oem run`；
4. 每 4 秒 `fastboot getvar result`，处于 running 时用 `fastboot oem log` + `fastboot get_staged` 抓内核日志到 `win-tools\logs\dsu-ios-HHMMSS.log`。

预期：

- 手机屏幕先黑一下再亮，显示内核/init 日志（`stage0dsu: the system volume from the phone's storage (/dev/ufs_dsu)` → `[ ok ] …` → `init: …` → `/sbin/launchd.ios` → SpringBoard/图标）；
- 第一次进 iOS 可能需要几分钟，默认轮询预算 180 s；可用 `--budget 600` 加长；
- 结束时脚本会 `fastboot oem stop` + `fastboot oem hang` 让看门狗重启回 Android（加 `--keep` 则不自动复位，方便继续看屏幕）。

手动停止/回 Android：

```bat
platform-tools\fastboot.exe oem stop
platform-tools\fastboot.exe oem hang
```

（或长按电源键强制重启；重启默认进 Android。）

### 2.3 需要记录/回传的内容

- `win-tools\logs\` 下的 `.log` 文件；
- 手机屏幕显示（照片/录屏都可以）；
- `gsi_tool status` 输出、`fastboot getvar product` / `result` 输出；
- 失败时记录在哪一步、报错原文（尤其是 `stage0dsu: cannot mount /dev/ufs_dsu`、`== PANIC`、`STOPPED`、`EARLY KERNEL` 这些关键字）。

---

## 三、已知问题与备选方案

1. **macOS 看不到手机 USB 设备**：插上后只有充电提示，`ioreg` 里没有任何小米/Android 设备（不是 adb 授权问题，是 USB 根本没枚举）。到 Windows 上用之前解锁时的数据线/USB 口即可。
2. **DSU 安装器被 HyperOS 限制**：若 `setprop` 或 `VerificationActivity` 报错/不动，先看 `gsi_tool status` 和 `adb logcat | findstr dynsystem`；备选：
   - 用作者仓库的 `base-dada/base/tools/dada-dsu.sh install system.apfs`（需 Git Bash/WSL，脚本用 `stat -f %z` 是 macOS 写法，Windows 上直接把 `macos-build/system.apfs` 当参数给它会重新 gzip，较慢且要改 `stat` 命令）；
   - 或手工按 2.1 的 3 条命令在 cmd 里逐条执行。
3. **Loader 起不来或 `oem dsu` 不认**：确认用的是 `macos-build/dada-usb.img`（内含 `dada92.efi`），不要用旧的 V74 版 `dada-usb.img`。本机编译的 UEFI 与作者发布的 `dada92-usb.img` 唯一区别是编译器版本（Ubuntu clang 18 vs 原作者环境），尚未真机验证。
4. **系统镜像本身未被作者之外的机器验证**：`releases/v97i-dsu/README.md` 明确写了这是开发预览包，作者没有用这份新 DSU 启动包做真机验收。我们已经逐项对齐了仓库里的 `build.sh` 系统卷配方与 `early-build/pack_dsu_candidate.sh` 的断言（`sbin/launchd.ios`、`System/Cryptexes/App`、`private/preboot/Cryptexes/ExclaveOS` 等），但若启动失败属于正常排查范围。
5. **仍有效的安全约束**（来自 `logs/handoff-back.md`）：
   - 绝对不要 `fastboot oem lock` / 重新上锁；
   - 不要升级 HyperOS 4；
   - DSU 镜像在 userdata 的独立槽位里，不写 Android 系统分区；要撤掉可在 Android 的 设置 → 开发者选项 → DSU → 丢弃（Discard），或删除 DSU 通知。

---

## 四、如果以后还要在 macOS 上重建

macOS 本机工作目录 `~/ios26-dada-work/` 仍保留：

- `xiaomi15-dada-ios26/`（仓库快照，含 `base-dada/`、`early-build/`、`versions/dada-port92/dada92.c`）
- `ios26-src/`（解出来的 iOS 26.6.2 rootfs / cryptex / exclave / manifest）
- `dsu-sysroot/`（按 build.sh 组合好的 sysroot，可直接重跑 `mkapfs.py`）
- `dsu-build/`（所有本机产物原件）
- `daily-extract/`（日用 RAM 盘解包内容）
- `~/dada-uefi-build/`（uefi-dada 源码 + 构建产物 + Docker 镜像 `hakios-uefi`）
- `tools/build_sysroot.py`、`tools/extract_apfs.py`、`tools/dada_install_dsu.py`、`tools/dada_boot_dsu.py`
