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
- 真正具有破坏性的操作（刷写 `boot_a`/`boot_b` 等持久化分区、清 `/data` 数据、重装 DSU）前须先告知用户并得到确认；**纯内存测试载荷冷启动/切换（`fastboot boot` + `stage` + `oem run`，不写任何分区）无需询问用户，直接自主测试并把进展记录到 `PROGRESS.md`，功能测通后再请用户验收**。
- 只从原始来源下载工具，记录 URL 与哈希。

## 规则 4：操作坑（必读）

- `oem stop` 后直接 `oem run` **不会刷新屏幕**（停在旧画面），必须完整冷启动：`oem stop` 等 `result: returned` → `oem hang` 重启回 Android → `adb reboot bootloader` → `fastboot boot dada-usb-k90stack.img` → 等 `product: xnuloader` → `fastboot stage <payload>` → `fastboot oem run`。
- 当前基线可用载荷：**免电脑双系统 52 GiB 原生 APFS + 低功耗/降温 + APFS/Wi-Fi/唤醒硬化 + 巨魔提速/DER 签名 + MiniAMFI/QQ/B 站视频修复黄金基线 (`wip38` / `v0.38`)** `macos-build/dada-boot-b-ios-wip38-apfs-power-metal-v4.img`（已刷入闲置 `boot_b`，当前激活 `slot_b`，96 MiB，SHA-256 `116daf97…`；搭配 88.85 MiB XNUP `backup-wip38-dualboot-apfs-power-metal-v4-20261230/wip38-payload.bin` `cb544a09…` 及 **`dada-menu-v4`** 亮屏图形开机菜单，不动 `boot_a`/LUN0 GPT/`/data`/DSU）：在 `wip37c` 全部低功耗/音频/5G VoLTE 能力之上新增：① K90 APFS 硬化（`4c88e4f6` 等 10 项）+ 修复设置储存空间翻倍显示（还原 12 GiB + 52 GiB 真实容量）+ 开机自动回收 `SaveToFiles` `NSIRD_*` 临时残留；② Wi-Fi 5 层抗断连修复（`control_port_no_encrypt=false` 修复 GTK/PTK Rekey、`redwood_sta_lost` 自动重连、`dadawifi_ltr=1`、暗屏 `10 ms` 轮询、V53 保护 `supplicant/wifid`）+ 长待机唤醒 4 项硬化（`LCK_MTX` SPMI 重试、DSI TPG 超时复位与 `0x11/0x29` 重发、`hakios_dada_cpu_panel_wake()`）——注：长待机唤醒与长时间 Wi-Fi 稳定仍保持长期实测观察；③ 巨魔 1 MiB 流式原地签名 + CoreEntitlements DER slot 7（修复文件 App → LocalSend 分享卡片闪退）+ 同卷 `rename` / 单遍 `fts_open` 提速安装；④ 移植 K90 MiniAMFI（`CS_PLATFORM_BINARY` 区分 + `CS_ENTITLEMENTS_VALIDATED`）+ `CNTKCTL_EL1.PL0VCTEN` 修复 QQ 闪退；⑤ 移植 K90 GPU/Metal/AIR/显示/IOSurface 全套修复（`ce620f80`/`f8bb8363`/`7fcca1fb`/`bf287759` 双份 Metal 驱动、`a8aad6da`/`9b525ef5`/`a4623813`/`58e9c59d` + Mesa `0038`/`0041`–`0049`、`AnnibaleGPU` SMMU 恢复防卡死、`MiniIOMobileFramebuffer` 视频叠加层与 `MiniIOSurface` ABI26 12B 头），修复 B 站闪退、GPU 故障卡死、视频黑屏/绿屏与 `cameracaptured` IFPC 后 SMMU 故障；独立备份见 `backup-wip38-dualboot-apfs-power-metal-v4-20261230/`（前代 `wip37c` 备份见 `backup-wip37c-dualboot-apfs-power-v4-20261229/` `2b50077c…`，前代 `wip35i` 备份见 `backup-wip35i-dualboot-apfs-24mhz-audio-v4-20261227/` `aef58356…`，前代 `wip34i`/`wip31`/`wip27`/`wip25` 均完好保留）；旧实验变体已归档至 `macos-build/archive/`，勿再用。
- 详细进度、截图、未试方案见 `docs/08-当前进度-问题-方案-实验记录.md`。

## 规则 5：重大里程碑同步 GitHub（发布前必须先询问用户）

- 本项目已同步备份至 GitHub（仓库 `yexueshenghan/xiaomi15-ios26-dada`，本地镜像仓库目录 `github-repo/`），用于跨电脑恢复开发与供其他小米 15（`dada`）用户免编译直接套用。
- 每次取得**重大突破**并在手机真机应用、经用户验收后，须主动提醒并**先询问用户是否要同步推送并发布 GitHub Release**；**得到用户明确确认后**再执行 `git push` 与 `gh release create`。
- 上传前必须做脱敏与合规审查：严禁上传个人隐私（Wi-Fi 密码、设备序列号、IMEI/IMSI/手机号、Apple ID）、严禁上传苹果 11 GiB 系统卷 `system.apfs`/IPSW 及每机唯一的 LUN5/EFS/射频校准分区；大体积二进制产物（`boot_b` 镜像、XNUP 载荷、loader）统一放 GitHub Releases 并附 `SHA256SUMS.txt`，不进 git 历史。

## 规则 6：优先关注并参考红米 K90 等同行/上游项目最新动态

- 在设计或实施任何子系统修复前，须主动检查隔壁红米 K90（`iola1999/hackios-redmi-k90-annibale`、`iola1999/hackios-xnu-kernel` `k90-port`、`iola1999/hackios-xnu-userland` `k90-port`）及 `superboyyy/hakios-arm64e-dada` 等相关项目的最新提交、RCA 分析文档与开源实现，优先复用已验证思路。
- 移植前必须核实小米 15（`dada`）与参考机型的驱动/固件/硬件差异，严禁盲目照搬覆盖已验收基线。
