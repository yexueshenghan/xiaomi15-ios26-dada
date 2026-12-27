# 03 · Windows 执行清单

> 这是给接手 AI 的操作清单。**先读 `02-第三方解锁方案.md` 的停止条件**。任何写分区、清数据、解锁的动作，执行前都要向用户确认。

## 阶段 0：建日志、读设备信息（只读，安全）

在项目文件夹下建 `logs/`，后面所有命令输出都重定向进去。

```powershell
# 在项目文件夹打开 PowerShell
New-Item -ItemType Directory -Force logs | Out-Null
adb devices | Tee-Object logs\01-adb-devices.txt
```

逐条读取并填入下表：

```powershell
adb shell getprop ro.product.device
adb shell getprop ro.product.model
adb shell getprop ro.build.version.release
adb shell getprop ro.build.version.incremental
adb shell getprop ro.build.version.security_patch
adb shell getprop ro.mi.os.version.name
adb shell getprop ro.mi.os.version.incremental
adb shell getprop ro.miui.ui.version.name
adb shell getprop ro.boot.hardware
adb shell getprop ro.boot.hwc
```

进 fastboot 读解锁状态（读完回 Android）：

```powershell
adb reboot bootloader
fastboot getvar product
fastboot getvar unlocked
fastboot reboot
```

### 设备信息表（执行时填写）

| 项 | 值 | 备注 |
|---|---|---|
| 机型/代号 |  | 应为 `dada` |
| 型号 |  | 例如 24129PN74C |
| Android 版本 |  |  |
| HyperOS 完整版本号 |  | 例如 `3.0.307.0.WOCCNXM` |
| 版本后缀 |  | `CNXM`=国行；`MIXM/EUXM/INXM`=国际版 |
| 安全补丁 |  | 例如 `2026-08-01` |
| 存储厂商 |  | AIDA64/DevCheck 看 UFS；重点确认是否 Kioxia |
| 当前 BL 状态 |  | `fastboot getvar unlocked` |
| 电量 |  | 建议 >50% |
| 是否登录小米账号 |  |  |
| 是否开启查找手机 |  |  |
| 数据是否已备份 |  | 用户确认 |

> 存储厂商没有可靠的 `getprop`，用 AIDA64（Android 版）→ 存储/设备信息，或 DevCheck → Hardware；看 UFS 厂商字段。

## 阶段 1：备份与准备（写操作前）

- [ ] 照片/视频/文件：拷到电脑或云盘；
- [ ] 微信：聊天记录迁移到电脑/另一台手机；
- [ ] 通讯录/短信/通话记录：云同步或导出；
- [ ] 记下小米账号密码、锁屏密码（解锁后可能需要）；
- [ ] 确认查找手机状态（按所选教程要求处理）；
- [ ] 电量 >50%，最好插着电；
- [ ] 原装/优质数据线，主板后置 USB 2.0 口；
- [ ] 关闭 Windows 睡眠、手机助手、投屏、VPN/代理；
- [ ] 确认 `adb devices`、`fastboot devices` 正常。

**向用户确认：“解锁会清空全部数据，是否已备份并同意继续？” 得到明确同意后再进阶段 2。**

## 阶段 2：选择路线与工具

1. 用阶段 0 的版本号/补丁，对照 `02` 的“适用条件速查”选择路线 A 或 B。
2. 只从 `05-原始链接.md` 的原始来源获取工具/教程。
3. 打开工具压缩包前先看目录结构和说明文件；确认有作者、版本号、适用机型/系统。
4. 如果工具要求密码：从作者公开渠道获取，不要用来路不明的“解压密码”。
5. 在 `logs/` 里记录：工具名、版本、下载 URL、文件哈希（如有）。

## 阶段 3：执行解锁（按教程，逐步记录）

> 下面只列检查点，具体命令以工具教程为准。**不要跳步、不要自创参数。**

- [ ] 确认工具版本与系统版本匹配；
- [ ] 按教程开启 USB 调试/OEM 解锁；
- [ ] 运行工具，观察每一步输出；
- [ ] 中途不拔线、不锁屏、不睡眠、不重启；
- [ ] 工具提示进 fastboot 时，按提示进入；
- [ ] `fastboot getvar unlocked` 应为 `unlocked: yes`；
- [ ] 按教程还原官方 GPT/abl（如有）；
- [ ] 清数据/恢复出厂（如教程要求）；
- [ ] 首次开机耐心等待 5–15 分钟。

每步把输出追加到 `logs/02-unlock.txt`，例如：

```powershell
fastboot getvar unlocked 2>&1 | Tee-Object -Append logs\02-unlock.txt
```

## 阶段 4：验收

- [ ] `fastboot getvar unlocked` → `unlocked: yes`；
- [ ] 能正常进 Android，触摸/信号/相机/扬声器正常；
- [ ] `adb devices` 能识别；
- [ ] 开发者选项仍可用；
- [ ] 没有反复重启、花屏、基带丢失；
- [ ] 数据已按用户确认的方式备份。

## 阶段 5：交接回 macOS

在 `logs/handoff-back.md` 记录：

1. 解锁前后版本号、Android 版本、安全补丁；
2. 使用的工具名称/版本/来源；
3. `fastboot getvar unlocked` 原始输出；
4. 遇到的报错、跳过/恢复的步骤；
5. 手机当前状态（Android/fastboot 是否正常）；
6. 是否建议在 macOS 阶段前升级/降级/保留分区；
7. 用户确认的风险与备份情况。

然后把用户交回 macOS 阶段（`04-后续macOS阶段.md`）。

## 常见问题

| 现象 | 处理 |
|---|---|
| `adb devices` 显示 `unauthorized` | 手机上点“允许 USB 调试”；重新插线 |
| `fastboot devices` 无设备 | 换 USB 2.0 口/数据线；装小米 USB 驱动；关机后音量下+电源 |
| 工具报“版本不支持” | 停止；对照 `02` 的条件表，换匹配版本或考虑路线 B |
| 写入中途断连 | 不要反复重试；先确认手机状态（fastboot/9008/无反应），按 `02` 的回滚处理 |
| 解锁后无法进系统 | 先尝试 fastboot 恢复官方包；不要 `oem lock` |
| 手机完全无反应 | 停止；找有 9008 经验的维修点 |

## 绝对不要做

- 不要执行 `fastboot oem lock` 或任何“重新上锁”操作；
- 不要用来路不明的“一键解锁/远程解锁”服务；
- 不要在 Kioxia 存储上尝试 EDL/UFS 复位；
- 不要在 HyperOS 4 / 新补丁上硬套旧工具；
- 不要在用户未确认备份前清数据；
- 不要把小米账号密码、锁屏密码写进公开日志。
