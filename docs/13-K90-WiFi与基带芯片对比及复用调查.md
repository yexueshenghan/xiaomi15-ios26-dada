# 13 — K90 Wi‑Fi / 基带芯片对比与“能否直接套用 K90 驱动”调查（补充）

> 2026-12-22 20:31，Windows/Claude（仅调研/对比，未改手机与载荷）。
> 关联：`docs/09`（K90 GPU 驱动研究）、`docs/12`（K90 直连 GPU 栈成功）、`docs/08`（问题 I：Wi‑Fi 能连不能上网；问题 J：SIM/基带最后修）、`PROGRESS.md`。

## 0. 一句话结论

- **Wi‑Fi / 蓝牙**：红米 K90 与小米 15 是**同一颗高通 WCN7850 家族芯片**（同 ath12k 驱动体系、固件同源命名），**K90 的 ath12k/WCN7850 驱动代码与固件加载经验可大量移植**；但板级配置（PCIe/GPIO/供电/保留内存）、BDF（`bd_p11.elf` vs `bd_o3.elf`）、REGDB/MAC/校准必须按小米 15 自己的来，**不能整套二进制照搬**。
- **基带 / Modem**：两者都是 SM8750 内置 **Snapdragon X80 5G Modem‑RF**，平台相同；**K90 的 MPSS/QMI/UIM/RPMB/CommCenter 桥接代码可参考移植**，但 `modem_a` 固件、EFS/IMEI/射频校准是每台机器独有的，**绝对不能刷 K90 的 modem 固件**。
- 两项都涉及 XNU 内核改动与重编（需要 Mac/其他构建环境），不能在 Windows 直接“套用”。

## 1. 证据：Wi‑Fi / 蓝牙芯片对比

| | 小米 15（dada，SM8750） | 红米 K90（annibale，SM8750） |
|---|---|---|
| Wi‑Fi / BT 芯片 | WCN7850 家族（OEM 代号 **peach / peach_v2**） | **WCN7850**（"Hamilton"，Linux ath12k 称呼） |
| Android 驱动 | `qca_cld3_peach_v2` v5.2.1.119O；`cnss: Host driver is built for PCIe device ID 0x1107`（0x1107 = WCN7850） | WCN7850，PCIe + MHI + ath12k（iOS 移植侧） |
| Wi‑Fi 固件来源 | 手机自己的 `modem_a` 分区 `/vendor/firmware_mnt/image/peach/`：`amss20.bin`、`regdb_xiaomi.bin`、`bd_o3.elf` 等 | 手机自己的 `modem_a`：`amss20.bin`、`phy_ucode20.elf`、`regdb_xiaomi.bin`、`bd_p11.elf` |
| 蓝牙固件 | 同颗 WCN7850 家族，UART（HakiOS 注释：“the WCN7850-family part over the UART”） | 同颗 WCN7850，UART 3 Mbaud：`hmtbtfw20.tlv`、`hmtbtfw20.ver`、`hmtnv20.bin`（hmt = Hamilton） |
| HakiOS 移植现状 | `dadawifi=4 (ath12k as QCC2072) brings peach up`：能加载固件、扫描到 30/38/32 个网络，但多数运行在首次 radio（vdev/首次扫描）时固件崩 | iOS 移植侧 ath12k 已可用：扫描、WPA2 连接、Safari 浏览、自动重连 |

**小米 15 侧原始证据**（来自本机手机 bugreport，`D:\workspace\Claude\tools\bugreport\extracted\dumpstate_board.txt`）：

```
cnss_prealloc: assign cnss pool for device id 0x110e
cnss: Host driver is built for PCIe device ID 0x1107
qca_cld3_peach_v2: Loading driver v5.2.1.119O +PANIC_ON_BUG
peach_v2: [WMA] wma_wait_for_ready_event: FW ready event received
ueventd: found /vendor/firmware_mnt/image/peach/amss20.bin ...
```

固件路径统计（同日志）：`peach/amss20.bin`、`peach/regdb_xiaomi.bin`、`peach/bd_o3.elf`。

**红米 K90 侧证据**（`iola1999/hackios-redmi-k90-annibale` 文档，本机已下载于 `D:\workspace\Claude\tools\downloads\k90\`）：
- `docs/development.md`：“Wi‑Fi 固件（WCN7850）：从手机读出 `modem_a` 分区 … `amss20.bin`、`regdb.bin`、`bd_p11.elf`、`phy_ucode20.elf`”；“蓝牙固件（WCN7850）：从手机读出 `bluetooth_a` 分区 … `hmtbtfw20.tlv`、`hmtbtfw20.ver`、`hmtnv20.bin`”
- `docs/analysis/2026-11-01-android-cnss2-wlan-bringup.md`：WCN7850、REGDB 用 `regdb_xiaomi.bin`、BDF 用 `bd_p11.elf`（`hwid=0x90000 Using DEFAULT bdf`）

**需注意的差异/不确定点**：
1. **BDF 不同**：小米 15 `bd_o3.elf` vs K90 `bd_p11.elf`（板级校准/射频参数不同，必须用各自手机的）；REGDB 文件名同为 `regdb_xiaomi.bin`（内容需各自手机提取核对）。
2. 厂商规格页写“FastConnect 7900”，但 K90 移植文档与本机内核日志的固件/驱动证据都指向 WCN7850 家族；以固件/内核实测为准。
3. 小米 15 的 HakiOS 注释出现 “ath12k as **QCC2072**”；QCC2072 是与 WCN7850“非常相似”的 ath12k 新成员（单 PHY、无 DBS、PCI ID `0x1112`、32 位 REO TLV、RFKILL 接 WLAN_EN），Linux ath12k 大部分复用 WCN7850 代码。因此即使实际是 QCC2072 变体，**K90 的 WCN7850 ath12k 代码仍高度可复用（约 90% 同源）**，但要核对 PCI ID/PHY/TLV/RFKILL 差异。
4. “peach/peach_v2” 是高通侧 OEM 代号：摩托罗拉 Razr 60 Ultra（SM8750）用的 WCN7851 也走 `qca_cld3_peach_v2`，说明 peach_v2 覆盖 WCN7850/7851 家族。

## 2. 能否直接套用 K90 的 Wi‑Fi？

**结论：不能整套替换二进制/内核，但驱动代码可以高比例移植。**

可复用：
- K90 `iola1999/hackios-xnu-kernel` `k90-port` 的 **WCN7850 ath12k 驱动实现与修复**：PCIe/MHI/QRTR/QMI 启动流程、固件加载顺序（amss20/bd/phy_ucode/regdb）、WMI、MLO、连接状态机，以及 K90 定位过的固件崩溃问题（例如主机能力缺 `max_mlo_peer` 导致固件在 `cmnos_thread_patch.c` 断言）。
- 对当前问题直接相关：`PROGRESS.md` 2026-12-22 20:50 记录“Safari 打开后 ath12k 固件 RDDM 崩溃，驱动恢复重新初始化 MHI 时 `hp_alloc` 读 DMA 堆空闲链表指针触发 Kernel data abort”。现有 K90 直连栈内核**保留的是小米 15 自己的 ath12k 驱动**（`docs/12` / PROGRESS），因此下一步可以重点对照 K90 WCN7850 ath12k 的 RDDM/MHI 恢复与主机能力字段处理来修。

不能直接套：
- 板级配置：小米 15 的 PCIe 控制器地址、GPIO/复位/供电（WLAN_EN、PMIC regulator、sw_ctrl）、保留内存/DTS 与 K90 的 `annibale` 不同。
- 固件与校准：必须用小米 15 自己的 `modem_a` 提取的 `peach/amss20.bin`、`peach/bd_o3.elf`、`peach/regdb_xiaomi.bin`（以及蓝牙从自己 `bluetooth_a` 提取）与 `wlan0` 出厂 MAC；K90 的 `bd_p11.elf` 不能用于 dada。
- 驱动接入层：K90 用 `AnnibaleWLAN` IOKit 服务对接 iOS 网络栈；小米 15/当前 K90 栈内核仍用 dada 的 ath12k 接线，需要把代码合并进对应内核源码并重编，不是拷贝 `.ko/.o` 二进制。
- 如果实际芯片是 QCC2072 变体，还需加 `0x1112` 设备 ID/单 PHY 等适配。

建议做法（按顺序）：
1. 先从本机 Android 的 `modem_a`（以及 `bluetooth_a`）提取并核对小米 15 的 WCN7850 固件文件清单（`amss20.bin`、`bd_o3.elf`、`regdb_xiaomi.bin`、`phy_ucode*.elf` 等）。
2. 对比 K90 `k90-port` ath12k 与 dada 当前 ath12k：先移植“固件崩溃/恢复”相关修复与 MLO 主机能力字段，再移植驱动差异；DTS/GPIO/复位保留 dada 侧。
3. 在 Mac 上重编内核验证扫描、连接、DHCP/Safari 与 RDDM 崩溃是否都消失。

## 3. 证据：基带（Modem）对比与能否套用

| | 小米 15 | 红米 K90 |
|---|---|---|
| SoC / 基带平台 | SM8750 内置 **Snapdragon X80 5G Modem‑RF** | 同 SM8750 内置 Snapdragon X80 |
| 固件 | 自己 `modem_a` 分区（含 MPSS 固件、WLAN fw 等） | 自己 `modem_a`（移植时从 K90 本机 dump） |
| 校准/身份 | EFS/IMEI/射频校准在 LUN5，每机唯一 | 同 |
| iOS 侧桥接 | V97i 借用 NX789J/K90 思路：MPSS 启动/QMI/QMUX；报告称基带 661 ms 就绪、主卡会话请求成功，但尚未注册/数据/通话（2026-12-15） | v0.3.4（2026-12-16）：5G SA/LTE 数据、VoNR 双向通话、短信可用；有 MPSS/QMI/UIM/RPMB/CommCenter 桥接实现（`bsd/dev/annibale/` 等） |

结论：
- **Modem 硬件平台是同一代 X80，桥接实现思路可移植**：K90 的 MPSS 启动、QMI/QMUX/QRTR 转发、UIM 卡状态、CommCenter 桥接、RPMB 帧上限修复（v0.3.4 修过 RPMB 82 帧请求失败）等，是小米 15 下一步修基带最有价值的参考代码。
- **固件/校准绝对不能套用**：每台手机的 modem 固件、EFS、IMEI、射频前端/天线/载波配置都不同；刷 K90 的 modem 镜像到小米 15 轻则无服务，重则丢校准/变砖。必须用小米 15 自己的 `modem_a` 与 EFS（并做好 LUN5 备份，绝不写坏）。
- 小米 15 侧已有自己的 modem 桥接进展（见 issue #171 与 `1xmxl/xiaomi15-dada-ios26` `versions/dada-port97i/report.md`）；后续是把 K90 验证过的细节（如 RPMB、MPSS 超时/SSR、双卡 UIM、数据/通话注册流程）按 dada 自己的固件行为逐项对照。

## 4. 引用与相关文件

- 本机手机日志：`D:\workspace\Claude\tools\bugreport\extracted\dumpstate_board.txt`（`qca_cld3_peach_v2`、`0x1107`、`peach/amss20.bin` 等）
- HakiOS 启动参数注释：`D:\workspace\Claude\tools\downloads\xiaomi15-repo-src\files\base-dada_base_tools_dada-ios.sh`
- K90 源码/文档：`D:\workspace\Claude\tools\downloads\k90\k90-top.tar.gz`（`docs/development.md`、`docs/analysis/2026-11-01-android-cnss2-wlan-bringup.md`、`CHANGELOG.md`）
- 1xmxl V97i 基带报告：`versions/dada-port97i/report.md`
- 相关项目文档：`docs/09`（K90 GPU 驱动研究）、`docs/12`（K90 直连栈成功与限制：Wi‑Fi 能连不能上网，SIM/基带最后修）
- 外部来源：
  - https://github.com/iola1999/hackios-redmi-k90-annibale
  - https://github.com/superboyyy/hakios-arm64e-dada
  - https://github.com/preca-hoshino/enable-wifi-7（Xiaomi 15 = PEACH_V2）
  - https://lwn.net/Articles/1053840/（ath12k 支持 QCC2072）
  - https://techinsights.com/blog/summary-xiaomi-redmi-k90-2510drk44c-survey-plus-teardown

## 5. 更新记录

- 2026-12-22 20:31：新建本文档，记录 K90 与小米 15 Wi‑Fi/基带芯片对比及“能否直接套用 K90 驱动”的调查结论。
