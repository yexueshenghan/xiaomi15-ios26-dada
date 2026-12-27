# 15 — Mac 端一并处理 WiFi / 蓝牙 / 蜂窝（流量网络）交接说明

> 2026-12-22 21:15 Windows/Claude。用户决定让 Mac 侧把 **WiFi、蓝牙、基带（蜂窝数据）** 一起推进；手机当前已切回 Android，成功态 K90 直连栈载荷与备份完好（`backup-k90stack-success-20261222/`）。图形/显示已是成功态，**不要再动 GPU/显示参数**；本文件范围只限网络三件套。

## 0. 当前基线（不要回退/不要破坏）

- 成功载荷：`dada97i-k90stack-fb120-pref.bin`（SHA-256 `6ac18454…`）+ 修补引导器 `dada-usb-k90stack.img`；内核 `wip7`（`522df8fb…`），ramdisk 已修 `var.skel` 9,751B 与 `CAEnableIOSurfaceCompression=false`。
- Mac 在 `wip-dada-k90` 重新编内核后，**请保留这份成功 ramdisk 修复**（推荐 Mac 只产出新内核/临时 payload，由 Windows 用 `tools/scripts/repack_xnup.py` 或 `github-k90stack-dada/scripts/repack_xnup.py` 把内核与 `backup-k90stack-success-20261222/ramdisk-k90stack-pref.apfs` 重新封装；不要在 Mac 旧 `ramdisk-root` 上重打包，否则会带回 20KB var.skel / 缺少 CA 偏好）。
- 手机真实固件/校准/EFS 只能用小米 15 自己的：WiFi 从 `modem_a` 的 `image/peach/`（`amss20.bin`、`regdb_xiaomi.bin`、`bd_o3.elf`、`phy_ucode20.elf` 等），蓝牙从 `bluetooth_a`，蜂窝 `modem_a` 与 LUN5 EFS 只读、绝不写入/刷 K90 固件。

## 1. WiFi — 根因已定位，补丁已备好，回 Mac 重编验证即可

**真机诊断结论**（`win-tools/logs/k90stack-diag-safari-2058.log`，详见 `docs/14-WiFi-RDDM根因与修复方案.md`）：

- 固件 RDDM 稳定地在发送 **ARP** 数据帧时触发：两次 `MHI_CB_EE_RDDM` 都紧跟 `dwlan: tx arp op=1 192.168.1.12 -> 192.168.1.1`；DHCP 能拿到 `192.168.1.12`，但 ARP 一发包固件就崩，所以 Safari 不卡死后仍“连上没网”。
- 旧内核卡死是因为 RDDM 恢复路径的 `hp_alloc` free-list 存在 DMA 块里、被固件写坏后读空指针导致 kernel panic（`_hp_alloc+0x68` / `_plat_dma_alloc+0x20`）。
- 根因对应 K90 已解决的问题（K90 `docs/progress/2026-11-01-wifi-ath12k-driver.md` §3.5）：WCN7850/peach 固件无 `WMI_TLV_SERVICE_ETH_OFFLOAD`，Wi-Fi 7 TX 描述符的封装方式取接口 bank，V97i `current/wifi/nw_sta.c:tx_eth()` 却用 `IEEE80211_TX_CTL_HW_80211_ENCAP` 把以太网帧交给硬件，固件把以太网头当 802.11 头解释（短 ARP 帧触发 RDDM）。

**已准备补丁（`mac-kit-wifi-fix/`，详情见其中 `README-MAC-WIFI.md`）**：

1. `patches-nw_sta.diff` / `patched/nw_sta.c`：`tx_eth()` 按 K90 `lx_ethernet_send()` 手工组装 802.11 QoS data 帧（QoS/非 QoS 头 + LLC/SNAP + protected 位 + `hw_key=C.ptk_key`，`ctl.sta=C.sta`），`nw_sta_ready()` 的 `offload_flags=0`。**修固件 RDDM / 上网的关键改动。**
2. `patches-hakios_dada_wifi.diff` / `patched/hakios_dada_wifi.c`：`hp_alloc/hp_free` 对 >=4KB 大块用内核侧 `hp.big_next[]` 存 free-list next，并校验小块空闲指针，防止恢复路径 panic。

**Mac 步骤**：

1. 在 V97i WiFi 构建环境用改后的 `nw_sta.c` 重编 `nw_sta.o` 并重新链接 `ath12k.o`/`ios26-ath12k-sta-ps.o`（参考 V97i `current/wifi/recover31.sh`、`base-dada/base/tools/mk-ath12k.sh`；Mac 现有 wip7 构建树如何编出 `ath12k.o` 按之前 wip7 的方式即可）。
2. 将改后的 `bsd/dev/hakios_dada_wifi.c` 合入 `wip-dada-k90` 内核源码并重链 `mach.development.bcm2837`（wip8）。
3. 回 Windows 测试：给出新内核/payload；Windows 用 `repack_xnup.py` 配 pref ramdisk。验收：连接 WiFi 后 DHCP 成功；打开 Safari 访问网页时不再出现 `MHI_CB_EE_RDDM`；日志出现 `dwlan: tx arp` 正常且收到 ARP 回复，Safari 页面加载成功。
4. 若手工 802.11 帧后仍有 RDDM：再用诊断补丁让 `rddm_scan` 打印原因，并参考 K90 的最新 WiFi 修复（`hackios-xnu-kernel-k90-port/wifi/lx`、`annibale_apple80211.c`、`docs/analysis/2026-12-01-rca-p3-wifi-stability.md` §17：`dp_peer.c` Peer ID 0、RX refill、DMA 池保留、160MHz 协商、扫描队列/事件/噪声/速率等）。若 V97i 驱动实在无法稳定，再评估把 K90 `wifi/lx` 整套适配 peach（PCI 0x110e/QCC2072、窗口/板级/固件名保留 V97i 适配），但先走补丁路线，改动小、可快速验证。

## 2. 蓝牙 — 同 WCN7850 家族，K90 有成熟参考，小米 15 用自己固件

- 现状：成功态启动参数里没有 `dadabt`（V97i 日常配置未启用蓝牙诊断/桥），当前日志只有 `bluetooth.xpc` 查询失败；V97i 内核里有 `bsd/dev/hakios_dada_btsk.c` 与 `hakios_dada_wifi.c` 的 BT 代码（`dadabt` 分支），但未启用/未接通 iOS 蓝牙。
- 硬件：小米 15 与 K90 同为 WCN7850 家族，蓝牙走 UART；K90 用 `hmtbtfw20.tlv`、`hmtbtfw20.ver`、`hmtnv20.bin`（从自己的 `bluetooth_a` 分区提取）。小米 15 的蓝牙固件/地址/波特率/引脚/coex 必须从 **小米 15 自己的 `bluetooth_a` 与 DTS** 核对（不要直接拷 K90 的 `hmt*`，除非哈希与内容确认本方可用）。
- K90 参考实现（已下载）：`xnu/files/bsd/dev/annibale/annibale_bt_{hci,ios,probe,uart}.c`、`iokit/Kernel/AnnibaleBT.cpp`、`tools/mk-fw-bt.py`，以及 K90 文档 `docs/analysis/2026-11-02-bluetooth-bringup.md`、`2026-12-01-rca-p5-bluetooth-transport.md`。
- Mac 任务：把 K90 的 BT HCI/UART/IOKit 服务与 V97i 的 `hakios_dada_btsk.c` 取舍整合（优先 K90 已验收栈），启用启动参数（类似 `dadabt=4` 或 K90 的 `bt=...`，以实际代码为准），把小米 15 自己的蓝牙固件放进 kernel/userland 固件目录；ramdisk 必要时迁移 K90 的蓝牙注入/偏好。验证 `bluetoothd` 起来、扫描到设备、可配对/连接（如条件允许测 AirPods/耳机）。
- 注意蓝牙与 WiFi 共用同一颗 WCN7850，电源/coex/UART 引脚与 RF 共存；先保持 WiFi 修复稳定，再加 BT，避免两个改动互相干扰；可分别做独立 boot-arg 开关便于回退。

## 3. 基带 / 蜂窝（流量网络 + 电话 + 短信） — 同 SM8750 Snapdragon X80，参考 K90 v0.3.4 移植

> **用户明确要求：不只是移动数据，电话（来电/去电、VoLTE/VoNR/CS）和短信（收发、MobileSMS/imagent）也必须正常可用，不能只做到注册或只有数据。**

- 现状：当前内核（K90 直连栈）保留的是 V97i 基带栈：`HakiosBaseband.cpp` + `hakios_nx789j_modem.c` + `hakios_bb_qmux.c` + `hakios_ipa_v55.c`（源码见 `base-dada/base/kernel/xnu-12377.121.6-dada.patch` 与 `current/v97i-from-base.patch`）。V97i `versions/dada-port97i/report.md` 结论：MPSS 661ms 就绪、55 个服务可见、主卡会话 READY，**但未注册、无数据/通话/短信；约 53.87 秒复位**；而且日用启动参数未开启 `bb=1/modem=3`（SIM 不显示当前有一部分原因是基带桥没启用/未接通）。
- K90 v0.3.4 已实现（同 SM8750 X80）：5G SA/LTE 移动数据、VoNR 通话、短信；实现文件在 `hackios-xnu-kernel-k90-port/xnu/files/`：
  - `bsd/dev/annibale/annibale_modem*.inc`（启动/Sahara/SSR/PDS/QMI/UIM/NAS/WDS/VOICE/WMS/IPA QMI 等 30+ 文件）；
  - `iokit/Kernel/AnnibaleBaseband*.cpp/.inc`（CommCenter 的 ABM/PDP/IPAppender/客户端服务）；
  - `bsd/dev/annibale/annibale_ipa*.inc`、`annibale_qrtr.c`、`annibale_qmi.c`、`annibale_ipa.c`、`annibale_dataplane_probe.c`；
  - 用户态与 ramdisk：K90 `hackios-xnu-userland` 的 cellular/BB 注入与 `libannibale-bb.dylib`（CommCenter 注入，K90 `package.py` INJECT 行）、相关 LaunchDaemon/plist/preferences/jobs（参考 K90 `docs/plan/2026-12-08-cellular-weather-followup.md`、`docs/analysis/2026-12-01-rca-p13-baseband-sahara-sbl.md`、`docs/progress/2026-12-20-release-v0.3.4.md`）。
- Mac 任务：
  1. 以 V97i `dada-port97` 系列已有的 K90 基带移植（`versions/dada-port97/{k90-AnnibaleBaseband.cpp,k90-annibale_modem.c,annibale_*}`）为起点，对照最新 K90 源码补齐：主应用/主卡会话（V97i 已做到 READY 但 DETECTED/未注册/复位）、RPMB 82 帧修复、MPSS SSR/PAS 重启、WDS/APN/IPA 数据面、激活桥（APTicket/BSP 最小应答/`ConfigureNewInterfaces` 等 configd 网络服务偏好）。
  2. 适配小米 15 自己的 `modemfirmware_a`/`modem_a` 路径、固件名、DTS `baseband,n41` 等；**禁止写/刷 K90 的 modem 固件、EFS/IMEI/射频校准**；调试前确认 LUN5 EFS 备份存在，测试轮只读并保留 EFS 校验。
  3. 启动参数/ramdisk 启用基带桥（V97i 用 `bb=1 modem=3` 一类开关，K90 用其自己的参数；按实际代码设置），把 CommCenter 注入库与偏好加入成功态 pref ramdisk 的新版本（不改成功载荷）。
- K90 可参考的已验证要点（`docs/progress/2026-12-13-release-v0.3.0.md`、`2026-12-20-release-v0.3.4.md`）：
  - 移动数据/IMS：`annibale_ipa_ep.inc` IPA 5.5 端点、`pdp_ip0..3` 原生 `IFNET_FAMILY_CELLULAR`/Skywalk、`rd0` 与 `ipsec2/ipsec3` 转发、WDS `0x00cd`/`0x00c7`、`wds_mux_id` 持久化、Apple `WDS 0x5561` IPv6 DAD、`WDS 0x22` 失败指示、IPsec 3DES/ESP 空指针修复。
  - 5G SA VoNR 通话与短信：`userland/mkjobs.py` 放行 `avconferenced`、`annibale_bb_qmux.h` 的 QMI QOS `0x04/0x002b` TLV `0x10`、`AnnibaleBaseband.cpp` 应答 `0xe1/0x0038`、`kern_minimac.c` 的 `SANDBOX_SYSCALL_CHECK`（让 `MessagesBlastDoorService` 常驻、`MobileSMS` 正常）；IMS/VoLTE/VoNR 注册依赖移动数据通路先通。
  - K90 v0.3.0 文档记录：纯 5G IPv4/IPv6 访问、5G SA VoNR 双向通话、原生短信收发实测通过；`modem_state=4`、`nas_reg=1`、`nas_radio=12 (5G SA)`、`mpss_stops=0`；`CommCenter`/`imagent`/`avconferenced`/`MessagesBlastDoorService` 零重启。
- 验收（缺一不可）：
  1. SIM 在 iOS 显示、运营商/信号格正常（LTE/5G 注册成功）；
  2. 关闭 WiFi 时蜂窝流量可用：`pdp_ip0..` 有 IPv4/IPv6、Safari 用流量加载网页；
  3. **电话**：拨出电话能接通/对方来电能振铃并接听、通话中音频双向可听、挂断正常（先测 CS/LTE，再对齐 VoLTE/VoNR/IMS）；
  4. **短信**：`MobileSMS` 不白屏，能向 10086/本机另一张卡发送并收到回复，`imagent`/`MessagesBlastDoorService` 常驻无反复崩溃；
  5. 回归：以上全部在关闭 WiFi 的纯蜂窝下验证，再进行 WiFi+蜂窝并存测试；EFS/LUN5 校验仍零改写。
- 测试前与用户确认可插 SIM、运营商网络环境（VoLTE/VoNR/短信需运营商支持，必要时确认 APN/IMS 配置；不要写 EFS）。

## 4. 协作方式（避免反复切系统）

- **Mac 侧一次做完编译**：先做 WiFi 补丁 -> 产出 wip8 内核；若时间允许可并行准备 Bluetooth 与基带代码，但先让 WiFi 单独出包验证，减少变量。每个阶段产出**新文件**（`dada97i-k90stack-fb120-pref-wifi.bin`、后续 `-bt.bin`、`-bb.bin`），不要覆盖 `backup-k90stack-success-20261222/` 与成功载荷。
- Windows 侧负责：用 `repack_xnup.py` 配 pref ramdisk、离线校验 Mach-O、`fastboot` 冷启动、抓 `oem log`/`get_staged` 日志、符号化、真机日志回报。用户可继续在 Mac 上直接编，回 Windows 只需传新内核/payload。
- 记录规则不变：每步结果实时追加到 `PROGRESS.md`（含失败）。

## 5. 参考资料

- `docs/11-Mac端完整K90直连栈移植交接.md`、`docs/12-K90直连栈阶段成果与复用说明.md`、`docs/13-K90-WiFi与基带芯片对比及复用调查.md`、`docs/14-WiFi-RDDM根因与修复方案.md`
- K90 源码/文档：`D:\workspace\Claude\tools\downloads\k90\hackios-xnu-kernel-k90-port\`、`hackios-xnu-userland-k90-port\`、`hackios-redmi-k90-annibale-main\docs\`
- V97i 源码：`D:\workspace\Claude\tools\downloads\xiaomi15-repo-src\src\xiaomi15-dada-ios26-main\`（`base-dada/`、`current/`、`versions/dada-port97*`）
- 成功态备份：`backup-k90stack-success-20261222/`（含 `ramdisk-k90stack-pref.apfs`、内核 Mach-O、`BACKUP-SHA256-K90STACK.txt`）
- WiFi 补丁包：`mac-kit-wifi-fix/`

## 6. Mac 侧进展记录（更新至 2026-12-22 21:14）

- **WiFi（wip8）已完成构建**：`base-dada/base/tools/mk-ath12k.sh` 新增步骤 12b，生成的 `nw_sta.c tx_eth()` 主机侧构造 802.11 数据帧 + LLC/SNAP、去掉 `IEEE80211_TX_CTL_HW_80211_ENCAP`、`offload_flags=0`；`wip-dada-k90/bsd/dev/hakios_dada_wifi.c` 合入 `mac-kit-wifi-fix/patches-hakios_dada_wifi.diff`（`hp.big_next[]` 侧表 + 校验）。`ath12k-build-wip8.log` / `build-wip8.log` 均 exit 0；wip8 内核 18,851,384 B SHA-256 `6703268d…`。新载荷 **`macos-build/dada97i-k90stack-fb120-pref-wifi.bin`**（90,859,992 B，SHA-256 `e7db694bd09194d393a485ced4c2b43b89a03b13872531aceb9e2aeccc7d95f7`）已内含 wip8 内核 + 成功态 pref ramdisk（`e6207a99…`）+ 原 cmdline（807 B）；图形/显示未动。
- **蓝牙候选载荷已准备**：核对 V97i 原栈其实已完整保留在当前内核/成功态 pref ramdisk 中：内核 `RedwoodBT.cpp`、`hakios_dada_btsk.c`、`hakios_dada_wifi.c` 的 `dadabt=4`/`bt_serve`/`bt_firmware`、`kern_exec.c` 的 `exec_env`/`exec_swap`；ramdisk 有 `/redwood/bin/bluetool`、支持 `btnolpcore` 的 `sbin/init`、`com.apple.BlueTool.plist`、`gngbtfw*/gngbtnv*` 固件；`base-dada/base/tools/dada-ios.sh` 记录 V97i 曾验证 `dadabt=4`（w94z3: PoweredOn、LE scan）。参数用已验证组合：
  `dadabt=4 exec_env=bluetoothd:BT_HCI_TRANSPORT=H4:POSIX;BT_CHIP=ACI~BT exec_swap=BlueTool:/redwood/bin/bluetool btnolpcore=1 dadabt_fake=0x2074,0x207d,0x2031,0x2024,0x204a`
  新增两份基于 wip8 内核 + pref ramdisk 的载荷：
  - `macos-build/dada97i-k90stack-fb120-pref-bt.bin`（90,860,168 B，SHA-256 `56ef8895067940eec3e87e202493485777f7ca92d042878c95f5289ccf645143`）：`dadawifi=1` + 上述 BT 参数（蓝牙单独验证，不启动 ath12k WiFi）；
  - `macos-build/dada97i-k90stack-fb120-pref-wifi-bt.bin`（同大小，SHA-256 `5dc50ba4e04b12513f7b8332e68076af8c54dca1a20e5993066f4f543df87d11`）：保留 `dadawifi=4` + 上述 BT 参数（WiFi+BT 共存候选）。
  两者 cmdline 978 B，除上述差异外与成功态一致。
- **基带现状/前置条件**：当前 wip8 内核中的 `hakios_bb_qmux.c`/`hakios_nx789j_modem.c`/`HakiosBaseband.cpp` 与 `versions/dada-port97i/` 完全相同（V97i 最新版），支持 `mpss_probe=5/6`、`bb=1`、`bb_ipa=1`、`dada_cc=1` 等诊断/桥接参数，但成功态 cmdline 未启用基带（无 `bb/mpss_probe/dadampss`）。V97i 桥接验证（`dada97i-bridge-a`）依赖专用 `bridge.apfs`（含 `System/Library/Caches/apticket.der` 未签名清单、`/private/preboot/.../Mav25` 27 个固件文件与只读目录链接）；Mac 当前工作区只有成功态 72 MB pref ramdisk（无该桥接 ramdisk 原文件），`versions/dada-port97i/pack97i.py` 引用的 `bridge.apfs` 未随仓库/备份带到 Mac。后续基带移植需要先从原始来源找回/重建 bridge ramdisk，并对照 K90 v0.3.4 的 `annibale_modem*`/`AnnibaleBaseband*`/`annibale_ipa*` + CommCenter 注入库（`mkcommcenter.py`/`libannibale-bb.dylib`）补齐注册、数据、通话、短信；在此之前 Windows 可先用现有参数验证 WiFi/BT，不要直接刷写 modem/EFS。

### 6.1 wip10：蓝牙 / 基带源码修正与三份新载荷（2026-12-22 21:14，未真机验证）

用户明确要求蓝牙和基带必须一起做真实源码修改，不能只研究或调参数。本轮已完成 wip10 内核重编与三份新载荷（**没有覆盖成功态载荷/备份，图形/显示参数与源码未动，EFS/LUN5 只读**）：

- **wip10 内核**：`k90-full/work/wip-dada-k90/BUILD/obj/DEVELOPMENT_ARM64_BCM2837/mach.development.bcm2837`，18,852,008 B，SHA-256 `2a001d7ee143fcc5be3386bcf96e6a8c77b4284e311d989e5ceb5af998bab440`（`build/kernel-root-dada/logs/build-wip10.log` exit 0；已含 wip8 WiFi `nw_sta.c`/`hp.big_next` 修复）。源码改动：
  1. `wip-dada-k90/bsd/dev/hakios_dada_wifi.c`：`bt_probe()` 初始化 `bt_uart_mtx`（`lck_grp_alloc_init("bt-uart-tx")`）；BT UART 收发拆成 `bt_pull_locked`/`bt_send_locked` 并由 `bt_pull`/`bt_send` 加锁，避免 bluetoothd TX 与轮询 RX 并发踩 SE 寄存器；`bt_uart_apply()` 写 `SE_IRQ_EN`、`SE_GENI_M_IRQ_EN`、`SE_GENI_S_IRQ_EN` = 0（与 K90 polled init 一致，不再误开中断）；补 `hakios_bt_ring_reset` 前置声明（修复 wip10 首次编译失败）。wip9 已移植的 K90 BT 时钟（48 MHz/3M 与 7.3728 MHz/115200 MND）、下载模式切速、流控、H4/事件解析、多字节 ring、`dadabt_fake`/`dadabt_vsc`/`bt_fake` 厂商回复、套接字选项（UUID/实际通道/通道规格/termios 72 B）均保留。
  2. `wip-dada-k90/bsd/kern/kern_exec.c`：`exec_inject_conf` 从 512 B 扩大到 4096 B（新 `etc/inject.conf` 529 B，旧缓冲会截断）；当 `dadabt>=4` 且 cmdline 未显式提供时，`exec_env` 默认注入 `bluetoothd:BT_HCI_TRANSPORT=H4:POSIX;BT_CHIP=ACI~BT`，`exec_swap` 默认 `BlueTool:/redwood/bin/bluetool`。原因：本机实际使用的 `dada-usb-k90stack.img`（dada92 loader）boot_args `CommandLine[1024]`、loader 自身固定前缀 75 B（实测日志 `debug=0x8 lowdma=0xc7cc0000 lowdma_mb=128 ufs_shared_pa=0x00000000d0e28000 `），payload cmdline 最多约 948 B；把这两项移入内核默认后，BT+BB 合并 cmdline 仍可控制在 922 B。
  3. `wip-dada-k90/bsd/dev/hakios_bb_qmux.c`：`qmux_wds_note_host_req()` 对 `QMUX_WDS_MSG_BIND_MUX` 不再乐观改写 `mux_id`；`qmux_wds_handle_modem_sdu()` 中 `BIND_MUX` 仅成功时更新 mux_id 并在 up 且 mux 变化时 reconcile，失败保持原 mux_id 不拆已建会话；`START_NET` 只接受 `start_pending` 匹配的 txn 且成功/err `0x001A` 才置 `up=1`，过期/未知响应忽略（对齐 K90 `annibale_bb_qmux.h` 语义）。V97i 已有 `0xe1/0x0038`、QOS `0x002b` endpoint TLV 改写、WDS `0x00cd`/`0x00c7→0x0028`/`0x0022` PKT_STATUS、DAD `0x5561`、ESP `esp_crypto_provider_ready`、`SANDBOX_SYSCALL_CHECK`、`dada_cc=1` synthetic jobs/preboot link 等继续保留。
  4. `wip-dada-k90/bsd/miscfs/apfs/jobs.h`：重新生成 `cc_blob_0`/`cc_blob_1`，4 个 CommCenter job 的 ProgramArguments[0] 从 `/System/Library/Frameworks/CoreTelephony.framework/Support/CommCenter` 改为 `/redwood/annibale/lib/CommCenter`（plistlib 校验通过）。
- **K90 用户态仿真件**（`mac-kit-bb-pref/out/`）：
  - `CommCenter`：基于本机 iOS 26.6.2 (23G90) stock 二进制（原 SHA-256 `c76326e7…`）用 K90 `mkcommcenter.py` 同款两处 PDP postponement 守卫补丁（`0x8c444`/`0x8f4d0`: `80000034`→`f4ffff17`）+ CodeDirectory/entitlements 重哈希；产物 35,338,304 B，SHA-256 `29cce6baf4fe30c98c6a323453363c9b1e2acaccff06d968462c12eb16e5323b`，cdhash `63cf79b1dbd2f6897316d4d934a2e7376cab03d3`。
  - `libannibale-bb.dylib`：K90 `inject_bb.c`/`inject_bb_cxx.cpp` arm64e 交叉编译（`-DANNIBALE_BB_LAND_MASK=0`，`-fno-exceptions -fno-rtti`，链接 CoreFoundation + `-undefined dynamic_lookup`，ad-hoc 签名）；106,192 B，SHA-256 `02b5131371df1aead80832476781773a807854f3c1ead5bd626d707ea972ec5a`，install_name `/redwood/lib/libannibale-bb.dylib`。功能：PDP context 上限 10→4、AP 媒体栈/RTP controller 别名、SMS TransportFallback、packet filtering version→0，日志走缺失的 `kern.annibale.say`（非致命）。
- **三份派生 ramdisk**（`mac-kit-bb-pref/build_ramdisks.py`，从成功态 pref ramdisk `e6207a99…` 解包重打，保留原模式/owner/group；新文件互相独立，不修改 `backup-k90stack-success-20261222/`）：
  - `out/ramdisk-k90stack-pref-bt.apfs`：72,011,776 B，SHA-256 `dc97bdd43d5c13f1395e073bf0ffa44f0cfa17c856a3fe0055242cc6fb680f46`（846 项）。新增 ramdisk `LaunchDaemons/com.apple.bluetoothd.plist`（取自 stock rootfs，因 init 将 ramdisk `/LaunchDaemons` bind 到 `/flash/System/Library/LaunchDaemons`，会遮住系统卷原 job）。原 ramdisk 已有 `bin/bluetool`、支持 `btnolpcore` 的 `sbin/init`、`com.apple.BlueTool.plist`、`fw/gngbtfw10.tlv`/`gngbtfw20.mbn`/`gngbtnv10.*`/`gngbtnv20.*`。
  - `out/ramdisk-k90stack-pref-bb.apfs`：219,250,688 B，SHA-256 `40a3e891ec82bad2d8a75b5d5f6450ad69869ea75438096c13b0af8f032502b2`（892 项）。新增 `annibale/lib/CommCenter`（补丁版 0775）、`lib/libannibale-bb.dylib`（0775）、4 个 CommCenter job plist（两个 CommCenter 的 ProgramArguments 改为 `/redwood/annibale/lib/CommCenter`，helper 不变）、`etc/inject.conf` 追加 `/redwood/lib/libannibale-bb.dylib CommCenter`、`etc/com.apple.AppleBasebandManager.plist`（`boot::debugArguments=-l 0xffffffff -v 6 -B oslog`，二进制 plist）、`etc/var.skel` 追加 `/private/var/wireless/Library/Preferences`、`.../ByHost` 及 AppleBasebandManager ByHost plist（var.skel 10007 B）、`/726564776F6F6400...`（HEX=redwood+41 个 NUL 的 hex，96 字符）下的 `usr/local/standalone/firmware/Baseband/Mav25` 27 个文件（来自本机 `ios26-src/rootfs/usr/standalone/update/Mav25.Release.bbfw`，已校验 206,356,199 B/27 文件/chip `0x001F30E1`/SHA-256 `834422bd…`；全部 0444）及 `System/Library/Caches/apticket.der`（unsigned IM4M，150 B，BORD=6 CEPO=0 CHIP=0x8015 ECID=0x52445730001 SDOM=1，0444）。V97i 内核 `hakios_nx789j_modem.c` 的 `d96j_lookup()` 会先找 `/redwood/<HEX>/usr/local/standalone/firmware/Baseband/Mav25`，因此即使 `D97c preboot link` 未装上也可经 `/redwood/...` 取到固件。
  - `out/ramdisk-k90stack-pref-bt-bb.apfs`：219,250,688 B，SHA-256 `340c0f507362e4fce3627f0d9e9281d7b68e816052a6257629d814b1715c35b4`（893 项），BT 与 BB 增量合并。
- **三份新载荷**（`mac-kit-bb-pref/build_payloads_wip10.py`，输入为成功态 `backup-k90stack-success-20261222/dada97i-k90stack-fb120-pref.bin` SHA-256 `6ac18454…`；均用 wip10 内核；XNUP 打包并解包回读，校验 kernel/ramdisk/cmdline 逐字节一致、boot-arg 键唯一、长度满足 `len(cmd)+91<1024`）：
  - `macos-build/dada97i-k90stack-fb120-pref-wip10-bt.bin`：90,864,776 B，SHA-256 `de4e58b6ea8f1f29c9e777a449e9f1e0ffffad546bc00dd5a6a21987a67f73c7`，cmdline 864 B。保留成功态全部 GPU/显示/音频/WiFi（`dadawifi=4`）参数；**从 `exec_deny` 删除 `bluetoothd`**；追加 `dadabt=4 btnolpcore=1 dadabt_fake=0x2074,0x207d,0x2031,0x2024,0x204a`。配 `ramdisk-k90stack-pref-bt.apfs`。
  - `macos-build/dada97i-k90stack-fb120-pref-wip10-bb.bin`：238,103,688 B，SHA-256 `a473ce880ee1b09149fa919a9ee49eed4aac4ba26c32415736d59c35d0528091`，cmdline 864 B。保留成功态参数（`exec_deny` 仍含 bluetoothd，BB-only 无 BT）并追加正式蜂窝 resident 参数：`mpss_probe=5 bb=1 bb_efs=1 bb_ipa=1 dada_cc=1 dada_slot=1`；**不再带 `bb_uim_prov=1`/`mpss_keep=0`/`mpss_ssr_max=0`**（那是 V97i 诊断有限运行 profile，会触发约 54 s 停止；默认 `MPSS_M1_DEFAULT_KEEP=1`、`SSR_MAX=3`、`TIMEOUT=60`，满足 `mpss_m1_run` 的 `bb_bridge && uim_prov==0` resident 条件）。配 `ramdisk-k90stack-pref-bb.apfs`。
  - `macos-build/dada97i-k90stack-fb120-pref-wip10-btbb.bin`：238,103,736 B，SHA-256 `bfc00503a9cb7e011a82f3c3ce6ca269f3b0a1f1ae862bd841c1195f51244ae9`，cmdline 922 B（+ loader 实测前缀 75 B = 997 B < 1024 B）。BT 与 BB 参数叠加，配 `ramdisk-k90stack-pref-bt-bb.apfs`。
- **旧候选失败根因（本轮查明，已被新载荷替代）**：
  - 旧 `-pref-bt.bin`/`-pref-wifi-bt.bin` cmdline 978 B；本机 dada92 loader 会先写 75 B 固定前缀，payload 尾部的 `btnolpcore=1`、`dadabt_fake=...` 等被截掉；同时 `exec_deny` 列表里仍有 `bluetoothd`，而成功态 pref ramdisk `LaunchDaemons` 缺少 `com.apple.bluetoothd.plist`（init 的 bind mount 又遮住系统卷原 job），即使其它参数生效 bluetoothd 也无法运行。新 BT ramdisk/载荷已同时修正这三点。
  - 旧蜂窝思路沿用 V97i `bb_uim_prov=1` 诊断参数，但 `mpss_m1_run()` 明确该组合只允许 `keep=0`、`ssr_max=0`、`timeout=60` 的有界诊断运行；resident 蜂窝必须保持 `uim_prov=0` 且默认 keep=1/ssr=3。
  - 成功态 pref ramdisk 原本没有 Mav25 27 个固件文件、apticket.der、CommCenter job/二进制、libannibale-bb、AppleBasebandManager 偏好；本轮均已从本机 iOS 26.6.2 23G90 源/rootfs + 小米 15 自身 `Mav25.Release.bbfw` 派生补齐（未使用 K90 固件/EFS）。
- **仍然未完成/未验证**：Mac 没有连接手机（无 adb/fastboot），wip10 内核与三份载荷**均未真机启动**；BT 的 3M 高速下载模式、UART 锁、bluetoothd 实跑、基带注册/数据/SMS/通话、WiFi+BT+BB 共存全部需要 Windows 冷启动验证。若 BT 3M 初始化异常可用 `dadabt_baud=115200` 回退（需另加参数并注意 cmdline 长度）。EFS/LUN5 只读约束不变，`backup-k90stack-success-20261222/` 与成功态 `dada97i-k90stack-fb120-pref.bin` 未改动。
- **Windows 下一步**：仍用现有 `dada-usb-k90stack.img`。建议顺序：① 冷启动 `-wip10-bt.bin`，抓完整日志看 `bt: ...`、`exec: ... (exec_env)/(exec_swap)`、`bluetoothd` 进程/BlueTool、是否可扫描配对；② 冷启动 `-wip10-bb.bin`，抓 `mpss-m1`/`D97`/QMI/CommCenter 日志，确认 SIM/信号、蜂窝数据（Safari on `pdp_ip`）、SMS、去电/来电与音频，并核对 `EFS/LUN5` 零改写；③ 通过后测 `-wip10-btbb.bin` 三件套共存（含 WiFi）；任何失败附完整日志并回退成功态 `dada97i-k90stack-fb120-pref.bin`。

## 6. 2026-12-22 22:20 Windows 真机测试回传（wip10 蓝牙/基带前哨）

- **WiFi（wip8）**：待本轮真机确认（当前运行 wip10-bt-b1152-btlabel，内核已含 wip8 的 `nw_sta.c` 手工 802.11 帧 + `hp.big_next` 修复，cmdline `dadawifi=4`）。
- **蓝牙**：
  - 3 Mbaud 在本机 ROM 不确认（`bt: stop: ROM did not confirm 3000000 baud`）；cmdline 加 `bt_baud=115200` 后芯片全流程成功：`gngbtfw20.mbn` 957 片、`gngbtnv20.bin` 56 片、HCI Reset after firmware done、firmware build `BTFW.GANGES.2.0.0-00355-PATCHZ-2_DEF`、MAC `<BT_MAC>`、`/dev/uart.bluetooth serving`。
  - **阻塞点**：`com.apple.bluetoothd` job 没被 launchd 加载。stage0dsu 引导下 init 不走 `flash_root()` 的 `bind_dir(in_image("/LaunchDaemons"), ...)`，launchd 读的是**系统卷** `/System/Library/LaunchDaemons`（其中没有 bluetoothd.plist）；改 ramdisk 的 LaunchDaemons 无效（实测 0644/精简/改名 label 都没用）。Mac 下一版请像 CommCenter 一样用 kernel apfs synthetic jobs（`bsd/miscfs/apfs/jobs.h` + `apfs_vfsops.c` `d96_system_jobs`，增加 `com.apple.bluetoothd.plist`，在 `dadabt>=4` 或 `dada_cc=1` 时合成）或重建 system.apfs 加入该 plist。另建议把 BT 默认改为 115200 或固化 `bt_baud=115200` 到载荷 cmdline。
  - 备注：XNUP cmdline 以 NUL 结尾，Windows 侧追加参数必须插在 NUL 前；wip10-bt 原 payload 865B，追加 ` bt_baud=115200` 后 880B（含 NUL）仍 <1024。
- **蜂窝（wip10-bb / btbb）**：尚未实测，等 WiFi/蓝牙阻塞处理；测试时优先抓 `mpss-m1`/CommCenter/SIM/数据/通话/短信日志并校验 EFS/LUN5 零改写。

## 7. 2026-12-22 22:14 Windows 真机测试回传（wip8 WiFi 修复诊断，wip11 要求）

### 7.1 真机结果（两组对照）

- **wip10-bt 带蓝牙载荷**（`dada97i-k90stack-fb120-pref-wip10-bt-b1152-btlabel.bin`，`win-tools/logs/wip10-wifi-live/live-215608.log`）：
  - 首次连接（iOS 04:39:53）<AP_BSSID> / 2462 MHz 成功，四次握手/密钥/DHCP（`yiaddr=192.168.1.12`）均成功，ARP 收发正常；wip8 手工 802.11 帧生效（不再在 `tx arp` 时立刻 RDDM）。
  - 用户点 Safari（04:40:03.48 MobileSafari/WebKit 启动）约 1 s 后（04:40:04.72）仍触发固件 `System error detected`/`MHI_CB_EE_RDDM`。wip8 的 `hp.big_next` 侧表生效：驱动完成 MHI 重置、重新下固件并恢复（没有 `hp_alloc` kernel panic），自动扫描到 47 个网络。
  - 用户第二次连接（04:40:33）后握手/DHCP 成功，持续约 7 s 正常（GPU 无异常），随后日志停在 04:40:40.909；实时快照最后成功 21:59:02，21:59:25 fastboot 无响应，手机约 21:59:42 自动重启回 Android（`adb` 显示 <DEVICE_SERIAL>）。第二次连接后 `tx arp 192.168.1.12 -> 192.168.1.1` 持续无 `rx arp op=2` 回复。
- **wip8 WiFi-only 载荷**（`dada97i-k90stack-fb120-pref-wifi.bin`，无 `dadabt`/`bt_*` 参数，`win-tools/logs/wip8-wifi-only/live-220510.log`）：
  - 连接、四次握手、密钥、DHCP 成功（`rx dhcp type=5 yiaddr=192.168.1.12`），`dwlan: frames: 136 sent, 0 dropped, 22 received`；同样只有 `tx arp`、无网关 `rx arp op=2` 回复。
  - 用户点 Safari（04:45:43.81 MobileSafari，04:45:44.32 WebKit.Networking/GPU）后约 0.5–1 s，最后日志停在 04:45:44.384（没有 `System error detected`/`MHI_CB_EE_RDDM`/`== PANIC` 行），22:13:10 最后成功快照，22:13:17 fastboot 无响应，22:13:58 已回到 Android。**结论：与蓝牙共存无关**；问题在 V97i WiFi 数据路径/固件交互本身。
- **日志观察**：iPhone 时间与墙钟偏移约 18 分钟；loader 日志在大量 launchd 输出时可能丢行/交错（缺失的 startup/BT 行不代表未执行）；观察判据以最后出现网络行为与实际设备是否失联为准。

### 7.2 给 Mac 的 wip11 修复/诊断（已准备增量补丁）

Windows 侧已把 wip11 补丁放在 `mac-kit-wifi-fix/patches-nw_sta-wip11.diff`（基线 = wip8 `patched/nw_sta.c`；也可直接用整份 `mac-kit-wifi-fix/patched/nw_sta-wip11.c` 替换 `gen/src/nw_sta.c`）。改动/目的：

1. **对齐 K90 的帧缓冲/frame 元数据**：`new_frame()` 改为 128 B headroom（K90 `lx_frame_new` 为 `dev_alloc_skb(length+256); skb_reserve(128)`，V97i 原为 32 B；若 shim 的 `alloc_skb` 语义不同，按等价语义保留 128 headroom 即可）；`tx_frame()`/`tx_eth()` 补 `info->band = current_band()`（按 `C.ap.freq` 映射 2.4/5/6 GHz）。
2. **密钥属性对齐 K90**：`install_key()` 把 `kc->hw_key_idx` 从 `0xff` 改为 `0`（K90 `kzalloc` 默认 0，未写 `0xff`）；怀疑 `0xff` 在首帧单播加密 TX 被固件/驱动按无效 key slot 处理。
3. **协作式 TX 泵**：`send_queued()` 每次 `nw_sta_run` 最多发 8 帧，然后返回让 `nw_wifi_step()` 的 driver pump/reaper 处理 TX 完成（K90 有独立 `bus_looks` 线程并发回收；V97i 是单线程协作式，Safari 突发队列可能在未回收完成的情况下灌满/卡住驱动）。
4. **逐帧诊断日志**：`tx_eth()` 对前 96 个数据帧打印 `wifi: tx #N begin len ... type ... dst ... tid ... key ...` 与 `wifi: tx #N done`（`lx_log(6, ...)`，在日志中前缀为 `dwifi/ath12k:` 或 `dwifi:`；搜索 `tx #` 即可）。用于判断卡死发生在 `g_ops->tx()` 内部（只有 begin）还是返回之后（有 done）还是固件异步崩溃；若日志没出现则回退在 `nw_wifi_tx()` 加同款日志。
5. **建议同时保留的排查点**：
   - 若日志显示 `tx #N done` 但随后挂掉：重点看 `ath12k_dp_tx`/firmware RDDM 与恢复路径（`hp.big_next` 恢复时的小块 free-list 校验、MHI 重置竞态）；必要时先临时禁用 `tx_eth` 的 `len>=400` `msleep` pace（`dadawifi_tx_pace=0`）做对照。
   - 若卡死在 `g_ops->tx()` 内：在 `ath12k_dp_tx` 入口/出口加最小日志或检查 `ath12k_mac_op_tx` 对 `info->control.hw_key`/`ctl->sta` 的处理，并与 K90 `lx_ethernet_send` 逐字段对比。

**Mac 产物要求**：按 wip8 同一套方式重建 `ath12k.o` + arm64 wip11 内核，**不改图形/显示参数和源码**；用成功态 pref ramdisk（`e6207a99…`）和与 `pref-wifi.bin` 相同的 806 B 无蓝牙 cmdline 封装 WiFi-only 载荷（建议命名 `macos-build/dada97i-k90stack-fb120-pref-wip11-wifi.bin`），并回读校验 kernel/ramdisk/cmdline 哈希。Windows 收到后冷启动，连接 WiFi + 打开 Safari，抓 `win-tools/logs/wip11-wifi/` 完整日志并按 `tx #` 与 `RDDM/PANIC` 判读。蓝牙 `bluetoothd` synthetic job 和基带/电话/短信仍待 WiFi 稳定后继续。

## 8. 2026-12-23 决策：停止 V97i 旧 WiFi 栈小补丁，改为整套迁移

用户明确指出：之前已经要求一次性完整迁移 K90/已验证驱动栈，不能再把 WiFi 降级成 wip8/wip11 这种小补丁和参数测试。

- **已证伪/作废的路线**：`wip8`（手工 802.11 TX + `hp.big_next`）后 Safari 仍触发固件 RDDM；`dadawifi_tx_pace=0` 只让第一次 RDDM 后能恢复并自动重连，Safari 重试仍再次重启（见 `PROGRESS.md` 2026-12-23 10:03）。`wip11` 的 `hw_key_idx`/`info->band` 经核对是无效改动，**不要再编译 wip11 WiFi 补丁**。V97i 固定提交 `f6bf561` 的 `src/nw_sta.c` 是旧测试 station，上游 UniXNU/Ath12kWifi 已将其退役并迁移到 mainline cfg80211/mac80211 + wpa_supplicant 2.12（提交 `7a70ef0`，后续 `a42666a`/`299e948` 等；README 与设备反馈确认 WPA2 traffic）。
- **Mac 唯一任务（整套迁移，不再在旧栈上调参数/打补丁）**：将小米 15 K90 直连成功态内核中的 V97i 旧 WiFi 栈整体替换为**完整的已验证无线栈**，二选一但必须在一次 Mac 构建中完整落盘：
  1. **优先：迁移到 UniXNU/Ath12kWifi 主线栈**（当前 GitHub `main`，含 `nw_mainline.c`、`nw_netdev.c`、cfg80211/mac80211、wpa_supplicant 控制端与新的 `nw_abi`）。保留 V97i/小米 15 的 peach 平台部分：`hakios_dada_wifi.c` 的 PCIe/MHI/QMI/固件文件映射（`amss20.bin`、`bd_o3.elf`、`regdb_xiaomi.bin`）、`mk-ath12k.sh` 的 peach 修正（QCC2072 兼容、`features/nm_modem/credits/ocpr/cbc/ltr` 等）以及成功态 GPU/显示/ramdisk；按新 `include/nw_abi.h` 补齐平台钩子（`now_ns/boottime_ns/busy_delay_us/preempt_disable/preempt_enable`、`nw_wifi_irq_mode/pending/poll/wait_ms`、`rx_flush/rx_packet/rx_packet_ex/link_update`、`nw_wifi_power/teardown_pending` 等）并适配 `redwood_net`/`redwood_sta` 与 supplicant 控制通道；不要让旧 `nw_sta.c` 继续作为数据路径。
  2. **或：整套移植 K90 `wifi/lx` + `annibale_apple80211`/`annibale_net` 已验证 WiFi 栈**，同时保留小米 15 自己的 WiFi 固件/BDF/regdb/校准与 peach 平台初始化；绝不能使用 K90 的 modem/EFS 或 WiFi 板级文件。
- **禁止事项**：不得再以“先出一版带日志的 nw_sta/参数补丁试试”作为交付；不得改图形/显示参数；不得刷写 EFS/LUN5/modem 分区。
- **验收**：Mac 产出完整的整套迁移内核与 WiFi 载荷（保持 pref ramdisk 成功态偏好与 K90 GPU 栈不变），Windows 只需做一次启动验证：连 WiFi 后打开 Safari/网页不出现 `MHI_CB_EE_RDDM`、能正常获取 IP/加载网页且不复位；通过后再继续 BT `bluetoothd` synthetic job 与基带/电话/短信。

## 9. 2026-12-23 wip12 主线无线栈整套迁移交付（Mac 已完成构建，待 Windows 真机验收）

Mac 已按 §8 优先路线完成 UniXNU/Ath12kWifi mainline 整套迁移，保留成功态 pref ramdisk 的偏好与 K90 GPU/显示栈、全部成功态 GPU/显示/音频 cmdline，不改 GPU/显示源码，不刷 EFS/LUN5/modem。产物如下（**均未真机验证**，Mac 无手机连接）：

### 9.1 内核（wip12）

- 以 `Ath12kWifi` mainline（HEAD `aa9a1b0`）替换旧 V97i `ath12k.o`：`mac-kit-wifi-mainline/build_ath12k.py` 以 `arm64-apple-ios16.5` + `-mkernel` 编译 128 个对象，`ld -r -arch arm64` 生成 `ath12k.o` 1,634,000 B，SHA-256 `4612c5fa9c8cc4953cb999613583b4737ff79f788d5657058159610b9d12c3ef`；链接进 `k90-full/work/wip-dada-k90`，`build-wip12.log` exit 0。
- 最终内核：`k90-full/work/wip-dada-k90/BUILD/obj/DEVELOPMENT_ARM64_BCM2837/mach.development.bcm2837`，19,570,920 B，SHA-256 `b5c9dc30a6a0a6ed4856284f61874ec2b97e96dd09df95f1be3acd210894c0b5`。内核含 `nw_mainline.c`/`nw_netdev.c`/cfg80211/mac80211、完整新 `nw_abi` 钩子（`now_ns/boottime_ns/busy_delay_us/preempt_disable/preempt_enable`、`nw_wifi_set_platform`、`nw_wifi_irq_mode/poll`、`nw_wifi_power/teardown_pending`、`nw_wifi_scan_frequencies/channels_get`、`nw_wifi_control_*`）与 `org.unixnu.wifi.control` 内核控制 socket（`CTL_FLAG_PRIVILEGED | CTL_FLAG_REG_EXTENDED`，256K/512K，attach/receive/writable/getopt/transport 全部实现）。
- peach 平台 overlay（`mac-kit-wifi-mainline/peach_overlay.py`）：QCC2072 PCI ID `0x110e`、RX ring 512/128、MHI shutdown flush、GCC hot reset `0x1e40304`、external sleep clock、关闭 host on-demand TLV 0x33、`features`/`nm_modem` hooks、AUX ucode 非致命、QDSS + OL CPR、board fallback `bdwlan.e%02x`/`bdwlan.elf`/`bdwlan%02x.e%02x`、hw_mode hook、board MAC、vdev settle+coex、skip NSS、idle_ps、SAR、passive scan、vc mode 0x9a、HTC credits cap、WMI coex cmd。旧 `mk-ath12k.sh` 的 CBC 默认 `no_cbc=1`（成功态实际跳过 CBC）与 mainline 一致；MLO host cap 已由 mainline 新判断覆盖。
- 平台适配：`hakios_dada_wifi.c`/`hakios_dada_wlan.c` 按新 ABI 更新结构与钩子；持续轮询（`nw_wifi_irq_mode(0)`，无真实 MSI）、driver main loop 监听 control wake 标志、`stage>=4` 视为 ready；`bt_hci()` 默认波特率改为 115200（peach 实测，3M 需显式 `bt_baud=3000000`）。
- APFS synthetic jobs：`jobs.h`/`apfs_vfsops.c`/`apfs_vnops.c` 支持 `dadawifi>=4` 合成 `/System/Library/LaunchDaemons/org.unixnu.wifi.supplicant.plist`、`dadabt>=4` 合成 `com.apple.bluetoothd.plist`、`bb=1 && mpss_probe=5` 补 `/private/preboot` 的 redwood 链接、`dada_cc=1 && dada=1` 合成 4 个 CommCenter jobs；已存在真实文件不覆盖。

### 9.2 用户态 supplicant 与 ramdisk

- 主线 wpa_supplicant 经 CLT clang + 本机 iPhoneOS26.0 SDK 构建为 arm64e：`mac-kit-wifi-mainline/supplicant-stage/unixnu-wpa_supplicant`，918,208 B，SHA-256 `18b3c3e2b0ba73d12eceb5a92e3a046079542c0282b41a59bf3827da86946c60`；ad-hoc `codesign` pagesize 4096，Identifier `org.unixnu.wifi.supplicant`，CDHash `e0d0c0e16136a23f67eb5ccc389cc96c53a15214`，仅依赖 `/usr/lib/libSystem.B.dylib`；入口参数 `-Dsheng -ien0 -c/redwood/etc/wifi/wpa_supplicant.conf -q -s`，KeepAlive 3 秒（driver 启动前连接失败会由 launchd 重试）。
- `mac-kit-bb-pref/build_ramdisks_wifi.py` 从成功态 pref ramdisk 派生（保留原条目/模式/属主与 CA 偏好，新文件互相独立，回读校验哈希/模式一致）：
  - `out/ramdisk-k90stack-pref-wifi-mainline.apfs`：72,392,704 B，SHA-256 `8f1deacb70a0a221cc74f0bdba5dcf7de570a1cbef88e7b517d4def8e5b03c3f`（848 项，WiFi-only，新增 `/redwood/bin/unixnu-wpa_supplicant`、`/redwood/etc/wifi/`、`/redwood/etc/wifi/wpa_supplicant.conf`）。
  - `out/ramdisk-k90stack-pref-wifi-mainline-bt-bb.apfs`：219,635,712 B，SHA-256 `abbf9304c0e9bb8cde3e0e350de4dfdef3da9068766657ccfc02a4b257945494`（896 项，在既有 wip10 BT+BB 增量上叠加 supplicant）。

### 9.3 新载荷（均从成功态 `backup-k90stack-success-20261222/dada97i-k90stack-fb120-pref.bin` SHA-256 `6ac18454…` 派生，未覆盖旧文件）

- `macos-build/dada97i-k90stack-fb120-pref-wip12-wifi-mainline.bin`：91,964,552 B，SHA-256 `9b3a41f739de0ad9df0999aba5b8dd8b3ca573c34adc6a8739d29caf883aa1d5`，cmdline 806 B（与成功态一致：`dadawifi=4 dadawifi_swctrl=1 dadawifi_antshare=1 dadawifi_credits=1`，无 BT/BB，`bluetoothd` 保留在 `exec_deny`）；配 `ramdisk-k90stack-pref-wifi-mainline.apfs` + wip12 内核。
- `macos-build/dada97i-k90stack-fb120-pref-wip12-all-mainline.bin`：239,207,672 B，SHA-256 `faf2c0ba609f7f0b0115266c45620aea4b68afb5c8878f95ba237705be7bd923`，cmdline 922 B（+ loader 实测前缀 75 B = 997 B < 1024 B）：从 `exec_deny` 删 `bluetoothd`，追加 BT `dadabt=4 btnolpcore=1 dadabt_fake=0x2074,0x207d,0x2031,0x2024,0x204a` + BB `mpss_probe=5 bb=1 bb_efs=1 bb_ipa=1 dada_cc=1 dada_slot=1`；BT 默认 115200，无需再加 `bt_baud`；配 `ramdisk-k90stack-pref-wifi-mainline-bt-bb.apfs` + wip12 内核。
- 两份载荷均经 `build_payloads_wip12.py` XNUP 解包回读核验 kernel/ramdisk/cmdline 逐字节一致、boot-arg 键唯一、长度满足 `len(cmd)+91<1024`；保留成功态全部 GPU/显示/音频参数与 pref 偏好。

### 9.4 Windows 下一步验收

1. 用现有 `dada-usb-k90stack.img` 冷启动 `-wip12-wifi-mainline.bin`：连 WiFi 并打开 Safari/网页，检查日志 **无** `System error detected`/`MHI_CB_EE_RDDM`、无 panic/重启，能拿 IP（DHCP）、加载网页；日志应有 `org.unixnu.wifi.supplicant` job、`wifi control:` 统计与 mainline `nw_wifi` 日志；注意 supplicant 可能先失败重试数秒属预期。
2. WiFi 验收通过后再测 `-wip12-all-mainline.bin`：抓 `org.unixnu.wifi.supplicant`/`wifi control:`/`bt:`/`bt_hci`/`bluetoothd`/BlueTool/`mpss-m1`/D97/QMI/CommCenter 日志，验证 BT bluetoothd synthetic job、基带注册/SIM/数据/通话/短信，并核对 EFS/LUN5 零改写。
3. 若失败，回退 `backup-k90stack-success-20261222/dada97i-k90stack-fb120-pref.bin`（成功态 GPU/显示不变），把完整日志交给 Mac 修复。未验证风险：control socket 回调与 launchd synthetic plist 实际读取、supplicant arm64e ad-hoc 签名信任与控制通道连接时序、mainline 无 CBC 行为、RDDM/stuck 恢复循环差异均需真机日志确认。
