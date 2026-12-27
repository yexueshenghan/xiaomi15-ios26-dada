# 2026 年小米解锁规则摘录（离线参考）

> 以下为 2026-12-09 从公开页面摘录/转述的要点，不是逐字全文。执行前请打开原始链接复核。
> 来源见每条末尾。

## 1. 国行（CN）官方通道

- 国行小米社区 App 内的 Bootloader 解锁申请/答题入口在 **2026 年初被移除**。
- 此前条件：社区等级 5 段、身份证实名、只能用要解锁的那台设备答题、一年限一台、7 天内不能重复答题。
- 即使满足，通过率也极低；新账号已无入口。
- 来源：
  - https://global.v2ex.co/t/1183024
  - https://linux.do/t/topic/1544231/19
  - https://miuipolska.pl/xiaomi-konczy-z-odblokowaniem-bootloadera-w-chinskich-modelach-ostatecznie/
  - https://xiaomifirmware.com/guides-and-tips/unlock-bootloader-xiaomi-hyperos/

## 2. 国际版（Global）官方通道

- 小米社区国际版 App，地区选 Global；账号活跃 >30 天。
- `Me` → `Unlock bootloader`；北京时间 0 点抢当天名额（数量说法不一，约几十到几百）。
- 通过后：开发者选项 → OEM 解锁 + 设备解锁状态 → 添加账号和设备（插 SIM、开移动数据、关 Wi-Fi）。
- 等待 72 小时（部分 168 小时），再用 Mi Unlock Tool（Windows）解锁。
- 限额：2025 年起一年 1 台（早期 3 台/年）。
- 来源：
  - https://github.com/zenfyrdev/bootloader-unlock-wall-of-shame/blob/main/brands/xiaomi/README.md
  - https://new.c.mi.com/global/post/101245
  - https://xiaomifirmware.com/guides-and-tips/unlock-bootloader-xiaomi-hyperos/

## 3. 第三方 8 Elite 漏洞链

- 链路：高通 fastboot 参数注入 → `androidboot.selinux=permissive` + `miui.mqsas` 提权 → 写 `efisp` / 工程 `abl` → 绕过分区校验 → 解锁。
- 适用范围（wall-of-shame 口径）：小米 13/14/15 系列、MIX Flip 2、Pad 8 Pro、Redmi K90/K80/K70/K60 Pro 等，**安全补丁早于 2026-01** 时可用；后续对 2026-02～06 补丁有简化流程。
- HyperOS 4：已修补 CVE-2026-43499；小米 15（8E）据酷安作者反馈可能需 9008 EDL 或售后降级。
- 来源：
  - https://github.com/zenfyrdev/bootloader-unlock-wall-of-shame/blob/main/brands/xiaomi/README.md
  - https://xdaforums.com/t/guide-breakthrough-free-offline-bootloader-unlock-for-cn-xiaomi-redmi-8elite-8g3-8g2-8sgen4-8sgen3-and-mtk-9400-9500-no-cn-exam-required.4786790/
  - https://www.coolapk.com/feed/73558933

## 4. 已公开的成功案例（XDA 帖内）

- 机型：Xiaomi 15 CN（代号 dada）
- 系统：HyperOS `3.0.307.0.WOCCNXM`，Android 16
- 安全补丁：`2026-08-01`
- 结果：解锁成功
- 警告：**不要更新到 3.0.307 之后**；更新可能封堵漏洞。
- 来源：https://xdaforums.com/t/guide-breakthrough-free-offline-bootloader-unlock-for-cn-xiaomi-redmi-8elite-8g3-8g2-8sgen4-8sgen3-and-mtk-9400-9500-no-cn-exam-required.4786790/

## 5. 风险摘录

- **Kioxia（铠侠）UFS**：走 9008/EDL 时，有复位闪存、直接砖机的报告；执行前必须确认存储厂商。
  - 来源：https://haremu.com/p/923
- 解锁会清空数据，并可能影响保修、银行/支付/游戏反作弊。
- 付费“远程解锁/一键包”多为骗局；只从原作者公开渠道获取工具。
- 第三方工具多为闭源 `.bat`/exe，存在被植入/误报风险；在独立 Windows 环境执行，先记录哈希。

## 6. 结论

- 国行 + HyperOS 4 / 新补丁：官方无门，第三方也多半已封堵；现实选项是 9008 EDL（非 Kioxia）或售后降级，风险高。
- 国行 + HyperOS 3 / 旧补丁：按 XDA/Coolapk 对应版本教程执行，成功率相对高。
- 国际版：官方仍是最稳路线（即使用户当前选择第三方，也建议保留这个备选）。
