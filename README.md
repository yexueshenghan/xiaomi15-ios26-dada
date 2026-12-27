# 小米 15（dada）原生运行 iOS 26.6.2 — 双系统 · 52 GiB APFS · 24 MHz 音频 · 5G VoLTE

> **当前版本：`v0.35i`（2026-12-27）** — 第一阶段「音频黄金基线」
> 设备：Xiaomi 15（代号 `dada`，Snapdragon 8 Elite / SM8750）
> 目标系统：iOS 26.6.2（23G90，iPhone18,1 / arm64e 用户态）
> 黄金基线：`dada-boot-b-ios-wip35i-apfs-24mhz-audio-v4.img`（96 MiB，SHA-256 `aef58356…`）
> 配套 RAM 载荷：`wip35i-audio-final.bin`（92,941,304 B，SHA-256 `ad6ed2fa…`）

本项目是小米 15（`dada`）上运行原生 iOS 26 的完整开源整理：**免编译即可套用的 Release 二进制** + **可 100% 复现内核与用户态的用户态源码/补丁/脚本** + **换电脑无缝接力的开发文档**。

> ⚠️ 仅适用于**你自己的设备**与**你合法获取的 iOS 26.6.2（23G90）镜像**。本仓库不包含 Apple 系统卷（`system.apfs`/IPSW）、Apple/Qualcomm/小米专有固件、每机唯一的 LUN5/EFS/射频校准分区或任何个人数据。请先阅读 [`NOTICE.md`](NOTICE.md) 与 [`LICENSE`](LICENSE)。

---

## 一、功能支持矩阵（v0.35i，2026-12-27 真机验收状态）

### ✅ 启动与双系统
| 功能 | 状态 | 说明 |
|---|---|---|
| `dada-menu-v4` OLED 亮屏图形开机菜单 | ✅ | 8 秒倒计时、音量键选单（音量下/上切换，电源键确认）；`[1] Boot iOS 26`、`[2] Reboot to Android (Slot A)`、`[3] USB Fastboot Debug` |
| 免电脑切回原厂 Android | ✅ | 菜单选 `[2]` 自动切换 GPT/槽位并重启回 Android（不依赖电脑） |
| 安卓侧 KernelSU 一键切回 iOS 26 | ✅ | KernelSU 模块「`切换到 iOS 26 (Slot B)`」调用官方 `IBootControl.setActiveBootSlot(1)`（见 §五 方式 B） |
| 双系统固化 `boot_b`（96 MiB） | ✅ | `boot_a`/LUN0 GPT/`/data`/DSU/LUN5 均不改动 |

### ✅ 存储与安装
| 功能 | 状态 | 说明 |
|---|---|---|
| 52 GiB 原生可写持久 APFS `/private/var` | ✅ | 64 GiB DSU（12 GiB System + 52 GiB APFS Data），原生 APFS 内核驱动，重启持久 |
| 文件 App「我的 iPhone」 | ✅ | 基于真实 `usermanagerd` Persona + `LocalStorageFileProvider` |
| LocalSend 局域网互传 | ✅ | 配合文件 App / Filza 完成传包闭环 |
| TrollStore UI 真机直装 IPA | ✅ | 修复 `spawn_validate_persona`/`chgproccnt`，彻底解决「安装错误 1」 |
| 文件→我的 iPhone / 打开文件 / Safari 分享 | ✅ | 52 GiB APFS 版本已验收 |

### ✅ 音频与通话
| 功能 | 状态 | 说明 |
|---|---|---|
| 24 MHz Mach 时基（`ANNIBALE_ARM64E_USERLAND=1` + `bitbang_wait` 时基修正） | ✅ | `dada-swift-clock: hz=24000000`；外放 / 听筒 / 王者荣耀游戏音频 0 欠载、无爆音 |
| 通话听筒 / 外放切换 | ✅ | `OBJECT_RECEIVER` + `GPIO67` + `0x42` 10 dB / 双功放 14 dB + CS35L43 HPF/ZC + `redwood_guard` |
| 通话麦克风 | ✅ | `gain=6, vol=6` 防削波、`0 frames skipped` |
| 通话界面「更多」不卡死 | ✅ | `com.apple.airplayd.plist` + K90 FeatureFlags 解析（571 LaunchDaemons + 32 LaunchAngels + 733 AppExtensions） |

### ✅ 蜂窝与网络
| 功能 | 状态 | 说明 |
|---|---|---|
| 双实体 SIM 5G SA/NSA | ✅ | 5G 信号、蜂窝数据、短信收发、电话拨出接听均实机验收 |
| Skywalk 高速 5G 上网 | ✅ | `pdp_ip0..3` |
| VoLTE / VoNR IMS | ✅ | `CommCenter` + IPsec 3DES-CBC 等 K90 同源修复 |
| 只读 QTEE / CPFM | ✅ | LUN5/EFS/RPMB/persist 严格零写入（`EFS LUN5 CLEAN`） |
| Wi-Fi 开机自动重连 | ✅ | `org.unixnu.wifi.supplicant` + `/private/var/db/wifi.standing`，`dwlan: join finished: result=0` |
| 设置内 Wi-Fi 开关正常 | ✅ | 可正常开关 Wi-Fi |
| 蓝牙 | ✅ | WCN7850 固件下载 + HCI 正常 |

### ✅ 显示与硬件
| 功能 | 状态 | 说明 |
|---|---|---|
| Adreno 830 GPU 120 Hz Metal | ✅ | K90 直连栈（`adreno8` + `AnnibaleGPU` + `AnnibaleMetal` + `libannibaleair`） |
| 原生 OLED 控制中心 / 设置亮度调节 | ✅ | `MiniAppleARMBacklight` + DCS `0x51` 实时调光 |
| PM8550 手电筒与 45°C 温控 | ✅ | 锁屏/控制中心手电筒正常，`torch_max_s=120` |
| 小米 MCA 充电稳态 | ✅ | 5V/3A 稳态，充电不掉电 |
| 触摸 S3910 | ✅ | `dadatouch=1` 原生触摸 |

### ⚠️ 部分可用
| 功能 | 状态 | 现象 / 线索 |
|---|---|---|
| 语音备忘录 | ⚠️ | 不崩溃不中断，但**录后回放静音**（`wip35f` 可录 8.6 s，`.qta` 21 KB 四轨，PCM 为 0；见 `ROADMAP.md` P2-6） |
| 「存储到文件」与备忘录协同分享 | ⚠️ | `SaveToFiles` 被 `launchd` 以 `OS_REASON_LIBXPC (7) code 0x3` 强杀；备忘录分享面板偶发空白页 |
| 王者荣耀 | ⚠️ | **音频已修好**（0 欠载无爆音）；**画面渲染异常**待修（修复前需用户提供录屏） |

### ❌ 待开发 / 待修
| 功能 | 状态 | 说明 |
|---|---|---|
| 锁屏密码与屏下指纹（Touch ID / BiometricKit） | ❌ | 无法设置锁屏密码（Keybag/SEP 链路），无屏下指纹；参考红米 K90 进展（P1-3） |
| 隔空投送（AirDrop / AWDL） | ❌ | 未开发（P1-4） |
| Apple ID 登录与 App Store | ❌ | 无真实 Secure Enclave / FairPlay；待评估可用范围（P1-5） |
| 相机 | ❌ | 当前 `sharedCaptureDeviceVendor` 对非手电筒调用方返回 nil（无相机设备） |
| GPS | ❌ | 当前 cmdline `exec_deny` 屏蔽 `gpsd` |
| 系统能耗与续航优化 | ❌ | 清理空转/崩环后台守护进程（`UARPUpdaterServiceUSBPD`/`mobileassetd` 等）、长待机 Jetsam 治理（P1-2） |

完整待办与已有线索见 [`ROADMAP.md`](ROADMAP.md)。

---

## 二、仓库结构

```
├── README.md                     ← 本文件（功能矩阵 + 免编译套用教程）
├── AGENTS.md                     ← AI/Agent 协作规则（实时记录进展、危险操作先确认等）
├── PROGRESS.md                   ← 实时进展看板与完整实验时间线
├── ROADMAP.md                    ← 后续待办清单（P1/P2/P3）
├── LICENSE                       ← MIT（自有脚本/文档）；上游组件见 NOTICE
├── NOTICE.md                     ← 上游致谢、许可与合规声明
├── patches/
│   ├── kernel-v97i-to-wip35i-full.diff   ← 完整内核统一补丁（纯源码，~4.97 MiB，357 个文件）
│   └── milestones/                       ← 按阶段归档的历史补丁（K90→wip13→…→wip35）
├── sources/
│   ├── dada-menu-v4/             ← OLED 亮屏图形开机菜单源码（loader.c / dada_menu.inc / efi.h / identity.h / ui_font_private.h / build.sh）
│   ├── redwood-torch-dylib/      ← libredwood_torch.dylib 源码（手电筒 vendor 隔离 + AudioRemix bypass + 麦克风源发布）
│   ├── redwood-audio-plugin/     ← RedwoodAudio HAL 插件源码（听筒/外放/麦克风）
│   └── android-to-ios-ksu/       ← 安卓侧 KernelSU 一键切回 iOS 26 的脚本
├── scripts/
│   ├── mk_boot_b_img.py          ← 由 loader 镜像 + XNUP 载荷构建 96 MiB boot_b（AVB0 + AVBf）
│   ├── pack_wip34i_boot_b.py     ← 由模板镜像 + XNUP 载荷打包并校验 96 MiB boot_b（AVB0 + XNUP 仿真）
│   ├── repack_xnup.py            ← 替换 XNUP 载荷中的 ramdisk 段
│   ├── fix_ramdisk.py / patch_loader.py ← K90 直连栈阶段的 ramdisk/loader 修复脚本
│   ├── install_dsu.py / boot_ios.py     ← DSU 安装与引导辅助（Windows/macOS/Linux）
├── assets/                       ← var.skel 与 CAEnableIOSurfaceCompression 偏好 plist 小体积资产
├── docs/                         ← 01–16 历史阶段文档 + RESUME-ON-NEW-MAC.md（换电脑恢复开发手册）
└── reference/                    ← 上游 README / 解锁规则离线备份
```

> Release 二进制资产不进入 git：`boot_b` 镜像、XNUP 载荷、loader 镜像、安卓 KSU 包在 GitHub Releases（`v0.35i`）中提供，并附 `SHA256SUMS.txt`。

---

## 三、免编译直接套用教程（面向其他小米 15 `dada` 用户）

### 3.1 适用前提（缺一不可）

- 设备为 **Xiaomi 15（`dada`，SM8750）**，**不是** Pro/Ultra 或其他机型；
- Bootloader **已解锁**（`fastboot getvar unlocked` 返回 `unlocked: yes`）；
- 系统为 **HyperOS 3**（已验证：国行 `OS3.0.307.0.WOCCNXM`）；
  - ❌ **切勿升级 HyperOS 4**（安全补丁已封堵解锁链）；
  - ❌ **切勿执行 `fastboot oem lock`**（会清数据并可能变砖）；
- 已自行合法获取 **iOS 26.6.2（23G90，iPhone18,1）** 系统卷，并已完成 **64 GiB DSU** 准备（12 GiB System + 52 GiB Data，即 `ufs_native=1` 的 DSU 尾部 52 GiB 数据区）；
  - 本仓库**不提供** Apple 系统卷 / IPSW / DSU 系统镜像；
- 电脑已安装 `adb` 与 `fastboot`（Android Platform-Tools，只从 Google 官方来源下载）。

> 若你此前只做过 14 GiB 的旧 DSU，请先重建 64 GiB DSU 再继续（见 §3.4）。

### 3.2 方式 A：零风险 RAM 试玩（不刷任何分区，推荐先试）

手机在 Android 且 USB 调试已授权，连接电脑执行：

```bash
adb reboot bootloader
# 下载 Release 资产：dada-usb-k90stack.img（2.1 MiB）与 wip35i-audio-final.bin（88.64 MiB）
fastboot boot dada-usb-k90stack.img
# 等 fastboot getvar product 显示 xnuloader：
fastboot stage wip35i-audio-final.bin
fastboot oem run
```

- 约 60–90 秒后进入 iOS 26 桌面；全程 **不写任何分区**，重启即回 Android。
- 若 `oem stop` 后想重新加载，按 `AGENTS.md` 规则 4 完整冷启动：`fastboot oem stop`（等 `result: returned`）→ `fastboot oem hang` 重启回 Android → `adb reboot bootloader` → `fastboot boot dada-usb-k90stack.img` → 等 `product: xnuloader` → `fastboot stage` → `fastboot oem run`。
- **不要**在 `oem stop` 后直接 `oem run`：屏幕不会刷新，停留在旧画面。

### 3.3 方式 B：免电脑双系统固化 `boot_b`（推荐日常使用）

> ⚠️ 刷写 `boot_b` 前请确认你已备份并接受风险。本流程**只写闲置的 `boot_b`**，不改 `boot_a`、LUN0 GPT、`/data`、DSU 与 LUN5。

手机在 Android 且 USB 调试已授权：

```bash
adb reboot bootloader
fastboot flash boot_b dada-boot-b-ios-wip35i-apfs-24mhz-audio-v4.img
fastboot set_active b
fastboot reboot
```

之后每次开机：

- 冷开机自动唤醒小米 15 OLED 背光并弹出 **`dada-menu-v4` 图形菜单（8 秒倒计时）**；
  - **音量下 / 音量上**：切换选项（选中后倒计时暂停）；
  - **电源键**：确认；
  - 8 秒无操作：默认 `[1] Boot iOS 26`；
  - `[1] Boot iOS 26` / `[2] Reboot to Android (Slot A)` / `[3] USB Fastboot Debug`。
- **回到 Android**：下次开机在菜单里按音量键选 `[2] Reboot to Android (Slot A)` 再按电源键确认（**无需电脑**）；菜单会切换 A/B 槽位 GPT 并重启回原厂 Android。
- **从 Android 切回 iOS 26**（两种方式）：
  1. 在 Android 打开 **KernelSU Manager** → 模块 → 点击「`切换到 iOS 26 (Slot B)`」的运行按钮（执行 `switch_to_ios.sh`，通过官方 `IBootControl.setActiveBootSlot(1)` 切槽并自动重启）；脚本源码在 `sources/android-to-ios-ksu/switch_to_ios.sh`，打包在 Release 资产 `android-to-ios-ksu-os3.0.307.tar.gz`；
  2. 或开机时直接按电源键进入原厂 Fastboot，再按 §3.2 用 `fastboot boot` 临时进 iOS。
- **关于安卓侧 `init_boot_a_ksu_v3.3.2.img`（重要）**：
  - 该镜像**仅匹配国行 `OS3.0.307.0.WOCCNXM`** 的原厂 `init_boot_a`（`init_boot_a_stock.img` 为其原厂备份）；
  - **其他系统版本请勿刷入**！请用 KernelSU Manager 对**你自己本机的 `init_boot_a`** 自行修补后再部署，否则可能无法开机；
  - 完整包（APK + KSU 修补镜像 + 原厂备份 + 脚本）见 Release 资产 `android-to-ios-ksu-os3.0.307.tar.gz`，其 `SHA256SUMS.txt` 随包提供；
  - 若不需要 Android 侧 KSU/一键切回，可跳过此步，仍可通过菜单 `[2]` 从 iOS 回 Android、通过 Fastboot `fastboot boot` 从 Android 进 iOS。

### 3.4 52 GiB 原生 APFS `/private/var` 说明

`wip35i` 载荷的 cmdline 带 `var_fs=apfs rootdev=md0 launchd_unsecure_cache=1 ufs_native=1 ufs_write=1`。启动时 `init` 会：

1. 检查 `/dev/ufs_hfs` 上是否已有有效 APFS 容器（`NXSB`）；
2. 若有：直接挂载并持久复用（**不会重格**）；
3. 若没有（例如旧版 52 GiB **HFSX** 数据区，或全新的 64 GiB DSU 尾部）：
   - 打印 `var_fs=apfs: formatting 52 GiB native APFS container on /dev/rufs_hfs`；
   - 用 ramdisk 内置 `/share/var52g-apfs.simg` 骨架格式化 52 GiB 原生 APFS 并挂载 `/private/var`；
   - 写入一次性标记 `/private/var/.redwood_apfs_clean_v1`，以后每次启动不再重格。

因此：

- **旧 HFSX 52 GiB 用户**：直接使用 `wip35i`（方式 A 或方式 B）首次启动即可自动升级为 52 GiB APFS，**旧 `/private/var` 中的数据（已装 App、照片等）会被清空**，请提前备份需要保留的文件；
- **如果曾装过早期测试版 APFS 容器（缺 `.redwood_apfs_clean_v1` 标记）**：`init` 会自动 `one-shot clean reformat`；这是预期行为；
- **仍在 14 GiB / 非 64 GiB DSU 的用户**：请先用你自己的 iOS 26.6.2（23G90）系统卷生成 64 GiB DSU（12 GiB System + 52 GiB Data）并通过 Android DSU 安装器安装；仓库内 `scripts/install_dsu.py` 提供参考流程（需自行准备 `dsu-system-template-23G90.gz`，不在本仓库分发）；之后再按方式 A / B 首次启动，载荷会自动把 52 GiB 数据区格式化为 APFS；
- 首次格式化后可在 iOS「设置 → 通用 → 关于本机」看到约 52 GiB 可用容量；「设置 → 储存空间」显示的 138 GB 为已知统计重复计数问题（见 `ROADMAP.md`）。

---

## 四、换电脑恢复开发入口

新电脑 / 新环境接手开发时，请按以下顺序阅读：

1. [`AGENTS.md`](AGENTS.md) — 所有 AI/Agent 必须遵守的协作与安全规则（实时写 `PROGRESS.md`、危险操作先确认、只从原始来源下载、冷启动坑）；
2. [`PROGRESS.md`](PROGRESS.md) — 实时进展看板 + 完整实验时间线（失败尝试也记录在案）；
3. [`ROADMAP.md`](ROADMAP.md) — 后续待办清单（P1 / P2 / P3）与各问题现有线索；
4. [`docs/RESUME-ON-NEW-MAC.md`](docs/RESUME-ON-NEW-MAC.md) — **换电脑一站式恢复开发手册**：上游仓库与精确 commit、Xcode/SDK/`mkapfs.py`/`mkpayload.py` 环境、内核补丁应用与重编（`MAKE=/usr/bin/make NO_WIFI=1`）、`libredwood_torch.dylib`/`RedwoodAudio`/`dada-menu-v4` 编译、96 MiB `boot_b` 打包与 AVB0/XNUP 校验、以及把本仓库交给新电脑 AI Agent 的方法。

> 说明：`docs/01`–`docs/16` 为历史阶段记录（按时间顺序），其中早期文档描述的旧基线（HFSX、14 GiB、V97i 载荷等）仅作历史参考；**当前基线以 `README.md` / `PROGRESS.md` / `ROADMAP.md` / `docs/RESUME-ON-NEW-MAC.md` 为准**。

---

## 五、发布资产（GitHub Release `v0.35i`）

| 资产 | 大小 | SHA-256 | 用途 |
|---|---|---|---|
| `dada-boot-b-ios-wip35i-apfs-24mhz-audio-v4.img` | 100,663,296 B（96.0 MiB） | `aef583565f0a1220a1c6b7eb38d90f75604f8798a4d6acb0c2de17f1e051b9a8` | 双系统 `boot_b` 镜像（loader + AVB0 + XNUP 载荷 + AVBf） |
| `wip35i-audio-final.bin` | 92,941,304 B（88.64 MiB） | `ad6ed2fac89a19fdcefbce145fa8ceb03fe86e4d92e034e7698c1f4e0952bc94` | 免刷机 RAM 载荷（XNUP：kernel + ramdisk + cmdline） |
| `dada-usb-k90stack.img` | 2,240,512 B（2.1 MiB） | `bedfffb1a505a9268a4359be2042ccef816db27f55075320e54831c38fa53b01` | USB Fastboot 引导器（xnuloader） |
| `dada-menu-loader-v4.img` | 2,256,896 B（2.15 MiB） | `64f47db8f143196af76228a37be2c6994dcf250d5bf1253efd29f3cb09551ea4` | 亮屏开机菜单独立引导镜像（`dada-menu-v4`） |
| `android-to-ios-ksu-os3.0.307.tar.gz` | — | 见 Release `SHA256SUMS.txt` | 安卓侧 KernelSU 一键切回 iOS 26 包（`init_boot_a_ksu_v3.3.2.img` **仅适用于 `OS3.0.307.0.WOCCNXM`**） |
| `SHA256SUMS.txt` | — | — | 全部资产的 SHA-256 校验清单 |

> 校验方式：`shasum -a 256 -c SHA256SUMS.txt`（macOS/Linux）或 `certutil -hashfile <file> SHA256`（Windows）。

---

## 六、从源码复现（概要）

所有细节、精确 commit 与完整命令见 [`docs/RESUME-ON-NEW-MAC.md`](docs/RESUME-ON-NEW-MAC.md)。要点：

- **内核**：`xnu-dada-v97i`（Apple `xnu-12377.121.6` + `xiaomi15-dada-ios26` 的 V97i 补丁）+ `patches/kernel-v97i-to-wip35i-full.diff` = `wip-dada-k90`（与 wip35i 内核源码逐文件一致，已用 `patch -p1` 实测 357 个文件全部应用且与源树零差异）；
- **内核构建**：`MAKE=/usr/bin/make NO_WIFI=1 XNU26_SRC=… XNU26_DEPS=… bash xnu26/build-macos.sh`，产物 `BUILD/obj/DEVELOPMENT_ARM64_BCM2837/mach.development.bcm2837`（19,740,928 B，SHA-256 `15b9e842…`）；
- **用户态**：`sources/redwood-torch-dylib/`（`libredwood_torch.dylib` 89,104 B `d68c5172…`）、`sources/redwood-audio-plugin/`（`RedwoodAudio` 88,000 B `debb8e4c…`）、`sources/dada-menu-v4/`（`loader-dada-menu.efi` + `dada-menu-loader-v4.img`）；
- **打包**：`mkpayload.py` 生成 XNUP；`scripts/mk_boot_b_img.py` / `scripts/pack_wip34i_boot_b.py` 生成并校验 96 MiB `boot_b`（AVB0 + AVBf + XNUP 仿真）。两个脚本均已实测可**逐字节复现**黄金镜像。

---

## 七、致谢与合规声明

- 本项目建立在以下上游工作之上（详见 [`NOTICE.md`](NOTICE.md)）：
  - `iola1999/hackios-redmi-k90-annibale`、`iola1999/hackios-xnu-kernel`（`k90-port`）、`iola1999/hackios-xnu-userland`（`k90-port`）
  - `1xmxl/xiaomi15-dada-ios26`、`superboyyy/hakios-arm64e-dada` 与 HakiOS / UniXNU / Data A Live / metal2vulkan / Mesa (Turnip) / Mu-Silicium / uefi-dada 等
- 本仓库自有脚本、补丁与文档采用 **MIT**（[`LICENSE`](LICENSE)）；上游代码与补丁保留各自许可（APSL 2.0、BSD、MIT 等）；Apple XNU/iOS 派生部分版权归 Apple Inc. 所有。
- **合规**：
  - 不提供 Apple 系统卷（`system.apfs`/IPSW）、不提供 Apple/Qualcomm/小米专有固件、不提供每机唯一的 LUN5/EFS/射频校准分区；
  - 请仅在你**自有设备**与**合法获取的 iOS 镜像**上使用；因使用本项目造成的设备损坏、数据丢失、保修失效或法律风险由使用者自行承担；
  - 本项目与 Apple、Qualcomm、小米均无关联，未获其授权或认可；
  - 仓库文本已做隐私脱敏（设备序列号、个人目录、SSID、MAC 等已替换为占位符）。
