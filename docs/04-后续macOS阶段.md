# 04 · 后续 macOS 阶段：构建并启动 iOS 26

> 前提：Windows 阶段已完成 **Bootloader 解锁**，`fastboot getvar unlocked` 返回 `unlocked: yes`，Android 正常运行。
> 这一阶段在 **macOS + Xcode** 上做；Windows 无法完成 XNU 构建。

## 1. 需要准备

- macOS，安装 **Xcode**（作者验证 macOS 26.6 / Xcode 27.1 / Apple M5；命令行工具要可用）。
- **Docker Desktop**（构建 UEFI 镜像用）。
- Homebrew（可选，QEMU 等）。
- 磁盘：建议预留 **30 GB+**（iOS 26 IPSW 约 8–9 GB，解包/构建产物另算）。
- 网络：能访问 GitHub 与 Apple CDN；国内环境按用户习惯走系统代理。
- **iOS 26 IPSW**：从 Apple 官方下载，自行解出项目要的目录（仓库不含 Apple 文件）。

## 2. 取代码

```bash
git clone https://github.com/superboyyy/hakios-arm64e-dada.git
cd hakios-arm64e-dada/base
```

## 3. 构建内核

```bash
xnu/apply.sh
xnu-deps/setup.sh
./xnu-build.sh -j"$(sysctl -n hw.ncpu)" -k
```

注意：

- `-k` **必须加**；构建最后报 `check_all_exports` 之类的错误是正常的，内核此时已链接完成。看文件时间/大小，不要看 make 退出码。
- 仓库路径不要含空格。
- 产物路径类似：`xnu-src/xnu-12377.121.6/BUILD/obj/mach.development.bcm2837`（以脚本实际输出为准）。

## 4. 构建 loader + UEFI 启动镜像

```bash
tools/dada-build.sh loader
```

产物：`out/dada-usb.img`。

这一步会：

- 用 clang 交叉编译 `xnuloader`（EFI 应用）；
- 用 Docker 构建 UEFI（`uefi-dada/Dockerfile`），需要 Mu-Silicium 在 `~/dada-uefi-build`。

如果 Docker/Mu-Silicium 没准备好，先按 `uefi-dada/README.md` 和 `base/uefi/README.md` 配置。

## 5. 构建 iOS 用户态镜像

先把 iOS 26 IPSW 解到例如 `../ios26pro`，并按项目示例准备缓存目录：

```bash
cd userland
ADSP=1 REST=1 OSLOG="" IOS=../ios26pro ARCH=arm64e \
  CACHE=../ios26pro/23G90__iPhone18,1 RC=rc.launchd26.ca ./build.sh
```

产物一般包括：

- `userland/root.apfs`（小镜像，含 launchd 等）；
- `userland/system.apfs`（系统卷，装进 DSU）。

> `23G90__iPhone18,1` 是项目脚本里用的示例缓存名；实际以你下载的 IPSW 版本/机型目录为准。不要混用不同版本的 dyld cache 和系统镜像。

## 6. 把系统镜像装进手机的 DSU

手机在 Android、开 USB 调试：

```bash
tools/dada-dsu.sh install userland/system.apfs
```

它会：

- 把镜像补齐到默认 24 GiB 槽位并 gzip；
- 通过 adb 推到手机，调 Android 自带的 DSU 安装器；
- 安装完成后写 `logs/dsu-image.sums`；
- **不会启用 DSU**，所以 Android 仍正常启动。

撤销：设置 → 开发者选项 → DSU → 丢弃；或 DSU 通知里的“丢弃”。

> 注意：DSU 槽位默认为 24 GiB，会占用 userdata 空间；手机剩余空间要够。

## 7. 启动 iOS

```bash
tools/dada-cycle.sh        # Android -> bootloader -> fastboot boot out/dada-usb.img -> xnuloader
tools/dada-ios.sh ios 600  # 名字、运行秒数；默认带触摸/GPU/声音/蓝牙等参数
```

或直接用更底层的：

```bash
tools/dada-run.sh ios 600
```

想试 Wi‑Fi：把 `dadawifi=4` 放在 boot-args **最前面**（同名参数第一个生效）。默认不开 Wi‑Fi。

结束后手机自行重启回 Android；如果卡住，看 `02` 的回滚/复位说明（`fastboot oem hang` 可触发看门狗复位）。

## 8. 预期结果与限制

- 能进 iOS 26 主屏、触摸可用；
- GPU/Metal、扬声器、蓝牙、电量计可用；
- Wi‑Fi 不稳定；相机、基带、HDR 未开始；
- 每次运行有秒数预算；不是日常可用系统；
- App Store / Apple ID 登录**不要预期可用**（无 Secure Enclave）。

## 9. 常见问题

| 现象 | 处理 |
|---|---|
| 内核构建报错但产物存在 | 正常；确认 `mach.development.bcm2837` 的时间/大小 |
| `dada-build.sh loader` 失败 | 先确认 Docker 正在运行、`~/dada-uefi-build` 有 Mu-Silicium |
| `dada-dsu.sh install` 卡住 | 看手机 DSU 安装器通知；确认剩余空间、USB 连接 |
| `dada-cycle.sh` 找不到设备 | 确认已解锁、`fastboot devices` 能识别、loader 镜像路径对 |
| 启动后黑屏/重启 | 看 `logs/*.log`；先减少 boot-args，再逐项加回 |
| DSU 镜像校验失败 | 重新 `dada-dsu.sh install`，或 `dada-dsu.sh patch` 只传差异块 |

## 10. 与 Windows 阶段的边界

- Windows 阶段只做解锁与设备信息记录，**不要**在 Windows 上尝试构建 XNU/userland。
- macOS 阶段开始前，先读 Windows 阶段留下的 `logs/handoff-back.md`，确认系统版本/补丁/解锁状态。
- 如果 Windows 阶段为了解锁降级过系统，macOS 阶段仍以手机当前系统为准；DSU 安装不依赖具体 HyperOS 版本，但 loader/fastboot 依赖 BL 解锁。
