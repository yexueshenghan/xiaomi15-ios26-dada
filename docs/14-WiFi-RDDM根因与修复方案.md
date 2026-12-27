# 14 — WiFi 固件 RDDM / Safari 卡死根因与修复方案

> 2026-12-22 21:00 Windows/Claude。基于诊断载荷 `dada97i-k90stack-fb120-pref-diag.bin` 的真机结果（`win-tools/logs/k90stack-diag-safari-2058.log`）。图形设置未改；本文件只涉及 WiFi 数据路径与 DMA 分配器。

## 1. 结论

1. **上次 Safari“卡死”不是偶发，也不是 Safari/GPU 问题**：打开 Safari 后 WiFi 固件进入 `MHI_CB_EE_RDDM`（固件自身崩溃），驱动进入恢复流程重新分配 DMA 时，在 `hp_alloc` 读已释放 DMA 块里被固件写坏的 free-list next 指针触发 kernel data abort（`Kernel data abort at pc 0xfffffff00749dfa0`，`_hp_alloc+0x68`，`lr=_plat_dma_alloc+0x20`）。旧内核因此返回加载器，屏幕看起来卡死。
2. **WiFi 固件崩溃的触发点稳定复现**：诊断日志里两次 RDDM 都紧跟在 `dwlan: tx arp op=1 192.168.1.12 -> 192.168.1.1` 之后，且第一次在 `MobileSafari` 启动/网络活动时发生；DHCP（`dwlan: tx/rx dhcp ... yiaddr=192.168.1.12`）能拿到地址，但第一帧 ARP（42 字节短以太网帧）发出去后固件即 RDDM。也就是用户看到的“Safari 不卡死了但 WiFi 连上没网”。
3. **根因（最可能，直接对应 K90 已知问题）**：V97i 的 `current/wifi/nw_sta.c:tx_eth()` 把以太网帧用 `IEEE80211_TX_CTL_HW_80211_ENCAP` 交给固件，让固件做 Ethernet→802.11 封装；但 WCN7850/peach 这一代 ath12k Wi-Fi 7 固件不支持 Ethernet offload（无 `WMI_TLV_SERVICE_ETH_OFFLOAD`，发送描述符的封装方式来自接口 bank 而非逐帧），K90 的 `lx_80211.c` 注释明确记录硬件会把以太网头当 802.11 头解释，K90 因此改为在主机侧按 mac80211 方式组装 802.11 数据帧（QoS data + LLC/SNAP + 受保护位 + `hw_key`）。V97i 的 `nw_sta.c` 仍走以太网卸载路径，大帧/DHCP 碰巧能走通，短 ARP 帧触发固件异常/RDDM。
4. **修复分两部分**（均需 Mac 重编内核）：
   - **A. 主机侧 802.11 数据帧封装**（修固件 RDDM / 上网）：改写 `nw_sta.c` 的 `tx_eth()`，不再设 `IEEE80211_TX_CTL_HW_80211_ENCAP`，按 K90 `lx_ethernet_send()` 构造 802.11 QoS Data 帧；`nw_sta_ready()` 里 `g_vif->offload_flags` 改为 0（不用固件 Ethernet offload）。同时 `ctl.sta` 一律传 AP 的 `C.sta`（广播帧也一样）。
   - **B. DMA heap 防崩溃**（修恢复路径 panic）：`hakios_dada_wifi.c` 的 `hp_alloc/hp_free` 对大块（>=4KB，包括 MHI 512 KiB 缓冲）的 free-list next 指针改存内核侧 `hp.big_next[]`（不再放在固件可写的 DMA 块里），并对小块的 free-list 指针做范围/对齐校验；这样即使固件再次 RDDM，驱动也能安全恢复并打印 `rddm_scan` 原因，不再 kernel panic。

## 2. 诊断证据（`k90stack-diag-safari-2058.log`）

诊断载荷 `dada97i-k90stack-fb120-pref-diag.bin` 只把 `hp_alloc` 的 `cbz`（free list 为空才 bump）改成无条件 `b` 跳到 bump 分支，从而在恢复时跳过被污染的 DMA 空闲链表复用（短期会泄漏 DMA 堆，但足以让系统不 panic、抓取日志）：

- 启动后 WiFi 正常扫描/关联/WPA2 握手：`wifi: connected`，DHCP 成功：`dwlan: tx dhcp type=1 ...` → `dwlan: rx dhcp type=5 xid=... yiaddr=192.168.1.12`，en0 IPv6 DAD 开始/完成。
- 第一次 RDDM：`MobileSafari[369]` 启动附近，`dwifi/ath12k: System error detected` → `MHI_CB_EE_RDDM` → `reset starting`；3 秒后 `rddm_scan` 输出 `ExIPC: Exception recieved tid=1a inst=0 cause=600a` 等字符串。
- 驱动恢复成功：`wifi: firmware restarted: the interface is up again, scanning`，随后第二次 `wifi: connected`。
- 第二次 RDDM：紧跟在 `dwlan: tx arp op=1 192.168.1.12 -> 192.168.1.1` 后（重复同一触发点）。
- 整个诊断启动没有 kernel panic，但 Safari 无法上网（ARP/TX 失败，固件崩溃恢复循环）。

## 3. 已准备的 Mac 修补包

目录：`D:\Xiaomi15-iOS26-Handoff\mac-kit-wifi-fix\`

- `patches-nw_sta.diff` / `patched/nw_sta.c`：`current/wifi/nw_sta.c` 的 `tx_eth()` 改为手工组装 802.11 数据帧（同 K90 `lx_ethernet_send`），`nw_sta_ready()` 的 `offload_flags` 归零。
- `patches-hakios_dada_wifi.diff` / `patched/hakios_dada_wifi.c`：`hp_alloc/hp_free` 大块 free-list 侧表 `hp.big_next` + 合法性校验，避免 RDDM 恢复 panic。
- `README-MAC-WIFI.md`：Mac 侧重编步骤。

**Mac 侧下一步**：在现有 `wip-dada-k90` 树中应用上述两份补丁；按 V97i 的 WiFi 对象构建方式重建 `ath12k.o`（包含新的 `nw_sta.o`），重新链接 `mach.development.bcm2837`（或新 payload）。Windows 侧会用 `scripts/repack_xnup.py` 把新内核与成功态 ramdisk（`backup-k90stack-success-20261222/ramdisk-k90stack-pref.apfs`）重新封成新载荷冷启动测试。

测试判据：
1. 启动后 WiFi 连接、DHCP 得到 IPv4；
2. 打开 Safari/访问网页时不再出现 `MHI_CB_EE_RDDM`（或至少不再因 `hp_alloc` panic）；
3. `dwlan: tx arp` 正常发送且能收到 ARP 回复，Safari 能加载网页。

## 4. 后续蜂窝（流量网络）路线

- 当前 K90 直连栈内核保留的是 V97i 基带栈（`HakiosBaseband.cpp` + `hakios_nx789j_modem.c` + `hakios_bb_qmux.c`），V97i 报告 `dada-port97i` 只做到 MPSS 661ms 就绪、55 服务、主卡会话 READY，**未注册、无数据**，默认启动参数甚至未启用 `bb/modem` 诊断（所以 SIM 不显示）。
- K90 与小米 15 同为 SM8750 内置 Snapdragon X80，K90 v0.3.4 已实现 5G/LT 数据、通话、短信；路线是：将 K90 最新 `annibale_modem*`/`AnnibaleBaseband*`/IPA/CommCenter 客户端栈按小米 15 的 `modem_a` 固件分区与设备树适配进内核，并在 ramdisk 加入 K90 的 CommCenter 注入库/偏好（不刷写 modem/EFS，只读启动）。这是比 WiFi 更大的独立工程，WiFi 修复验证后继续。
