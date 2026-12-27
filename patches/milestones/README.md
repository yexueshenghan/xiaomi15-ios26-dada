# 阶段性补丁归档（milestones）

> **注意**：`patches/kernel-v97i-to-wip35i-full.diff` 是相对 `xnu-dada-v97i` 的**完整统一补丁**，
> 已包含下列所有阶段的全部内核源码改动；本目录仅用于历史审计、回溯与对照，**复现 v0.35i 不需要**逐条应用它们。
> 所有 `.diff` 文件已完成隐私脱敏（`<HOME>/`、`<WORKSPACE>/` 等占位符），原始行号与代码逻辑未变。

| 目录 | 阶段 | 内容 |
|---|---|---|
| `20261222-k90stack-success/` | K90 直连 GPU 栈首次启动（wip7） | 参考内核补丁 `36-cpuid`、`38-pmap`、`63-vm_dyld_pager`、`66-vm_shared_region`（来自 `iola1999/hackios-xnu-kernel` `k90-port` 的 `xnu26/patches`） |
| `20261223-wip13-wifi-bt/` | Wi-Fi + 蓝牙点亮 | `wip13.diff` |
| `20261223-wip21b-hfs68g/` | 52 GiB HFSX `/private/var` 扩容 + 持久化 | `wip21-init.diff`、`wip21-kernel.diff` |
| `20261224-wip26-27-5g-qtee/` | 5G SA/NSA + 只读 QTEE/CPFM | `wip26-kernel.diff`、`wip27-kernel.diff` |
| `20261224-wip31-5g-volte/` | VoLTE/VoNR 通话音频 + 秒挂断 | `wip31-bb-fix.diff` |
| `20261224-dada-menu-v3/` | OLED 菜单刷新 + 8 秒倒计时（loader） | `dada-menu-v3.diff` |
| `20261225-wip34i-apfs-5g-volte/` | 52 GiB 原生可写 APFS `/private/var` + 巨魔 + OLED 调光 | `wip34c-apfs.diff`、`wip34d-apfs.diff`、`wip34e-apfs.diff`、`wip34f-apfs.diff`、`wip34g-apfs.diff`、`wip34i-apfs.diff` |
| `20261227-wip35i-24mhz-audio/` | 24 MHz Mach 时基 + 外放/听筒/通话麦 + 语音备忘录探索 | `wip35a-audio-mic.diff`、`wip35a-audio-plugin.diff`、`wip35b-audio-mic.diff`、`wip35c-audio-24mhz.diff`、`wip35d-voicememo.diff`、`wip35e-voicememo.diff`、`wip35f-voicememo.diff` |

> `wip35g` / `wip35h`（语音备忘录调试版）未纳入 v0.35i 黄金基线；其源码与记录见 `PROGRESS.md` 与 `ROADMAP.md`。
