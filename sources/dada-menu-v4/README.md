# dada-menu-v4 — OLED 亮屏图形开机菜单（AArch64 UEFI 应用）

UEFI 应用程序源码，配合 Mu-Silicium / xnuloader 在 `boot_b` 冷开机时点亮小米 15 OLED 背光并显示
8 秒图形菜单：

- `[1] Boot iOS 26`（默认，8 秒倒计时后自动选择）
- `[2] Reboot to Android (Slot A)` — 切换 A/B 槽位 GPT 并重启回原厂 Android（免电脑）
- `[3] USB Fastboot Debug` — 停在 xnuloader 等待 `fastboot stage` / `oem run`

控制：**音量下 / 音量上** 切换选项（选中即暂停倒计时），**电源键** 确认（带 800 ms 防开机抖动保护）。

## 文件

| 文件 | 说明 |
|---|---|
| `loader.c` | 修改后的 xnuloader 主程序（集成 dada 菜单、EL1 MMIO 映射点亮 OLED、UFS XNUP 加载、槽位维护） |
| `dada_menu.inc` | 菜单 UI、SPMI 按键、DPU/DSI0 背光唤醒（`DCS 0x51=800`）、A/B 槽位切换 |
| `efi.h` | 精简 UEFI 头（含 `GOP->blt` 原型） |
| `identity.h` | iOS 设备树身份数据（来自原构建环境的 `mkidentity.py` 生成结果） |
| `ui_font_private.h` | 2-bit 抗锯齿 UI/字体/图标绘制原语 |
| `build.sh` | 编译脚本（`--target=aarch64-unknown-windows` + `lld-link`） |

## 构建

```bash
./build.sh
# 产物 loader-dada-menu.efi，原构建：132,608 B，SHA-256 7bd73996…（实际哈希取决于工具链版本）
```

## loader 镜像

`dada-menu-loader-v4.img`（2,256,896 B，SHA-256 `64f47db8…`）是 `ANDROID!` boot v4 镜像，
其 kernel 区解压后 `loader-dada-menu.efi` 位于偏移 `0x3000d0`，随后是 DTB（966,281 B）。
完整重建说明见 `docs/RESUME-ON-NEW-MAC.md` §7.3。
