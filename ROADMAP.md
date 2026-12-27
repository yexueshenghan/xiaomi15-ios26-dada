# ROADMAP — 小米 15（dada）iOS 26.6.2 后续待办清单

> 当前基线：**`v0.35i`（2026-12-27）** — 免电脑双系统 `boot_b` 黄金基线
> `dada-boot-b-ios-wip35i-apfs-24mhz-audio-v4.img`（96 MiB，SHA-256 `aef58356…`）
> 配套载荷 `wip35i-audio-final.bin`（92,941,304 B，SHA-256 `ad6ed2fa…`）
>
> **红线（任何改动都不得回退）**：已验收的 52 GiB 原生 APFS 持久 `/private/var`、巨魔 UI 直装、
> OLED 亮屏菜单双系统、24 MHz 音频时基（外放/听筒/通话麦 0 欠载）、双实体 SIM 5G SA/NSA +
> Skywalk 上网 + VoLTE/VoNR、Wi-Fi 开机自动重连、蓝牙、PM8550 手电筒与 45°C 温控、GPU 120 Hz、
> 充电稳态。每次实验都生成新变体并在 `PROGRESS.md` 记录，不得覆盖黄金基线。

---

## P1 — 重点待办（用户优先）

### 1. 王者荣耀画面渲染异常（音频已修好）
- **现状**：游戏音频在 `wip35c` 24 MHz 时基 + `wip35a` RedwoodAudio 后已无爆音/欠载；但游戏画面渲染异常（具体现象待确认）。
- **先决条件（重要）**：**开始修复前先由用户录制并上传渲染异常录屏**（或明确描述：黑块/花屏/贴图错乱/帧率/UI 错位），避免盲改。
- **调查入口**：
  - 日志（冷启动后 `fastboot oem log` / `get_staged`）中 `adreno8` / `AnnibaleGPU` / `annibalemetal` / `Metal` 相关行；
  - 与 `wip35i` 基线对比是否与 24 MHz 时基、`fb_hz`、`gpu_recover=1`、`CAEnableIOSurfaceCompression=false` 相关；
  - 怀疑方向：GL/Vulkan 纹理格式（BGRA/&BGA/YUV）、surface 压缩、HDR/色调映射、MSAA/深度、GPU 页错恢复路径。

### 2. 系统占用、发热与耗电优化（不影响性能前提下优化续航）
- **目标**：清理空转/崩溃循环的后台守护进程（已知 `UARPUpdaterServiceUSBPD`、`mobileassetd` 等），降低待机/亮屏功耗与发热，**不得牺牲**当前已验收的 GUI/音频/5G/VoLTE/Wi-Fi/双系统体验。
- **调查入口**：
  - 隔夜长待机日志中 Jetsam 杀进程 / crash-loop 记录；
  - 可能长期占 CPU 的进程：`annibalemetal`/`backboardd`、`cameracaptured`、音频/网络守护进程；
  - `dcpu: governor`、温度与频率遥测（`logs/` 中已有 10h 烤机先例）；
  - 候选手段：ramdisk `LaunchDaemons` 裁剪/按需启动、`ProcessType`/节流键、禁用无硬件支撑的守护进程、修复其崩溃原因而非简单杀掉。

### 3. 锁屏密码与屏下指纹（Touch ID / BiometricKit）【新增 2026-12-27】
- **现状**：目前无法设置锁屏密码（Keybag/SEP 链路未打通），也无屏下指纹解锁。
- **参考**：红米 K90（同一 SM8750 / iOS 26 移植线）的 iOS 屏下指纹进展。
- **建议路线**：
  1. 先查清“无法设置锁屏密码”的阻断点：`Keybag`/`AppleKeyStore`/`MiniAppleKeyStore`、SEP/SEPManager 模拟、`passcode` 设置流程依赖；
  2. 打通本地 Keybag 与锁屏密码设置/校验（与 `data-protection`、文件保护协同，注意不要破坏现有 APFS 持久化与已装 App）；
  3. 再适配小米 15 屏下指纹传感器（`S3910` 触摸之外的 FOD 传感器、`BiometricKit`/`BiometricKitUI`、`Pearl`/`Mesa` 管线），实现录入与解锁；
  4. 每一步必须验证：重启后 APFS 数据、巨魔已装 App、Wi-Fi 自动重连、双系统菜单不受影响。

### 4. 隔空投送（AirDrop / AWDL）修复【新增 2026-12-27】
- **现状**：未开发；内核侧已有 `annibale_awdl_services.h`、`awdl` 相关代码线索。
- **方向**：AWDL 接口创建与信道调度、`apple80211`/`awdl0` 驱动接口、`sharingd`/`WiFiCloudSyncEngine`、蓝牙 BLE 发现配合；
  先确认 Wi-Fi 驱动（ath12k 主线 + supplicant）能否承载 AWDL 时序与多信道切换。

### 5. Apple ID 登录与 App Store 修复【新增 2026-12-27】
- **现状**：Apple ID 登录不可用，App Store 无法正常使用。
- **根因线索**：无真实 Secure Enclave / FairPlay、设备身份与 `MobileGestalt`/`identityservicesd` 链路、`akd`/`appleaccountd` 依赖。
- **方向**：梳理 `appleaccountd`/`identityservicesd`/`akd`/`itunesstored` 日志与阻塞点；评估本地身份/钥匙串与网络认证链路；明确哪些能力受限于无 SEP，给出可接受的最大可用范围（至少 App Store 浏览/免费应用下载需单独评估合规与可行性）。

---

## P2 — 功能完善

### 6. 语音备忘录录后静音
- **现状**：`wip35f` 下录音能持续 8.6 s（`/dev/redwood-mic` 8.42 s、peak 1239、`0 frames skipped`），但保存的录音回放为纯 0；`wip35h` 删 3 个能力键后在建会话前即被拒退秒断。
- **已有线索**：
  - `wip35f` 8.6 s `.qta` 文件实为 **21 KB 四轨**（2×`soun` + 2×`meta`），路径为 `SavedRecordingService` → `AVCaptureSession`（纯音频）→ `cameracaptured` → `BWAudioSourceNode`；
  - `wip35diag` 无签名 CLI `record_test` 被 `tccd` 判 `recordPermission=deny`（**TCC 权限链路**需用已签名 App 或正确集成的 TCC 授权验证）；
  - **AudioMix / AudioRemix** 链路：`wip35f` 已绕过 `AudioRemixSessionManager` 的 libdispatch 重入 SIGTRAP，但写入 `.qta` 的 PCM 仍为 0 —— 下一步核对 `BWAudioSourceNode` 采样数据进入 AudioMix 后的格式/时序/声道映射；
  - 注意 `wip35g/h` 的 PCM 峰值遥测与 `codec ssrc` 日志已证明采集侧有数据，问题更可能在 **写入/混音/编码保存** 一侧。
- **参考文件**：`patches/milestones/20261227-wip35i-24mhz-audio/wip35d..f-voicememo.diff`、`sources/redwood-torch-dylib/redwood_torch_dylib.c`。

### 7. 其余已知小问题
- **「存储到文件」（SaveToFiles 扩展）**：被 `launchd` 以 `OS_REASON_LIBXPC (7) code 0x3` 强杀并触发短暂卡顿（LocalSend 接收的文件本身已存在「我的 iPhone → LocalSend」）。
- **备忘录分享空白页**：分享面板白屏/空白页（与 UIActivity/SharingUIService 相关，K90 上游也报告过 12 s 转场停顿，可先走巨魔 `+`→`Install IPA File` 避开）。
- **设置 → 储存空间容量显示 138 GB**：重复计数/统计异常。
- **偶发副卡 MPSS 稳定性**：冷启偶发 MPSS ready timeout、副卡偶发 `ready=0x1`（带 `bb=1 bb_efs=1 bb_ipa=1` 时需复核双卡 5G/VoLTE）。
- **控制中心剩余 2 个图标**：控制中心仍有 2 个图标未恢复正常显示。

### 8. 相机启动与 APFS 截屏保存验证
- **相机**：已有 dada 传感器信息线索（DTBO / `logs/dada-camera-blobs/dada-camera-dtbo.txt` 等），当前 `sharedCaptureDeviceVendor` 在非 FigFlashlight 调用方返回 nil（无相机）；需补 ISP/相机管线与 FigCaptureSource 发布。
- **截屏**：此前确认 `ScreenshotServicesService` 启动正常、问题在 `CARenderServer`/`SSScreenCapturer` 捕获或保存链路；需在 52 GiB 原生 APFS `/private/var` 上复核截屏是否已落盘（照片 App 可见）并修复剩余环节。

---

## P3 — 扩展项

- **GPS（`gpsd`）**：当前 cmdline 中 `exec_deny` 明确屏蔽了 `gpsd`；如需启用需补 GNSS 驱动与 `CoreLocation` 链路。
- **传感器**：加速度计/陀螺仪/距离/环境光等传感器接入（`annibale_sensors.h` 已有骨架线索）。
- **个人热点**：蜂窝数据共享（需要 Wi-Fi AP/桥接/NAT 与 `CommCenter`/`MobileHotspot` 配合）。
- **无 Root `vendor_boot_a` Recovery 切槽方案**：在不动 `boot_a`/KernelSU 的前提下，通过 `vendor_boot_a` 或一次性引导镜像提供“切回 iOS 26”入口，降低对安卓侧 Root 的依赖。
- 其他：息屏显示/常亮、120 Hz 稳定性回归、长时间烤机与温控阈值调优。

---

## 工作方式约定

1. 每个任务开始前在 `PROGRESS.md` 顶部“最新状态”和时间线各记一条；
2. 新变体一律使用新文件名（`wipXX-*`），放到 `scratch/` 或 `backup-wipXX-*`，**不要覆盖** `backup-wip35i-*` 黄金基线；
3. 涉及刷写 `boot_a`/`boot_b`/分区/清数据前先征得用户明确同意；不执行 `fastboot oem lock`，不升级 HyperOS 4；
4. 修复一个里程碑后：真机冷启验证（`oem stop` → `oem hang` → Android → `adb reboot bootloader` → `fastboot boot dada-usb-k90stack.img` → `product: xnuloader` → `stage` → `oem run`）→ 归档备份 → 更新 `PROGRESS.md`/`README.md`。
