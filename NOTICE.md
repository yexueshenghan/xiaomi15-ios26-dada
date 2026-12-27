# Credits and upstream notices

This repository documents and redistributes (as source patches, scripts, notes
and Release binaries) the work of running native iOS 26.6.2 (23G90) on the
Xiaomi 15 (`dada`, Snapdragon 8 Elite / SM8750). It builds on the following
upstream projects; all upstream code and patches keep their own licenses.

## Upstream projects

- **`iola1999/hackios-redmi-k90-annibale`** (MIT) — REDMI K90 iOS 26 port,
  documentation and tooling; `docs/development.md` and the `k90auto` tools.
- **`iola1999/hackios-xnu-kernel`** (`k90-port` branch, commit `e39199a`) —
  XNU 12377 K90 port (APSL 2.0 and third-party notices, see its `LICENSE` /
  `NOTICES.md`), `xnu26/` build scripts (`build-macos.sh`, `env-macos.sh`,
  `deps-macos.sh`), `xnuloader/` (`mkpayload.py`, `mkidentity.py`,
  `mkxnuimg.py`, `ui_font_private.h`, `identity.h`), `prebuilt/avb/avbtool.py`,
  `prebuilt/uefi/mkbootimg.py`, `tools/mk-ath12k.sh` and the K90 drivers
  (`adreno8`, `AnnibaleGPU`, `MiniIOSurface*`, `MiniFramebuffer*`, etc.).
- **`iola1999/hackios-xnu-userland`** (`k90-port` branch, commit `59b3bdd`) —
  AnnibaleMetal / `libannibaleair` (Mesa 26.2.5 + K90 patches), iOS 26
  userland integration and `tools/apfs/` (`mkapfs.py`, `apfs.py`,
  `apfs_reader.py`, ...). MIT and upstream licenses.
- **`1xmxl/xiaomi15-dada-ios26`** (commit `315daab`) — Xiaomi 15 V97i kernel
  patches (`base-dada/kernel/xnu-12377.121.6-dada.patch`,
  `current/v97i-from-base.patch`), `tools/prepare_v97i.py`, and the
  `base-dada/` snapshot of **`superboyyy/hakios-arm64e-dada`** (commit
  `f1ae906`).
- **HakiOS** (`oosexgang/hakios-xnu-kernel`, APSL 2.0) — foundation of the
  dada port (EFI loader, build/flashing tools, userland).
- **UniXNU** (`UniXNU/UniXNU`, `UniXNU/Ath12kWifi` commit `1846d2db`) —
  NativeAdreno / NativeMetal, Ath12kWifi (mainline `aa9a1b0`), MHI boot,
  Snapdragon platform reference. `xnu/files/bsd/dev/mhi/mhi_boot.c` and
  `mhi_boot.h` are UniXNU MhiBoot (BSD-2-Clause-Patent); AWDL code in
  `ath12k.o` is BSD-2-Clause-Patent.
- **Data A Live** (`ShueiTsuki/data-a-live`) — reference for GPU, audio and CPU
  clocks of iOS on Snapdragon.
- **metal2vulkan** (`steelbrain/metal2vulkan`) — Metal-to-Vulkan translation.
- **Mesa** (Turnip / freedreno, Mesa 26.2.5 + `rebase-26` patches) — Vulkan
  driver used before and alongside the K90 direct stack.
- **Mu-Silicium / Project Silicium** and **`7Night-kqx/uefi-dada`** — UEFI
  firmware for `dada`.
- Linux `msm`, `ath12k` and `qcom` kernel drivers — public register layout /
  bring-up references; drivers here are written from public descriptions.
- **Apple XNU 12377.121.6 / iOS 26.6.2 (23G90)** — all Apple code and binaries
  remain under their respective licenses. This project does not include
  Apple's iOS system volume, IPSW, or proprietary firmware.

## Our components (MIT, see LICENSE)

- `sources/dada-menu-v4/` — `dada_menu.inc` (OLED boot menu, UFS payload
  loader, A/B slot switch, SPMI buttons, EL1 MMIO display wake) and the
  modified `loader.c` / `efi.h` built on the upstream xnuloader.
  `identity.h` and `ui_font_private.h` are build-time headers from the
  upstream xnuloader / V97i loader environment.
- `sources/redwood-torch-dylib/` — `redwood_torch_dylib.c`
  (`libredwood_torch.dylib`: FigFlashlight vendor isolation, AudioRemix
  bypass, microphone source publishing).
- `sources/redwood-audio-plugin/` — `audio_plugin.c`,
  `audio_plugin_codec.inc`, `audio_plugin_actuator.inc`, `redwood_audio.h`
  (CoreAudio HAL driver `RedwoodAudio`: speaker/receiver routing, microphone).
- `sources/android-to-ios-ksu/` — `switch_to_ios.sh` (Android KernelSU
  one-click slot B switch, uses the official `IBootControl` service).
- `scripts/` — `mk_boot_b_img.py`, `pack_wip34i_boot_b.py`, `repack_xnup.py`,
  `fix_ramdisk.py`, `patch_loader.py`, `install_dsu.py`, `boot_ios.py`.
- `patches/` — `kernel-v97i-to-wip35i-full.diff` (complete kernel source diff
  against the V97i tree) and `patches/milestones/` (historical per-stage
  patches). These contain GNU/Apple/K90-derived code under their licenses
  (APSL 2.0, BSD-3-Clause-Clear, MIT for libzbitmap/libdeflate, etc.).
- `docs/`, `README.md`, `ROADMAP.md`, `PROGRESS.md`, `AGENTS.md`.

## License notes for kernel components

- `xnu/`, `xnu26/` are derivative works of XNU and published under
  Apple Public Source License 2.0.
- `ath12k` + FreeBSD LinuxKPI: BSD-3-Clause-Clear / BSD-2-Clause (see upstream
  `NOTICES.md`).
- `libzbitmap` (Corellium LLC, MIT) and `libdeflate` 1.24 (Eric Biggers, MIT)
  are part of the K90 APFS implementation in the kernel.
- `prebuilt/avb/avbtool.py` — AOSP, Apache-2.0.
- `prebuilt/uefi/mkbootimg.py` — AOSP, Apache-2.0.

## Binary Release assets

Release assets (`dada-boot-b-ios-wip35i-*.img`, `wip35i-audio-final.bin`,
`dada-usb-k90stack.img`, `dada-menu-loader-v4.img`,
`android-to-ios-ksu-os3.0.307.tar.gz`) are built from the above open-source
projects combined with components derived from Apple's XNU / iOS, and include
userspace binaries from the upstream projects above. They are provided for
users' own Xiaomi 15 (`dada`) devices and legally obtained iOS 26.6.2 (23G90)
images only; remove them if you are not eligible to use them.

The Android-side `android-to-ios-ksu-os3.0.307.tar.gz` bundles the official
KernelSU v3.3.2 release APK (from the KernelSU project, GPL-3.0) and
`init_boot_a_ksu_v3.3.2.img` (stock `init_boot_a` of `OS3.0.307.0.WOCCNXM`
patched with KernelSU). It is only valid for that exact Android build; other
versions must patch their own `init_boot_a` with KernelSU Manager.

## Compliance / legal

- No Apple system volume (`system.apfs`/IPSW), no Apple/Qualcomm/Xiaomi
  proprietary firmware, no per-device LUN5/EFS/RF calibration partitions, and
  no personal data (device serial, IMEI/IMSI, Wi-Fi passwords/SSID, Apple ID,
  accounts) are included in this repository.
- Use only on devices you own, with iOS images you legally obtained.
- This project is an independent research effort, not affiliated with,
  endorsed by, or authorized by Apple Inc., Qualcomm, or Xiaomi. iOS, iPhone
  and Apple are trademarks of Apple Inc.
