# AGENTS.md — 所有接手本项目的 AI/Agent 必须遵守

## 规则 1（最高优先级）：实时记录进展

**任何 agent 在执行过程中必须实时把进展写入 `PROGRESS.md`（项目根目录），不要等结束才写，也不要只在对话里说。**

- 每个有意义的步骤/命令/实验**完成后立即**（以及涉及风险操作时在开始前）更新 `PROGRESS.md`。
- 每条记录必须包含：时间（YYYY-MM-DD HH:MM）、谁/哪台机器、做了什么、结果（成功/失败/部分）、关键证据（日志/截图/文件路径）、下一步。
- **失败的尝试也必须记录**（改了什么参数、现象、日志结论），避免下一个 agent 重复踩坑。
- 每次记录追加在 `PROGRESS.md` 顶部“最新状态”区，并在下方“时间线”末尾追加一条；保持“最新状态”一节始终反映当前手机/文件/系统的真实状态。
- 详细说明书仍写在 `docs/`（如 `docs/08-当前进度-问题-方案-实验记录.md`），`PROGRESS.md` 是轻量的实时看板，二者保持一致。

## 规则 2：先读再动

接手时按顺序读：`README.md` → `PROGRESS.md` → `docs/08-当前进度-问题-方案-实验记录.md` → `logs/handoff-back.md`，确认手机当前状态（BL 已解锁、OS3.0.307、DSU 64 GiB、当前跑的是哪个载荷）后再操作。

## 规则 3：危险操作先确认

- 不执行 `fastboot oem lock`；不升级 HyperOS 4。
- 写分区/清数据/重装 DSU/切换载荷前先告知用户并得到确认；记录到 `PROGRESS.md`。
- 只从原始来源下载工具，记录 URL 与哈希。

## 规则 4：操作坑（必读）

- `oem stop` 后直接 `oem run` **不会刷新屏幕**（停在旧画面），必须完整冷启动：`oem stop` 等 `result: returned` → `oem hang` 重启回 Android → `adb reboot bootloader` → `fastboot boot dada-usb-k90stack.img` → 等 `product: xnuloader` → `fastboot stage <payload>` → `fastboot oem run`。
- 当前基线可用载荷：**免电脑双系统 52 GiB 原生 APFS + 24 MHz 音频时基/全外放/听筒/通话麦 + 巨魔 UI 直装 + OLED 调光 + 5G VoLTE + 亮屏菜单黄金基线** `macos-build/dada-boot-b-ios-wip35i-apfs-24mhz-audio-v4.img`（已刷入闲置 `boot_b`，当前激活 `slot_b`，96 MiB，SHA-256 `aef58356…`；搭配 88.64 MiB XNUP `backup-wip35i-dualboot-apfs-24mhz-audio-v4-20261227/wip35i-audio-final.bin` `ad6ed2fa…` 及 **`dada-menu-v4`** 亮屏图形开机菜单，不动 `boot_a`/LUN0 GPT/`/data`/DSU）：冷开机自动唤醒小米 15 OLED 背光（EL1 页表映射 GCC/MDSS/DSI0/DISPCC + `DCS 0x51=800`）并弹出 8 秒可见菜单，支持音量键选单与 `[2]` 免电脑一键切回原厂 Android（安卓侧 `init_boot_a` 已部署 KernelSU v3.3.2 + `切换到 iOS 26 (Slot B)` 一键切回），完整集成 **24 MHz Mach 时基（`ANNIBALE_ARM64E_USERLAND=1` + `bitbang_wait` 时基修正，外放/听筒/王者荣耀游戏音频 0 欠载无爆音）+ 通话听筒/外放切换（`OBJECT_RECEIVER` + `GPIO67` + `0x42` 10 dB / 双功放 14 dB + CS35L43 HPF/ZC + `redwood_guard`）+ 通话麦克风（`gain=6, vol=6` 防削波、`0 frames skipped`）+ `com.apple.airplayd.plist` 与 K90 FeatureFlags 解析（571 LaunchDaemons + 32 LaunchAngels + 733 AppExtensions，消除通话“更多”卡死与 `audiomxd` 崩溃）+ `libredwood_torch.dylib` 麦克风源发布与 AudioRemix 防崩绕过（手电筒与防崩共存；语音备忘录录后静音留作后续项）+ 52 GiB 原生可写持久 APFS `/private/var`（`var_fs=apfs`）+「文件→我的 iPhone」与 LocalSend 传包闭环 + TrollStore UI 真机直装 IPA + 小米 15 OLED 原生控制中心/设置亮度调节 + `publishWifiAddress`/`publishDefaultsNode` + 双实体 SIM 5G SA/NSA + Skywalk `pdp_ip0..3` 高速 5G 上网 + VoLTE/VoNR IMS + 只读 QTEE/CPFM (`qteels_v01`，RPMB/persist/LUN5 严格零写入)** + `bbfw_extract`/`cc_patch` + GPU 120 Hz + Wi-Fi 开机自动重连（含 `org.unixnu.wifi.supplicant`）+ 蓝牙 + 小米 MCA 充电稳态 + PM8550 手电筒与 45°C 温控保护；独立备份见 `backup-wip35i-dualboot-apfs-24mhz-audio-v4-20261227/`（前代 `wip34i` 备份见 `backup-wip34i-dualboot-apfs-5g-volte-v4-20261225/`，前代 HFSX `wip31` 备份见 `backup-wip31-dualboot-5g-volte-v4-20261224/`，`wip27` 备份见 `backup-wip27-dualboot-5g-qtee-20261224/`，`wip25` 备份见 `backup-dualboot-wip25-20261224/`）；旧实验变体已归档至 `macos-build/archive/`，勿再用。
- 详细进度、截图、未试方案见 `docs/08-当前进度-问题-方案-实验记录.md`。

## 规则 5：重大里程碑同步 GitHub（发布前必须先询问用户）

- 本项目已同步备份至 GitHub（仓库 `yexueshenghan/xiaomi15-ios26-dada`，本地镜像仓库目录 `github-repo/`），用于跨电脑恢复开发与供其他小米 15（`dada`）用户免编译直接套用。
- 每次取得**重大突破**并在手机真机应用、经用户验收后，须主动提醒并**先询问用户是否要同步推送并发布 GitHub Release**；**得到用户明确确认后**再执行 `git push` 与 `gh release create`。
- 上传前必须做脱敏与合规审查：严禁上传个人隐私（Wi-Fi 密码、设备序列号、IMEI/IMSI/手机号、Apple ID）、严禁上传苹果 11 GiB 系统卷 `system.apfs`/IPSW 及每机唯一的 LUN5/EFS/射频校准分区；大体积二进制产物（`boot_b` 镜像、XNUP 载荷、loader）统一放 GitHub Releases 并附 `SHA256SUMS.txt`，不进 git 历史。
