# ROADMAP — 小米 15（dada）iOS 26.6.2 后续待办清单

> 当前基线：**`v0.39`（2026-12-30）** — 免电脑双系统 `boot_b` 黄金基线
> `dada-boot-b-ios-wip39-iris-metal-v4.img`（96 MiB，SHA-256 `b8600f16…`）
> 配套载荷 `wip39-payload.bin`（95,823,720 B，SHA-256 `b5e7b086…`）
>
> **红线（任何改动都不得回退）**：已验收的 SM8750 Iris 硬件视频解码（79+ 会话、空闲 PAS 9 下电与再唤醒零绿屏、RPMh 显示供电保底 + 翻页防死锁）、`WebKit.GPU` Metal `setOwnerWithIdentity:`、52 GiB 原生 APFS 持久 `/private/var`（含 K90 APFS 硬化与真实容量显示）、巨魔 UI 快速直装 & DER 签名（LocalSend 分享卡片正常）、QQ/B 站正常进入与视频播放/全屏旋转、GPU 故障自愈不卡死、0.836 W 熄屏低功耗 & 峰值性能无损、OLED 亮屏菜单双系统、24 MHz 音频时基（外放/听筒/通话麦 0 欠载）、双实体 SIM 5G SA/NSA + Skywalk 上网 + VoLTE/VoNR、Wi-Fi 开机自动重连与 5 层抗断连硬化、蓝牙、PM8550 手电筒与 45°C 温控、GPU 120 Hz、充电稳态。每次实验都生成新变体并在 `PROGRESS.md` 记录，不得覆盖黄金基线。

---

## 已在 `v0.39` 完成的重点项

- ✅ **SM8750 Iris 硬件视频解码（`annibale_iris` + `libannibale-vt.dylib` + `vpu35_4v.mbn`）**：移植 K90 `annibale_iris*`、`annibale_apps_smmu`、`annibale_rpmh` 与 `libannibale-vt.dylib`，对接小米 15 原厂 `/odm/firmware/vpu35_4v.mbn`，真机实测连续 79+ 路硬解会话、空闲 3 s 自动 PAS 9 下电与再唤醒，彻底解决 B 站重启后偶发绿屏并降低视频播放功耗。
- ✅ **Metal 驱动 `setOwnerWithIdentity:` SPI 修复（`wip39c`）**：在 `AnnibaleMetalBuffer`/`AnnibaleMetalTexture`/`AnnibaleMetalHeap`（双份驱动）补齐 `setOwnerWithIdentity:`，彻底消除 `com.apple.WebKit.GPU` 在 `libANGLE-shared.dylib` 25+ 次 `NSException` 崩环与开屏卡死。
- ✅ **小米 15 RPMh 多媒体电源轨保底 + `MiniIOMobileFramebuffer` 翻页防死锁（`wip39d`）**：根治 Iris 下电时误关小米 15 DPU 12.0 共用 `mmcx`/`mxc`/`MM1` 电源轨导致的旋转/切屏画面定格，并修复 `MiniIOMobileFramebuffer::show()` 在 `fb_queue=1` 下的无限循环死锁与 `fb_dim=0` 缺失 LM flush 踢醒问题。

## 已在 `v0.38` 完成的重点项

- ✅ **熄屏能耗/发热/占用优化（`wip37c`）**：假熄屏修复 + `fb_dcs_sleep=1`、G30 GMU `force_off` + `adreno8_ifpc=1` + HFI30 row0 带宽归零、Prime 大核熄屏停车（`0%/0%`）、V53 Jetsam 消除 `cameracaptured`/`assetsd` 崩环、精简 12 个冗余后台、暗屏 32 Hz 触控，熄屏净功耗 `~3.0 W → 0.836 W`（-72%），峰值性能无损。
- ✅ **巨魔大包安装 Error 176/175 + 安装提速 + LocalSend 分享卡片 + 设置 138 GB 翻倍显示修复（`wip38`–`wip38k`）**：K90 APFS 硬化 + 流式 1 MiB 原地签名 + CoreEntitlements DER slot 7 + 同卷 `rename` / 单遍 `fts_open` + 开机自动清理 `SaveToFiles` `NSIRD_*` 临时残留（已自动回收 27.88 GB）+ 修复容量翻倍统计。
- ✅ **QQ 与 B 站闪退 / GPU 故障卡死 / 视频渲染黑屏与绿屏（`wip38k`–`wip38s`）**：K90 MiniAMFI + `CNTKCTL_EL1.PL0VCTEN`；双份 Metal 驱动（`ce620f80`/`f8bb8363`/`7fcca1fb`/`bf287759`）+ Mesa AIR（`a8aad6da`/`9b525ef5`/`a4623813`/`58e9c59d` + `0038`/`0041`–`0049`）+ `AnnibaleGPU` SMMU 恢复防卡死 + `MiniIOMobileFramebuffer` 视频叠加层 + `MiniIOSurface` ABI26 12B 头。

---

## P0 — 持续实测观察

- **长时间待机唤醒与长时间 Wi-Fi 不断连**：`v0.38`/`v0.39` 已合入 5 层 Wi-Fi 修复（含 `control_port_no_encrypt=false` GTK/PTK Rekey 修复 + `redwood_sta_lost` 自动重连 + `dadawifi_ltr=1` + V53 保护）与 4 项长待机唤醒硬化，仍需更长时间日常使用持续观察验证。

---

## P1 — 重点待办（下一阶段候选）

### 1. Apple ID / App Store 与 Rootless 生态评估（参考 K90 `AuthCompat` / Rootless + ElleKit）
- **现状**：无真实 Secure Enclave / FairPlay，原生 App Store 登录受限；红米 K90 `v0.3.13` 新增了 Rootless + ElleKit + iAuth `AuthCompat` 方案，待评估在小米 15 上的兼容性与可行范围。

### 2. 锁屏密码与屏下指纹（Touch ID / BiometricKit）
- **现状**：目前无法设置锁屏密码（Keybag/SEP 链路未打通），也无屏下指纹解锁；参考红米 K90 的 S23 Keybag + Touch ID/ACM 进展。

### 3. 王者荣耀画面渲染复测与剩余修复
- **现状**：音频已修好；`v0.38`/`v0.39` 合入了 Mesa `0038`/`0041`–`0049`、G37 `rwa_buffer_copy_to_texture`、Metal `f8bb8363`/`7fcca1fb`/`setOwnerWithIdentity:` 等大量渲染与同步修复，待实机复测确认当前渲染状态（如需继续修，请先提供录屏）。

### 4. 整机 SS3 深睡优化（向 K90 0.29 W 靠拢）
- **现状**：`v0.38`/`v0.39` 熄屏稳态净功耗已降至 `0.836 W`（-72%）；进一步压低需引入整机时钟/电源域协同深睡栈。

---

## P2 — 功能完善

### 5. 语音备忘录录后静音
- **现状**：`wip35f` 下录音能持续 8.6 s（`/dev/redwood-mic` 8.42 s、peak 1239、`0 frames skipped`），但保存的录音回放为纯 0；`wip35h` 删 3 个能力键后在建会话前即被拒退秒断。
- **已有线索**：
  - `wip35f` 8.6 s `.qta` 文件实为 **21 KB 四轨**（2×`soun` + 2×`meta`），路径为 `SavedRecordingService` → `AVCaptureSession`（纯音频）→ `cameracaptured` → `BWAudioSourceNode`；
  - `wip35diag` 无签名 CLI `record_test` 被 `tccd` 判 `recordPermission=deny`（**TCC 权限链路**需用已签名 App 或正确集成的 TCC 授权验证）；
  - **AudioMix / AudioRemix** 链路：`wip35f` 已绕过 `AudioRemixSessionManager` 的 libdispatch 重入 SIGTRAP，但写入 `.qta` 的 PCM 仍为 0 —— 下一步核对 `BWAudioSourceNode` 采样数据进入 AudioMix 后的格式/时序/声道映射；
  - 注意 `wip35g/h` 的 PCM 峰值遥测与 `codec ssrc` 日志已证明采集侧有数据，问题更可能在 **写入/混音/编码保存** 一侧。
- **参考文件**：`patches/milestones/20261227-wip35i-24mhz-audio/wip35d..f-voicememo.diff`、`sources/redwood-torch-dylib/redwood_torch_dylib.c`。

### 6. 其余已知小问题
- **「存储到文件」（SaveToFiles 扩展）**：被 `launchd` 以 `OS_REASON_LIBXPC (7) code 0x3` 强杀并触发短暂卡顿（LocalSend 接收的文件本身已存在「我的 iPhone → LocalSend」；`v0.38` 起开机自动清理残留 `NSIRD_*` 临时目录）。
- **备忘录分享空白页**：分享面板白屏/空白页（与 UIActivity/SharingUIService 相关，K90 上游也报告过 12 s 转场停顿，可先走巨魔 `+`→`Install IPA File` 避开）。
- **后台 `cameracaptured` 偶发 Jetsam 内存超限**：高负载下后台偶发 `JETSAM_REASON_MEMORY_PERPROCESSLIMIT (0x7)`（不影响前台使用，后续可调优）。
- **偶发副卡 MPSS 稳定性**：冷启偶发 MPSS ready timeout、副卡偶发 `ready=0x1`（带 `bb=1 bb_efs=1 bb_ipa=1` 时需复核双卡 5G/VoLTE）。
- **控制中心剩余 2 个图标**：控制中心仍有 2 个图标未恢复正常显示。

### 7. 相机启动与 APFS 截屏保存验证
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
2. 新变体一律使用新文件名（`wipXX-*`），放到 `scratch/` 或 `backup-wipXX-*`，**不要覆盖** `backup-wip39-*` 黄金基线；
3. 涉及刷写 `boot_a`/`boot_b`/分区/清数据前先征得用户明确同意；不执行 `fastboot oem lock`，不升级 HyperOS 4；
4. 修复一个里程碑后：真机冷启验证（`oem stop` → `oem hang` → Android → `adb reboot bootloader` → `fastboot boot dada-usb-k90stack.img` → `product: xnuloader` → `stage` → `oem run`）→ 归档备份 → 更新 `PROGRESS.md`/`README.md`。
