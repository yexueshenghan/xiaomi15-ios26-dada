# 09 — K90 驱动研究与 Windows 离线可行方案

> 2026-12-22 13:55 起，Claude 记录。约束：**电脑保持 Windows，不切 Mac；手机充电期间不操作设备、不切系统。**

## 1. 资料来源（已下载到本机）

- `D:\workspace\Claude\tools\downloads\k90\k90-top.tar.gz` → `hackios-redmi-k90-annibale-main/`（iola1999/hackios-redmi-k90-annibale，main）
- `D:\workspace\Claude\tools\downloads\k90\k90-userland.tar.gz` → `hackios-xnu-userland-k90-port/`（`k90-port`）
- `D:\workspace\Claude\tools\downloads\k90\k90-kernel.tar.gz` → `hackios-xnu-kernel-k90-port/`（`k90-port`，只含改动文件 332 个，不含完整 XNU）
- 我方 V97i 源码：`D:\workspace\Claude\tools\downloads\xiaomi15-repo-src\src\xiaomi15-dada-ios26-main\`

## 2. 两套图形栈对比

| | 小米 15 V97i（本机 payload） | 红米 K90（annibale） |
|---|---|---|
| 内核 GPU 驱动 | RedMagic 系 `hakios_dada_gpu.c` / `RedwoodGPU.cpo` | `xnu/files/bsd/dev/adreno8/*`（自有 adreno8 驱动 + SMMU/BO） |
| 用户态 Metal | `RedwoodMetal.bundle/RedwoodMetal` 插件（AdrenoMetal 前端 + metal2vulkan） | `AnnibaleMetal`（`tools/userland-driver/annibalemetal_*.inc`） |
| 着色器/后端 | `libvulkan_freedreno.dylib` = **Turnip，Mesa 26.2.0-devel (git-f0fe4767b2)**（RedMagic `mesa-gpu` 构建） | `libannibaleair.dylib` = AIR→NIR→Gallium freedreno ir3，Mesa 26.2.5 + `tools/mesa/rebase-26/` 补丁 |
| 实测性能（K90 文档 2026-11-05 对照） | 翻页 ~50–57fps（Turnip 路线） | 翻页 100–104fps（直连路线） |

K90 文档明确：两条路径同机对比，Turnip+metal2vulkan 比直连慢约一半；整栈替换需要把 `adreno8` 内核驱动 + AnnibaleMetal + libannibaleair 移植到 dada 并重新链接内核（必须 Mac 工具链，当前用户要求只用 Windows，不做）。

## 3. K90 在 Adreno 830 上的关键图形修复（按可否 Windows-only 应用分类）

### 3.1 已验证可免重编应用：`FD_DEV_FEATURES` 设备属性

K90 `tools/mesa/rebase-26/0004-a830-no-early-preamble.patch`、`0006-a830-no-fs-tex-prefetch.patch` 修改 `freedreno_devices.py` 中 A830（`0x44050001`，a8xx_gen1）条目：

- `has_fs_tex_prefetch = False`：K90 实测 A830 上片段纹理预取读数为 0。QuartzCore 的 `glass_background_no_bleed_lph`（texture 4 / sampler 1）预取距离场全为 0 → 玻璃片段全部被丢弃（Dock/搜索栏玻璃消失）。上游 Mesa 26.2.5 对 A830 仍为 `True`（只对 A810、a8xx_gen2 关）。
- `has_early_preamble = False`：K90 实测开启时 bindless fb-read 的绘制会挂住 GPU（CP 完成、HLSQ 一直忙）。

我方 `libvulkan_freedreno.dylib` 二进制含 `FD_DEV_FEATURES` 解析函数（字符串在文件偏移 ~0x4c2d1c 附近，支持字段 `has_fs_tex_prefetch`、`has_early_preamble` 等），Mesa 支持 `FD_DEV_FEATURES=name=val:name=val` 运行时覆盖。通过 `caenv=` 注入后，日志确认 `redwood26: caenv: FD_DEV_FEATURES=has_fs_tex_prefetch=0:has_early_preamble=0` 出现在 backboardd 等 4 个进程。

**已上机结果（`fdprop-1342.log`）**：用户反馈“这次有部分图标正常，但仍有图标不显示；抖动仍然有”。说明该修复方向有部分效果（图标），未解决全部。

### 3.2 二进制分析发现：`gpu-rs-sync` 默认关闭（可免重编）

我方 `RedwoodMetal` 插件二进制（文件偏移 0xa9e10–0xa9e90）对 `NATIVE_METAL_RS_SYNC_WAIT` 的处理：

- `bootArgSet("gpu-rs-sync=1")` 为真 → `setenv("NATIVE_METAL_RS_SYNC_WAIT", "1", 1)`；
- 否则执行 `bootArgSet("gpu-rs-sync=0")`，并把 `NATIVE_METAL_RS_SYNC_WAIT` 设为 `"0"`（覆盖标志取决于是否有 `gpu-rs-sync=0`）。

结论：**当前 V97i 载荷没有 `gpu-rs-sync=1`，RS 同步默认是关的。**

对比红魔 NX789J `docs_scanout_sync_t121.md`：trial-121 根治锁屏/多任务黑带锯齿撕裂靠的正是“仅 backboardd 且 nativePresentation 命令缓冲 `encodeDrain + wait`”；关闭时 `fStatStale=31–40`、驱动 ~6.0ms/帧、等待 GPU ~2.5ms；开启后 `fStatStale=0/0`、驱动 1.6–2.6ms、等待 GPU 0–3µs、60–72fps。我方 fixed-pipe0 日志同样是驱动 ~7ms/帧、等待 GPU 1.5–4ms，且内核侧 `MiniIOSurfaceSetKernelUse` 已有（V97i 已含 t121 内核部分），缺的正是前端同步开关。

**新载荷（已构建，未上机）**：`macos-build/dada97i-dsu-fixed-pipe0-fdprop-rsync.bin` = fixed-pipe0 优化全开 + `caenv=FD_DEV_FEATURES=has_fs_tex_prefetch=0:has_early_preamble=0` + `gpu-rs-sync=1`；cmdline 781→860，SHA256 `88cd56e74abaf9e4a9aeba88d041368a5ba5055a054e9e448ca9d63b16f72b45`。

### 3.3 需要重编 Turnip/内核才可移植的 K90 修复（Windows 不能直接编）

K90 `rebase-26/` 中与 A830/ir3 正确性相关、可能影响我方 Turnip 的补丁（我方 Turnip 基于更早的 Mesa 26.2.0-devel，预计未含）：

| K90 补丁 | 作用 | 对我方 Turnip 相关性 |
|---|---|---|
| `0018-ir3-alias-relative-and-fsat` | ir3 输出优化：相对常量不并入 alias.rt；fsat 只对浮点 cat2/cat3 合并 | ir3 编译器共用；误编译可导致输出颜色/组件错误 |
| `0035-ir3-skip-unassigned-outputs` | `ir3_find_output()` 跳过空槽（binning 移除 varying 后 slot 0 冲突） | 可导致文字/图标空白（K90 G39 PiliPlus） |
| `0037-ir3-uclz` | ir3 后端支持 `nir_op_uclz` | AIR 路径用得多；Turnip 走 SPIR-V，相关性待查 |
| `0016-nir-lower-fb-read-zero-layer` | 单层 2D fb-read 的 layer 固定为 0，避免读未初始化 VPC 寄存器 | 主要是 Gallium fb-read 路径；Turnip 的 fb fetch 路径不同，相关性待查 |
| `0022-ir3-fixed-workgroup-fits` | 计算着色器寄存器占用按整工作组限制 | 少数 compute shader；先放低优先级 |
| `0005/0009/0010/0011/0013/0019/0021/0024...` | Gallium fd6/freedreno 资源、shadow、UBO/纹理槽、崩溃降级等 | 属 Gallium，不适用于 Turnip；可借鉴思路 |
| `0004-turnip-msm-darwin` | Turnip 在 Darwin 经 annibale-drm 访问内核 | 我方已有 RedwoodGPU 对应实现，不适用 |

### 3.4 K90 其它相关发现（供参考）

- **图标偏色/空白（G22）**：iconservicesagent 通过 `MTLTextureDescriptor.swizzle` 为单/双通道遮罩指定含 `Zero` 的通道重映射；驱动根纹理/导入纹理未传 swizzle 且 `air_metal_texture` 用非零判断导致退回默认映射。我方 Turnip/m2v 对 Zero swizzle 的实现需核查（无运行时开关）。
- **瞬态黑帧/横带（MISC-7/8）**：① SMMU 页表槽位 1024 上限导致大块（12–29MiB 模糊缓冲）分配失败 → 多任务中部横带；② 计算核转换清掉 3D batch 脏位 → 图标图集拉伸与交替闪烁（`0019`）；③ 尾部空纹理槽残留旧描述符 → 黑边；④ RowJob 脏行序号。这类问题部分可能在我方栈同样存在（日志 `native-metal: texture layouts are DroidVM's linear ones (block-compressed formats; for mat 204 first)` 是唯一 `problem:` 行，值得继续追）。
- **K90 已知未解**：Safari 多标签概览/部分 3D 场景偶现显示异常、桌面天气小组件、G43 墙纸内容分析 SMMU 故障等；说明“换整套 K90 栈”也不能保证 100% 干净。

## 4. Windows-only 下一步候选（按优先级）

0. **Mac 一次性构建包（2026-12-22 14:15 已就绪）**：`D:\Xiaomi15-iOS26-Handoff\mac-kit-k90-turnip\`
   - 内容：`mesa-k90fix-src.tar.gz`（Mesa 85fda3b + `mesa-85fda3b-dada.patch` + K90 `rebase-26` 的 `0004/0006/0016/0018/0022/0035/0037`，Windows 上逐条 `git apply` 验证 `rc=0`）、`NativeAdrenoABI.h`（DAL 128-buffer 版）、`build_turnip_k90fix.sh`（只编 `libvulkan_freedreno.dylib`，arm64e iOS 26，Xcode + meson/ninja/bison/flex，无 Rust/Docker）、`README-MAC.md`、`patches/`。
   - 流程：Mac 上 `./build_turnip_k90fix.sh` → `out-k90fix/libvulkan_freedreno.dylib` 回传 Windows → 替换 payload ramdisk 里的 `RedwoodMetal.bundle/libvulkan_freedreno.dylib` → 冷启动（优化开关保持全开）。
   - 范围：这是把 K90 的 Mesa/ir3 驱动修复移植进现有 GPU2/Turnip 栈；K90 整套直连栈（内核 `adreno8` + `AnnibaleMetal` + `libannibaleair`）与 dada 内核/显示驱动是两套实现，需要合并内核源码（含 K90 `xnu26/patches` 与 dada `xnu-12377.121.6-dada.patch` + `v97i-from-base.patch`），不是一次编译能完成，未放入一次性包；K90 源码已下载在 `D:\workspace\Claude\tools\downloads\k90\`。

1. **`fdprop-rsync` 载荷**（已构建）：手机充好电后冷启动测试，重点看驱动耗时/等待 GPU 是否降到 ~2ms/0µs、`fStatStale`、滑动是否还“变窄变宽”，以及图标。
2. 若 rsync 无效：继续用 `caenv=FD_DEV_FEATURES=...` 尝试其它设备属性（仅 K90 有依据的才有意义，目前只有这两项）；以及插件自带 kill-switch 单个验证（但禁止再关 `m2v-dyn-fb`，它会丢液态玻璃）。
3. 若仍无效：Windows 能做的只剩 ramdisk 文件级/启动参数级调整；K90 的 ir3 编译器补丁必须重编 `libvulkan_freedreno.dylib`（需 Mac/其他构建环境），在当前“保持 Windows”约束下暂不执行。
4. 可继续离线：分析 `native-metal: texture layouts are DroidVM's linear ones` 的触发纹理（mat 204）与图标/毛玻璃是否相关；检查 `/private/var` 下 PosterBoard backdrop role 0 posters 是否导致默认壁纸黑。

## 5. 本机当前状态（截至 2026-12-22 13:55）

- 手机：用户拿去充电，未操作；上次运行 `fixed-pipe0-fdprop`（`running 0 0`）。
- Windows 端：已产出 `dada97i-dsu-fixed-pipe0-fdprop-rsync.bin`，未 stage/未重启手机。
- 相关日志：`win-tools/logs/fdprop-1342.log`、`win-tools/logs/fixed-pipe0-after-scroll-1257.log`、`win-tools/logs/manual-fixed-pipe0-reboot-1334.log`。
