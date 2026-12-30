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
- 当前基线可用载荷：**免电脑双系统 52 GiB 原生 APFS + SM8750 Iris 硬件视频解码 + WebKit.GPU Metal SPI + RPMh/DPU 翻页防卡死黄金基线 (`wip39` / `v0.39`)** `macos-build/dada-boot-b-ios-wip39-iris-metal-v4.img`（已刷入闲置 `boot_b`，当前激活 `slot_b`，96 MiB，SHA-256 `b8600f16…`；搭配 91.38 MiB XNUP `backup-wip39-dualboot-iris-metal-v4-20261230/wip39-payload.bin` `b5e7b086…` 及 **`dada-menu-v4`** 亮屏图形开机菜单，不动 `boot_a`/LUN0 GPT/`/data`/DSU）：在 `wip38` 全部能力（52 GiB 原生 APFS 硬化与真实容量、0.836 W 熄屏低功耗无损峰值性能、24 MHz 音频、双卡 5G VoLTE、巨魔流式签名/DER/快速安装、QQ/B 站渲染修复、Wi-Fi 5 层抗断连与长待机唤醒 4 项硬化——后两项仍保持长期实测观察）之上新增：① **SM8750 Iris VPU v3.5 硬件视频解码**（`annibale_iris` + `annibale_apps_smmu` + `libannibale-vt.dylib` + 小米 15 原厂 `/odm/firmware/vpu35_4v.mbn`，实测 79+ 路硬解会话、空闲 PAS 9 自动下电与再唤醒零绿屏）；② **Metal 驱动 `setOwnerWithIdentity:` 补齐**（双份 Metal 驱动 `uuid=7e081f43…`，消除 `com.apple.WebKit.GPU` 在 `libANGLE-shared.dylib` 25+ 次 `NSException` 崩环与卡死）；③ **小米 15 RPMh 多媒体电源轨保底 + `MiniIOMobileFramebuffer` 翻页防死锁**（`annibale_rpmh.c`/`annibale_iris_opp.inc` 保护 `mmcx`/`mxc >= NOM` 与 `MM1` 常开、不碰 `MC0`/`SH0`/`ACV`/`SH1`，根治 Iris 闲置下电抽掉 DPU 12.0 供电导致的旋转/切屏画面定格；`MiniFramebufferFlip.inc`/`MiniIOMobileFramebuffer.cpp` 补齐 `fb_dim=0` 下 LM flush 踢醒与 4 次失败实时回退防 `backboardd` 死锁）；独立备份见 `backup-wip39-dualboot-iris-metal-v4-20261230/`（前代 `wip38` 备份见 `backup-wip38-dualboot-apfs-power-metal-v4-20261230/` `116daf97…`，`wip37c` 见 `backup-wip37c-dualboot-apfs-power-v4-20261229/` `2b50077c…`，`wip35i` 见 `backup-wip35i-dualboot-apfs-24mhz-audio-v4-20261227/` `aef58356…`，`wip34i`/`wip31`/`wip27`/`wip25` 均完好保留）；旧实验变体已归档至 `macos-build/archive/`，勿再用。
- 详细进度、截图、未试方案见 `docs/08-当前进度-问题-方案-实验记录.md`。

## 规则 5：重大里程碑同步 GitHub（发布前必须先询问用户）

- 本项目已同步备份至 GitHub（仓库 `yexueshenghan/xiaomi15-ios26-dada`，本地镜像仓库目录 `github-repo/`），用于跨电脑恢复开发与供其他小米 15（`dada`）用户免编译直接套用。
- 每次取得**重大突破**并在手机真机应用、经用户验收后，须主动提醒并**先询问用户是否要同步推送并发布 GitHub Release**；**得到用户明确确认后**再执行 `git push` 与 `gh release create`。
- 上传前必须做脱敏与合规审查：严禁上传个人隐私（Wi-Fi 密码、设备序列号、IMEI/IMSI/手机号、Apple ID）、严禁上传苹果 11 GiB 系统卷 `system.apfs`/IPSW 及每机唯一的 LUN5/EFS/射频校准分区；大体积二进制产物（`boot_b` 镜像、XNUP 载荷、loader）统一放 GitHub Releases 并附 `SHA256SUMS.txt`，不进 git 历史。

## 规则 6：优先关注并参考红米 K90 等同行/上游项目最新动态

- 在设计或实施任何子系统修复前，须主动检查隔壁红米 K90（`iola1999/hackios-redmi-k90-annibale`、`iola1999/hackios-xnu-kernel` `k90-port`、`iola1999/hackios-xnu-userland` `k90-port`）及 `superboyyy/hakios-arm64e-dada` 等相关项目的最新提交、RCA 分析文档与开源实现，优先复用已验证思路。
- 移植前必须核实小米 15（`dada`）与参考机型的驱动/固件/硬件差异，严禁盲目照搬覆盖已验收基线。
