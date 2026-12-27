# 换电脑 / 新环境恢复开发手册（RESUME-ON-NEW-MAC）

> 适用版本：**`v0.35i`（2026-12-27）**
> 目标：在一台全新的 Mac（或任何有 Xcode/CLT 的 macOS）上，从本仓库 + 上游公开仓库 **100% 复现**
> `v0.35i` 内核、用户态组件与 96 MiB `boot_b` 镜像，并可让新电脑上的 AI Agent 无缝接力开发。
>
> 所有路径中的 `<HOME>` 指当前 macOS 用户主目录（如 `<HOME>`），
> `<WORKSPACE>` 指放置本仓库的目录，`<K90>` 指本手册推荐的 `k90-full` 目录（§4）。

---

## 0. 总览：v0.35i 由什么组成

| 组成部分 | 产物 | 大小 | SHA-256 | 来源 |
|---|---|---:|---|---|
| 内核 | `mach.development.bcm2837` | 19,740,928 B | `15b9e842a51a6ca7c4b40c637a4058a2f5d1cc7f2d6b0e19bac681ac4e3b8b24` | `patches/kernel-v97i-to-wip35i-full.diff` 应用于 `xnu-dada-v97i` |
| ramdisk（APFS） | `ramdisk.apfs`（卷名 `redwood`） | 73,199,616 B | `846b7ecf91712c00aca1b6bc3ff4e326454369f6199b1577b29f5e67d55e501e` | 基线 ramdisk（可从 Release 载荷中提取）+ 替换用户态二进制 |
| cmdline | 656 B（含结尾 NUL） | 656 B | `00cfbc4043afe0ec8a4bc998752f1a040c63527b1d9009fa7aa9bb1a5c1eddc5` | 基线载荷中的 boot-args |
| XNUP 载荷 | `wip35i-audio-final.bin` | 92,941,304 B | `ad6ed2fac89a19fdcefbce145fa8ceb03fe86e4d92e034e7698c1f4e0952bc94` | `mkpayload.py`（kernel + ramdisk + cmdline） |
| 双系统 `boot_b` 镜像 | `dada-boot-b-ios-wip35i-apfs-24mhz-audio-v4.img` | 100,663,296 B（96 MiB） | `aef583565f0a1220a1c6b7eb38d90f75604f8798a4d6acb0c2de17f1e051b9a8` | `scripts/mk_boot_b_img.py`（或 `pack_wip34i_boot_b.py`） |
| loader 镜像 | `dada-menu-loader-v4.img` | 2,256,896 B | `64f47db8f143196af76228a37be2c6994dcf250d5bf1253efd29f3cb09551ea4` | `sources/dada-menu-v4/` 编译出的 `loader-dada-menu.efi`（SHA-256 `7bd73996…`） |
| USB 引导器 | `dada-usb-k90stack.img` | 2,240,512 B | `bedfffb1a505a9268a4359be2042ccef816db27f55075320e54831c38fa53b01` | `scripts/patch_loader.py`（原版 `dada-usb.img` + `dada92.efi`） |

XNUP 内部布局（16 字节步进）：

```text
offset 32        kernel   19,740,928 B  sha256 15b9e842…  (pad16 = 8)
offset 19,740,984 ramdisk 73,199,616 B sha256 846b7ecf…  (pad16 = 0)
offset 92,940,624 cmdline 656 B         sha256 00cfbc40…  (pad16 = 0)
offset 92,941,280 24 字节全零终止符
file total       92,941,304 B
```

---

## 1. 上游仓库与精确 commit

| 仓库 | 分支 / tag | 精确 commit | 用途 |
|---|---|---|---|
| `https://github.com/apple-oss-distributions/xnu` | tag `xnu-12377.121.6` | `ac9718fb1af618d5ce8678d0dc6e8a58f252216f` | Apple 内核源码基线 |
| `https://github.com/1xmxl/xiaomi15-dada-ios26` | 默认分支 | `315daab663589217f69016b93d41d48fe842f46a` | `base-dada/`（HakiOS dida 源码快照）+ `current/v97i-from-base.patch` + `tools/prepare_v97i.py` |
| `https://github.com/superboyyy/hakios-arm64e-dada` | 历史基线快照 | `f1ae906fcc43ba8f763663257724ba938fb820ab` | `base-dada/` 的上游（已包含在 `xiaomi15-dada-ios26` 内） |
| `https://github.com/iola1999/hackios-xnu-kernel` | `k90-port` | `e39199a5dfb9c5777d8d75b21d2375db83d5c065` | `xnu26/` 构建脚本（`build-macos.sh`/`env-macos.sh`/`deps-macos.sh`）、`xnuloader/mkpayload.py`、`xnuloader/mkidentity.py`、`prebuilt/avb/avbtool.py`、`prebuilt/uefi/mkbootimg.py`、`tools/mk-ath12k.sh`（`ath12k.o` 来源） |
| `https://github.com/iola1999/hackios-xnu-userland` | `k90-port` | `59b3bdde7aea556b401a0c230d8cf8a411ec2535` | `tools/apfs/{mkapfs.py,apfs.py}`（ramdisk 打包/读取）、AnnibaleMetal / `libannibaleair` 等用户态构建 |
| `https://github.com/iola1999/hackios-redmi-k90-annibale` | `main` | `6df923abf29ebeaeb20c72d51a78b56e6a418cf5` | 上游文档/工具（可选） |
| `https://github.com/UniXNU/Ath12kWifi` | 固定树 | `1846d2db2bc0adba9ce5a3de7283a958544ef94c`（mainline 更新到 `aa9a1b0`） | 内核 Wi-Fi `ath12k.o`（`NO_WIFI=1` 时直接使用已有对象，见 §6） |

> 说明：这 6 个仓库的某些 commit 在 2026-12-27 抓取；若上游分支已前进，可用 `git log` 找到包含对应提交的分支，或直接 checkout 上述 commit 校验。
> `patches/kernel-v97i-to-wip35i-full.diff` 是相对 **`xnu-dada-v97i`**（= Apple `xnu-12377.121.6` + `xiaomi15-dada-ios26` 的 V97i 准备结果）的**完整增量**，包含 K90 驱动合并与后续全部内核改动（wip1–wip35c），因此**不需要**再逐条应用 `patches/milestones/*`（它们仅作历史记录与审计用途）。

---

## 2. 环境要求

| 项目 | 要求 | 说明 |
|---|---|---|
| macOS | 26.x（本机验证：macOS 26.7.2 / Xcode CLT 26.x） | 内核用 Apple clang/ld 构建 arm64e |
| Xcode / CLT | `xcrun clang`、`ld`、`codesign` 可用；`iPhoneOS26.0.sdk`（或 Xcode 内 iOS 26 SDK） | 无 Xcode.app 时可用 CLT + `xybp888/iOS-SDKs` 的 `iPhoneOS26.0.sdk`（本机即此方案） |
| Python | 3.9+（含标准库 `plistlib`/`zlib`/`struct`） | `mkapfs.py`、`apfs.py`、`mkpayload.py`、打包脚本 |
| GNU make | `/usr/bin/make`（3.81） | 必须显式 `MAKE=/usr/bin/make`（本机无 `gmake`） |
| Docker | 可选 | 仅 `dada-menu-v4`/UEFI 用 `hakios-uefi:latest` 镜像时；也可本地 `clang --target=aarch64-unknown-windows` + `lld-link` |
| 其他 | Git；可选的 `adb`/`fastboot`（仅真机验证需要） | `adb`/`fastboot` 只从 Google 官方 Platform-Tools 获取 |
| SDK 路径 | `<HOME>/ios26-dada-work/iPhoneOS-SDKs/iPhoneOS26.0.sdk` | 来自 `xybp888/iOS-SDKs` 的 sparse-clone（约 128 MB pack） |
| 内核依赖 | `xnu26/deps-macos.sh --stage1` → `exporthdrs installhdrs` → `--stage2` 生成的 `xnu-deps/26/`（含 `sdk/iPhoneOS.sdk`、`build/libfirehose_kernel.a`、`libpthread_kext.a`） | 与 `hackios-xnu-kernel` README §1 一致 |
| 系统卷素材 | `ios26-src/rootfs/`（由你合法获取的 iOS 26.6.2 23G90 系统卷提取，`hackios-xnu-userland/ios26/fetch.sh` 可生成） | 重建 ramdisk 的 FeatureFlags/LaunchDaemons 时需要；不随仓库分发 |

> ⚠️ 本手册**不会**要求你刷写手机；真机验证步骤见 §10 与 `AGENTS.md` 规则 4。

---

## 3. 推荐的目录布局（与原开发机一致）

```text
<HOME>/ios26-dada-work/
├── xiaomi15-dada-ios26/                 # 1xmxl/xiaomi15-dada-ios26 @ 315daab
├── iPhoneOS-SDKs/
│   └── iPhoneOS26.0.sdk/                # xybp888/iOS-SDKs（或 Xcode 内 SDK）
├── ios26-src/rootfs/                    # 从自己的 iOS 26.6.2 23G90 系统卷提取
├── k90-full/
│   ├── hackios-xnu-kernel-k90-port/     # iola1999/hackios-xnu-kernel @ e39199a
│   ├── hackios-xnu-userland-k90-port/   # iola1999/hackios-xnu-userland @ 59b3bdd
│   ├── hackios-redmi-k90-annibale-main/ # iola1999/hackios-redmi-k90-annibale @ 6df923a
│   ├── deps/26/                         # xnu26 deps-macos.sh 生成（sdk + build）
│   ├── build/kernel-root-dada/xnu26/    # 从 hackios-xnu-kernel/xnu26 复制（见 §5.2）
│   ├── xnu-clean/                       # Apple xnu-12377.121.6 干净树
│   └── work/
│       ├── xnu-dada-v97i/               # prepare_v97i.py 生成
│       └── wip-dada-k90/                # 应用完整补丁后的 v0.35i 内核源码树
└── <WORKSPACE>/Xiaomi15-iOS26-Handoff/github-repo/   # 本仓库
```

也可以放在任意位置，只需在本手册命令中替换对应路径变量：

```bash
export HOME_DIR="$HOME"
export WORK="$HOME_DIR/ios26-dada-work"
export K90="$WORK/k90-full"
export SDK="$WORK/iPhoneOS-SDKs/iPhoneOS26.0.sdk"
export REPO="$HOME_DIR/Xiaomi15-iOS26-Handoff/github-repo"   # 改成你的本仓库路径
```

---

## 4. 第 1 步：准备上游 SDK 与依赖

```bash
# 1) 取 iPhoneOS26.0.sdk（若已有 Xcode 内含 iOS 26 SDK 可跳过）
#    xybp888/iOS-SDKs 用 sparse-checkout 只取 iPhoneOS26.0.sdk 即可
mkdir -p "$WORK/iPhoneOS-SDKs"

# 2) 内核依赖（与 hackios-xnu-kernel README §1 一致）
cd "$K90/hackios-xnu-kernel-k90-port"
bash xnu26/deps-macos.sh --stage1
bash xnu26/build-macos.sh exporthdrs installhdrs
bash xnu26/deps-macos.sh --stage2
# 结果在 hackios-xnu-kernel-k90-port/xnu-deps/26/，复制/链接为 $K90/deps/26（或直接设 XNU26_DEPS 指向它）
```

> 注意：本仓库的 `xnu-dada-v97i` 是「给定内核树」而非 K90 上游 `apply.sh` 生成的树；`build-macos.sh` 里的
> `xnu/files` 与 `xnu26/files` 同步只针对 K90 树，对我们为空目录（已把 K90 文件合并进补丁）。

---

## 5. 第 2 步：复现 `wip-dada-k90` 内核源码树

### 5.1 生成 `xnu-dada-v97i`

```bash
cd "$WORK/xiaomi15-dada-ios26"
git -c core.autocrlf=false clone --depth 1 --branch xnu-12377.121.6 \
  https://github.com/apple-oss-distributions/xnu.git "$K90/xnu-clean"
python3 tools/prepare_v97i.py "$K90/xnu-clean" "$K90/work/xnu-dada-v97i"
python3 tools/prepare_v97i.py "$K90/work/xnu-dada-v97i"   # 只做校验（可选）
```

`prepare_v97i.py` 依次应用 `base-dada/kernel/xnu-12377.121.6-dada.patch` 和 `current/v97i-from-base.patch`，并安装 HFS 与 V64 兼容代码，校验 175 个文件。

### 5.2 准备 `build/kernel-root-dada`

```bash
mkdir -p "$K90/build/kernel-root-dada"
cp -R "$K90/hackios-xnu-kernel-k90-port/xnu26" "$K90/build/kernel-root-dada/xnu26"
mkdir -p "$K90/build/kernel-root-dada/xnu/files" "$K90/build/kernel-root-dada/xnu26/files"
# 若需要重新生成 ath12k.o（可选）：把 K90 的 xnu-deps/build/ath12k/out/ath12k.o 复制过来
# （1,634,000 B，SHA-256 4612c5fa9c8cc4953cb999613583b4737ff79f788d5657058159610b9d12c3ef）
mkdir -p "$K90/build/kernel-root-dada/xnu-deps/build/ath12k/out"
cp "$K90/hackios-xnu-kernel-k90-port/xnu-deps/build/ath12k/out/ath12k.o" \
   "$K90/build/kernel-root-dada/xnu-deps/build/ath12k/out/" 2>/dev/null || true
```

### 5.3 应用完整补丁得到 `wip-dada-k90`

```bash
cp -R "$K90/work/xnu-dada-v97i" "$K90/work/wip-dada-k90"
cd "$K90/work/wip-dada-k90"
patch -p1 --batch --forward < "$REPO/patches/kernel-v97i-to-wip35i-full.diff"
```

- 补丁约 **4.97 MiB**，涉及 **357 个文件**（78 个修改 + 280 个新增；`diff -ruN` 已排除 `BUILD/`、`.git/`、`*.o`、`*.a`、`*.d`、`*.macho`、`*.bin`、`*.dylib`、`*.so`、`*.img`、`*.apfs`、`*.xnup` 等编译产物，**0 个 Binary files**）。
- 补丁头为 `a/... b/...`，可用 `patch -p1` 或 `git apply`（需在 git 树中）。
- 预期 `patch` 退出码为 0、无 `.rej`；`osfmk/arm64/loader_return.c.orig` 是源码树自带的备份文件（补丁新增），不是 reject。

### 5.4 校验补丁完整性

本仓库出包时做过如下验证：把 `patches/kernel-v97i-to-wip35i-full.diff` 应用到一个全新的 `xnu-dada-v97i` 副本，
再与原始 `wip-dada-k90`（排除 `BUILD/` 与编译产物）用 `diff -rq` 比较，结果为 **0 差异**（357 个文件全部重放成功）。

在新电脑上可复跑（可选）：

```bash
cp -R "$K90/work/xnu-dada-v97i" /tmp/xnu-patch-test
cd /tmp/xnu-patch-test
patch -p1 --batch --forward < "$REPO/patches/kernel-v97i-to-wip35i-full.diff"
diff -rq --exclude=BUILD --exclude=.git --exclude='*.o' --exclude='*.a' --exclude='*.d' \
  --exclude='*.macho' --exclude='*.bin' --exclude='*.dylib' --exclude='*.so' \
  --exclude='__pycache__' --exclude='*.pyc' --exclude='*.dSYM' --exclude='*.img' \
  --exclude='*.apfs' --exclude='*.xnup' --exclude='*.png' --exclude='*.jpg' \
  /tmp/xnu-patch-test "$K90/work/wip-dada-k90"
rm -rf /tmp/xnu-patch-test
```

（若你的 `wip-dada-k90` 是刚用补丁生成的，这一步验证的是 `patch` 可重放性与无遗漏文件。）

---

## 6. 第 3 步：编译内核

```bash
cd "$K90"
MAKE=/usr/bin/make NO_WIFI=1 \
  XNU26_SRC="$K90/work/wip-dada-k90" \
  XNU26_DEPS="$K90/deps/26" \
  bash "$K90/build/kernel-root-dada/xnu26/build-macos.sh" \
  > /tmp/wip35i-kernel-build.log 2>&1
echo "EXIT=$?"
```

- `NO_WIFI=1` 只跳过 `tools/mk-ath12k.sh` 的自动重编；若 `$K90/build/kernel-root-dada/xnu-deps/build/ath12k/out/ath12k.o` 存在，仍会被链接（无该对象则内核将没有 Wi-Fi）。
- 首次全量编译约 936 个对象；增量修改只需重编改动文件后重新链接。
- 产物：

```text
$K90/work/wip-dada-k90/BUILD/obj/DEVELOPMENT_ARM64_BCM2837/mach.development.bcm2837
大小：19,740,928 B
SHA-256：15b9e842a51a6ca7c4b40c637a4058a2f5d1cc7f2d6b0e19bac681ac4e3b8b24
```

- 自检：

```bash
K="$K90/work/wip-dada-k90/BUILD/obj/DEVELOPMENT_ARM64_BCM2837/mach.development.bcm2837"
file "$K"                                 # Mach-O 64-bit executable arm64
nm "$K" | grep -E '_annibale_timebase_scale_125|_dada_fast_user_time|_adreno8_init|_AnnibaleGPUStart|_nw_wifi_start'
strings "$K" | grep -qx arm64e
shasum -a 256 "$K"
```

- 可复现性说明：`build-macos.sh` 用固定的 `KERNEL_BUILD_DATE` / `KERNEL_BUILDER` / `KERNEL_UUID` 常量来让字节可复现；若你改了源码或使用不同 Xcode 版本，大小/哈希可能不同，功能验证以符号与实机日志为准。本次 19,740,928 B 的哈希对应 `wip35c` 的 24 MHz 内核（`wip35d–wip35i` 均复用未重编）。

---

## 7. 第 4 步：编译用户态组件

### 7.1 `libredwood_torch.dylib`

```bash
cd "$REPO/sources/redwood-torch-dylib"
xcrun --sdk "$SDK" clang -arch arm64e -miphoneos-version-min=16.0 -dynamiclib -O2 -Wall -Wextra \
  -install_name /redwood/lib/libredwood_torch.dylib -framework CoreFoundation \
  redwood_torch_dylib.c -o libredwood_torch.dylib
codesign --force --sign - --timestamp=none libredwood_torch.dylib
shasum -a 256 libredwood_torch.dylib
```

- 预期：**89,104 B**，SHA-256 `d68c51729ee1aa999d1873f179efca5d71bb750ae629149d261a5aecafa0ec4b`（同一 SDK/工具链可逐字节复现，见 `PROGRESS.md` 2026-12-27 09:45 记录）。
- 输出文件名必须是 `libredwood_torch.dylib`（`codesign` 以文件名作为 Identifier）。
- 源码已包含 wip35d/f 的全部修复：FigFlashlight 调用方隔离、`AudioRemixSessionManager` bypass、麦克风源发布与单麦能力保护。

### 7.2 `RedwoodAudio`（CoreAudio HAL 插件）

```bash
cd "$REPO/sources/redwood-audio-plugin"
xcrun --sdk "$SDK" clang -target arm64e-apple-ios26.0 -isysroot "$SDK" -O1 -c \
  audio_plugin.c -o audio_plugin.o -I.
# 链接（bundle，依赖 CoreFoundation + libSystem）：
xcrun --sdk "$SDK" clang -target arm64e-apple-ios26.0 -isysroot "$SDK" \
  -bundle -Wl,-undefined,dynamic_lookup -framework CoreFoundation -lSystem \
  audio_plugin.o -o RedwoodAudio
codesign -f -s - -i RedwoodAudio RedwoodAudio
file RedwoodAudio && otool -L RedwoodAudio
```

- 预期形态：`Mach-O 64-bit bundle arm64e`，Identifier=`RedwoodAudio`（ad-hoc），导出 `_RedwoodAudio_Create`，依赖 `CoreFoundation`（5026.5.4）与 `libSystem`（1356.0.0），`LC_BUILD_VERSION minos 26.0 sdk 26.5`。
- 原构建机使用了「打补丁 tbd 的 stub sysroot」把 `CoreFoundation`/`libSystem` 的 current version 固定为上表值（本机无 26.5 SDK）；若用标准 `iPhoneOS26.0.sdk` 直接链接，版本号可能不同（功能等价），哈希也会不同（原产物：**88,000 B**，SHA-256 `debb8e4c70a8eb0082e8eca4b18248048cce0307c1c716d1b009323989583e7e`）。
- 源码为 wip35a 版（听筒 Receiver 设备 / 路由 / 麦克风防削波），**不含** wip35g 的调试日志（wip35i 复用 wip35a）。

### 7.3 `dada-menu-v4`（OLED 亮屏图形开机菜单）

```bash
cd "$REPO/sources/dada-menu-v4"
./build.sh        # Docker hakios-uefi:latest，或本地 clang --target=aarch64-unknown-windows + lld-link
shasum -a 256 loader-dada-menu.efi
```

- 预期：`loader-dada-menu.efi` **132,608 B**，SHA-256 `7bd7399690805abf9a20c8c18e826020f2210ceff21664f6376034d8b437a303`。
- 编译参数：`--target=aarch64-unknown-windows -ffreestanding ... -DPAYLOAD_BASE=0xA8000000ULL -DPAYLOAD_MAX_SIZE=0x10000000ULL`，链接 `/subsystem:efi_application /entry:efi_main /nodefaultlib /base:0xA1000000`。
- 源文件：`loader.c` + `dada_menu.inc` + `efi.h` + `identity.h` + `ui_font_private.h`（后两者为原构建环境随附头文件，已一并放入本目录）。
- **loader 镜像 `dada-menu-loader-v4.img`**（2,256,896 B，`64f47db8…`）是 `ANDROID!` boot v4 镜像，其 gzip 压缩的 kernel 区解压后，`loader-dada-menu.efi` 位于 **blob 偏移 `0x3000d0`**（其后是 966,281 B 的 DTB）。重建方式：
  1. 以已验证的 `dada-menu-loader-v4.img` 为底（保留 BootShim/UEFI FD/DTB 不变）；
  2. 解压 kernel 区 → 将 `[0x3000d0 .. 0x3000d0+len(efi))` 替换为新 `loader-dada-menu.efi`（原 EFI 长度 132,608 B 固定）→ 重新 gzip（`compresslevel=6` 等）并附加原 DTB；
  3. 用 K90 仓库的 `prebuilt/uefi/mkbootimg.py --header_version 4` 重新打包（`rsize` 保持原镜像值）。
  （`scripts/patch_loader.py` 是同类操作的参考实现，但它针对固定长度 89,600 B 的 `dada92.efi`。）

### 7.4 Wi-Fi supplicant（`bin/unixnu-wpa_supplicant`，可选）

- ramdisk 内的 `bin/unixnu-wpa_supplicant`（918,208 B，`18b3c3e2…`）来自 `mac-kit-wifi-mainline`（上游 `Ath12kWifi` 的 wpa_supplicant 构建，arm64e）。**v0.35i 不要求重编它**；如要重编，用 Upstream `Ath12kWifi` + `mac-kit-wifi-mainline` 的 `supplicant-build` 流程（本仓库不包含该源码）。
- `/etc/wifi/wpa_supplicant.conf` 只有 `ap_scan=1` 与注释，不含任何网络/密码（SSID 来自内核 `wifi.standing`）。

---

## 8. 第 5 步：重建 ramdisk 与 XNUP 载荷

### 8.1 从 Release 载荷提取基线 ramdisk / cmdline / kernel

在没有原始 `ramdisk-root` 目录的新电脑上，最稳妥的方式是从已发布的 `wip35i-audio-final.bin` 提取：

```python
#!/usr/bin/env python3
import struct, sys, hashlib
data = open(sys.argv[1], "rb").read()
assert data[:4] == b"XNUP"
body = data[8:]
p = 0
while p + 24 <= len(body):
    name = body[p:p+16].split(b"\0")[0].decode()
    if not name:
        break
    size = struct.unpack_from("<I", body, p + 16)[0]
    off = 8 + p + 24
    out = {"kernel": "/tmp/wip35i-kernel.macho", "ramdisk": "/tmp/wip35i-ramdisk.apfs",
           "cmdline": "/tmp/wip35i-cmdline.bin"}[name]
    open(out, "wb").write(data[off:off+size])
    print(name, size, hashlib.sha256(data[off:off+size]).hexdigest())
    p += 24 + ((size + 15) & ~15)
```

（在 Linux 上也可用 katomic/mkpayload 的解析规则；16 字节步进如上。）

### 8.2 解包 APFS ramdisk 为目录（可选，只在要改 ramdisk 内容时）

```python
#!/usr/bin/env python3
# 用 userland 的 apfs.py 读卷（<USERLAND>/tools/apfs/apfs.py）
import sys, os
sys.path.insert(0, sys.argv[1])          # 指向 hackios-xnu-userland-k90-port/tools/apfs
import apfs
c = apfs.Container("/tmp/wip35i-ramdisk.apfs")
v = apfs.pick_volume(c, None)            # 卷名 redwood
out = "/tmp/wip35i-ramdisk-root"
for p, name, fid, dt in apfs.walk(v, apfs.ROOT_DIR_INO_NUM, ""):
    ino = v.inode(fid); dst = out + p
    if dt == 4:
        os.makedirs(dst, exist_ok=True)
    elif dt == 10:
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        try: os.symlink(ino.contents().decode("utf-8", "replace"), dst)
        except FileExistsError: pass
    else:
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        open(dst, "wb").write(ino.contents())
c.close()
print("extracted to", out)
```

- 原构建机使用 manifest（每行 `mode\tuid\tgid\tpath`，共 942 行：861 文件 / 52 目录 / 29 符号链接）配合 `mkapfs.py` 重建；若没有原 manifest，可用解包目录按同样格式生成（注意保留 `/sbin/init` 0755、`/lib/RedwoodAudio.driver/RedwoodAudio` 0775 等权限）。

### 8.3 替换用户态二进制并用 `mkapfs.py` 重建 ramdisk

```bash
USERLAND="$K90/hackios-xnu-userland-k90-port"
MKAPFS="$USERLAND/tools/apfs/mkapfs.py"

cp "$REPO/sources/redwood-torch-dylib/libredwood_torch.dylib" \
   /tmp/wip35i-ramdisk-root/lib/libredwood_torch.dylib
chmod 755 /tmp/wip35i-ramdisk-root/lib/libredwood_torch.dylib
cp "$REPO/sources/redwood-audio-plugin/RedwoodAudio" \
   /tmp/wip35i-ramdisk-root/lib/RedwoodAudio.driver/RedwoodAudio
chmod 775 /tmp/wip35i-ramdisk-root/lib/RedwoodAudio.driver/RedwoodAudio

python3 "$MKAPFS" -z --plain fw --slack 256 \
  -o /tmp/wip35i-ramdisk-new.apfs \
  "redwood=/tmp/wip35i-ramdisk-root,manifest=/tmp/wip35i-ramdisk.manifest"
```

- `mkapfs.py -z --plain fw --slack 256` 是 52 GiB APFS 时代使用的打包参数；原 ramdisk = 73,199,616 B（17,871 块 × 4096，256 free），哈希 `846b7ecf…` 取决于目录/清单/UUID 等，重建后请用 `apfs.py cat` 核对关键文件：
  `lib/libredwood_torch.dylib` `d68c5172…`、`lib/RedwoodAudio.driver/RedwoodAudio` `debb8e4c…`、`LaunchDaemons/com.apple.airplayd.plist` `f67097fc…`、`LaunchDaemons/org.unixnu.wifi.supplicant.plist` `f524c9eb…`、`xpc/launchd.plist` `e7c69274…`、`etc/wifi/wpa_supplicant.conf`（67 B，仅 `ap_scan=1`）。

### 8.4 用 `mkpayload.py` 打包 XNUP

```bash
MKPAYLOAD="$K90/hackios-xnu-kernel-k90-port/xnuloader/mkpayload.py"
CMDLINE=$(tr -d '\0' < /tmp/wip35i-cmdline.bin)
python3 "$MKPAYLOAD" -o /tmp/wip35i-audio-final.bin \
  kernel="$K90/work/wip-dada-k90/BUILD/obj/DEVELOPMENT_ARM64_BCM2837/mach.development.bcm2837" \
  ramdisk=/tmp/wip35i-ramdisk.apfs \
  --cmdline "$CMDLINE"
shasum -a 256 /tmp/wip35i-audio-final.bin
```

- 原 cmdline（656 B，含结尾 NUL，SHA-256 `00cfbc40…`）：
  `cpus=8 hv_wdt_pet=1 rootdev=md0 launchd_unsecure_cache=1 ufs=2 dadatouch=1 dadabuttons=1 caenv=CA_DISABLE_INLINE_SDFS=1 dada_rpmh=1 dadacpu=3 adsp=1 dadaadsp=1 dadagauge=1 dadaamp=1 dadaaudio=2 dadamic=3 dadawifi=4 dadawifi_swctrl=1 dadawifi_antshare=1 dadawifi_credits=1 exec_deny=PerfPowerServices,nearbyd,spaceattributiond,gpsd,AssetCacheLocatorService,powerlogHelperd,analyticsd bootcpu=2 dadahaptic=1 dada=1 dadacpu_profile=2 epoch=1797309520 vm_compression_limit=262144 psci_idle=2 core0_idle=2 dadabt=4 btnolpcore=1 ufs_native=1 ufs_write=1 var_fs=apfs gpu_recover=1 torch=3 torch_max_s=120 mpss_probe=5 bb=1 bb_efs=1 bb_ipa=1 dada_cc=1 dada_slot=1`
- 预期：文件大小 92,941,304 B，SHA-256 `ad6ed2fa…`（若 ramdisk 重建后的 UUID/块布局不同，哈希可能不同，但三段内容应逐字节等于输入）。
- 自检：用 `apfs.py cat` 与 `parse_payload` 仿真确认 kernel/ramdisk/cmdline 三段、16 字节步进、`pad16`、24 字节零终止符均正确（`scripts/pack_wip34i_boot_b.py` 内含 `parse_payload` 仿真实现）。

---

## 9. 第 6 步：构建并校验 96 MiB `boot_b` 镜像

### 9.1 两种脚本

**方式 1（从 loader 镜像 + XNUP 载荷全新构建，使用 avbtool 计算 AVB0/AVBf）**

```bash
AVBTOOL="$K90/hackios-xnu-kernel-k90-port/prebuilt/avb/avbtool.py"
LOADER_IMG=/path/to/dada-menu-loader-v4.img   # Release 资产（2,256,896 B，64f47db8…）
python3 "$REPO/scripts/mk_boot_b_img.py" \
  --loader-img "$LOADER_IMG" \
  --payload /tmp/wip35i-audio-final.bin \
  --avbtool "$AVBTOOL" \
  -o /tmp/dada-boot-b-ios-wip35i-apfs-24mhz-audio-v4.img
```

（`mk_boot_b_img.py` 会按固定 salt/rollback index/os_version 生成 AVB0 与 AVBf；若 `--loader-img` 未指定，默认取脚本同目录的 `dada-menu-loader-v4.img`。）

**方式 2（复用已验证镜像的 loader 区 + AVBf 页脚，仅替换载荷并逐项校验）**

```bash
python3 "$REPO/scripts/pack_wip34i_boot_b.py" \
  --template /path/to/dada-menu-loader-v4.img \
  --payload /tmp/wip35i-audio-final.bin \
  -o /tmp/dada-boot-b-ios-wip35i.img
```

> 注意：`pack_wip34i_boot_b.py` 的 `--template` 必须是**已带 AVBf 的 96 MiB 镜像**（例如 wip34i 或 wip35i 的 `dada-boot-b-*.img`）；若只有 2.15 MiB 的 `dada-menu-loader-v4.img`，请用方式 1（`mk_boot_b_img.py`）。

### 9.2 预期结果与校验项

- 文件大小 **100,663,296 B（96.0 MiB）**，SHA-256 `aef583565f0a1220a1c6b7eb38d90f75604f8798a4d6acb0c2de17f1e051b9a8`（方式 1 实测可逐字节复现黄金镜像，见 2026-12-27 15:02 记录）。
- 布局：`[0..0x400000)` = loader 镜像（2,248,704 B，`ANDROID!` v4，`os_version=0x1e0001a8`）+ `AVB0` vbmeta（@0x225000，0x280 B）+ 零填充；`[0x400000..0x5ca2bf8)` = XNUP 载荷（92,941,304 B）；余下到 `0x5ffffc0` 全零；最后 64 B 为 `AVBf` 页脚（v1.0，`original_image_size=0x225000`，`vbmeta_offset=0x225000`，`vbmeta_size=0x280`）。
- AVB0 hash descriptor：`partition=boot`，SHA-256，salt `3ea8e88c…`，`sha256(salt || img[0:0x225000])` 必须等于 descriptor digest。
- 脚本会打印 `FINAL: ALL PASS`；确认 `AVB HASH CHECK: MATCH` 与 `parse_payload` 的 `ended=1 bad=0 p==pend`。

---

## 10. 第 7 步：真机验证（可选，需你本人操作）

⚠️ 以下操作涉及手机；执行前阅读 `AGENTS.md` 规则 3/4，并确认你接受风险。

完整冷启动序列（`oem stop` 后直接 `oem run` 不会刷新屏幕）：

```bash
# 手机在 Android：
adb reboot bootloader
fastboot boot dada-usb-k90stack.img
# 等 fastboot getvar product 显示 xnuloader
fastboot stage wip35i-audio-final.bin
fastboot oem run
# 约 60–120 秒后看桌面；抓日志：
fastboot oem log
fastboot get_staged /tmp/boot.log
```

验收关键字：

- `dada-swift-clock: rc=0 status=2 hz=24000000`
- `daudio: ... 0 underruns, 0 overflows`
- `dada slot: boot_a=... boot_b=...`、`var_fs=apfs: ... mounted native writable APFS`
- `wifi: loaded standing network "<SSID>" ... dwlan: join finished: result=0`（仅当 `/private/var` 中已有保存的网络）
- 0 panic / 0 SSR；`EFS LUN5 CLEAN`

---

## 11. 把本仓库交给新电脑上的 AI Agent

新电脑上的 Agent 只需读 **四个文件** 即可无缝接力：

1. `AGENTS.md`（强制规则：实时写 `PROGRESS.md`、危险操作先确认、只从原始来源下载、冷启动坑）
2. `PROGRESS.md`（最新状态 + 完整时间线，包含所有失败尝试）
3. `ROADMAP.md`（P1/P2/P3 待办与已有线索）
4. `docs/RESUME-ON-NEW-MAC.md`（本文件）

可直接把下面的开场白交给新 Agent：

```text
你在接手一个小米 15（dada）运行 iOS 26.6.2（23G90）的项目，当前基线 v0.35i（2026-12-27）。
请先按顺序完整阅读：AGENTS.md → PROGRESS.md → ROADMAP.md → docs/RESUME-ON-NEW-MAC.md。
规则：
- 任何步骤完成后立即更新 PROGRESS.md（顶部“最新状态”+ 时间线末尾），失败尝试也要记。
- 不要执行 fastboot oem lock；不要升级 HyperOS 4；写分区/清数据/重装 DSU/切换载荷前先征得我确认。
- 不执行 git push / gh release create，除非我明确确认。
- 实验一律生成新文件名变体，不覆盖黄金基线 backup-wip35i-*。
- 每步完成后告诉我：做了什么、结果、证据路径、下一步。
当前待办见 ROADMAP.md 的 P1（王者荣耀画面渲染[修前先要我的录屏]、系统占用/发热/耗电优化、锁屏密码与屏下指纹、隔空投送、Apple ID/App Store）。
```

此外，把本仓库和 Release 资产（`/tmp/github-release-v0.35i/` 或 GitHub Release 下载件）放到新电脑上即可；`PROGRESS.md` 中提到的旧日志路径在新电脑上不存在，属于预期（历史证据只在原工作区保留）。

---

## 12. 已知可复现性偏差与排错

| 现象 | 原因 / 处理 |
|---|---|
| 内核哈希与 `15b9e842…` 不同 | 不同 Xcode/clang 版本、修改过源码、或 `KERNEL_BUILD_DATE`/`KERNEL_UUID` 被覆盖。核对 `strings`/`nm` 与实机日志即可；不要盲目刷机验证 |
| `dylib`/`RedwoodAudio` 哈希不同 | 不同 SDK/Xcode、`codesign` UUID、或未使用 stub sysroot。用 `file`/`otool -L`/`codesign -dv` 核对形态 |
| `mkapfs.py` 重建的 ramdisk 哈希不同 | APFS 卷 UUID/元数据/块分配差异，属正常；用 `apfs.py cat` 核对关键文件哈希即可 |
| 内核没有 Wi-Fi | `NO_WIFI=1` 时未放置 `xnu-deps/build/ath12k/out/ath12k.o`；见 §5.2 |
| `patch` 报 hunk failed | 确认 `xnu-dada-v97i` 是由 `1xmxl/xiaomi15-dada-ios26@315daab` 的 `prepare_v97i.py` 生成（175 文件校验通过），且使用 `patch -p1`（补丁头为 `a/` `b/`） |
| 新 Mac 没有 `xcrun --sdk iphoneos` | 用 CLT + `iPhoneOS26.0.sdk` 的 `-isysroot`/`--sdk` 绝对路径（与原构建机相同） |
| `fastboot oem stop` 后 `oem run` 画面不刷新 | 必须完整冷启动（见 `AGENTS.md` 规则 4） |
| 刷 `boot_b` 后开机黑屏 | 检查是否用 `set_active b` 且 `boot_b` 镜像为 96 MiB、AVB0/AVBf 校验通过；回退：`fastboot set_active a`（或菜单 `[2]`） |

---

## 13. 历史补丁与文档索引

- `patches/milestones/`：
  - `20261222-k90stack-success/`：K90 参考内核补丁 36/38/63/66
  - `20261223-wip13-wifi-bt/`、`20261223-wip21b-hfs68g/`
  - `20261224-wip26-27-5g-qtee/`、`20261224-wip31-5g-volte/`、`20261224-dada-menu-v3/`
  - `20261225-wip34i-apfs-5g-volte/`（`wip34c/d/e/f/g/i-apfs.diff`）
  - `20261227-wip35i-24mhz-audio/`（`wip35a-audio-mic.diff`、`wip35a-audio-plugin.diff`、`wip35b`、`wip35c`、`wip35d/e/f-voicememo.diff`）
- `docs/08-当前进度-问题-方案-实验记录.md`：截至 wip35h 的完整实验记录（历史快照）。
- `docs/15-Mac端WiFi蓝牙蜂窝一并处理交接.md`：Wi-Fi/蓝牙/基带移植与 supplicant 构建背景。
- `docs/16-IPA开机自动拉装与本地安装说明.md`：通过 ramdisk `etc/rc.jobs` 自动拉装 IPA 的流程（早期 HFSX 基线的脚本参数需按 `var_fs=apfs` 调整）。
