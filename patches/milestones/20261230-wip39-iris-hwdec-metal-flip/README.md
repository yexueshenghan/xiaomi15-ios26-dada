# 2026-12-30 `v0.39` Milestone Patches (SM8750 Iris HW Video Decode + Metal `setOwnerWithIdentity:` + RPMh Rail Floor & DPU Flip Deadlock Fix)

Cumulative patches on top of `v0.38` (`wip38`) producing `v0.39` (`wip39`):

1. `01-wip39-kernel-iris-rpmh-flip.diff` — Full kernel delta from `v0.38` to `v0.39`:
   - **SM8750 Iris VPU v3.5 hardware video decode driver**: ported K90 `annibale_iris*`, `annibale_apps_smmu`, `annibale_rpmh`, `loader_return` clean VPU shutdown, and UFS FAT16 firmware bridge (`/dev/annibale-iris`, `video_region@0x9c300000`, `aa00000.qcom,vidc`, SID `0x1940/0x1947`, PAS 9 auth & clean idle power-down).
   - **Xiaomi 15 (`dada`) RPMh multimedia rail floor (`annibale_rpmh.c`, `annibale_iris_opp.inc`)**: prevents `iris_hw_rest()` idle power-down (3 s after video stop) from voting `mmcx.lvl=0` / `mxc.lvl=0` / `MM1=0` / `SH1=0` / `ACV=0` / `MC0,SH0=1` on APPS RSC DRV2, which previously browned out Xiaomi 15's live DPU 12.0 display panel and caused screen freezes + bottom scanline corruption. Keeps `mmcx.lvl >= NOM`, `mxc.lvl >= NOM`, and `MM1` keepalive active while Iris still cleanly powers off PAS 9, `MVS0`/`MVS0C` GDSCs, `PLL0`, and video clocks.
   - **`MiniIOMobileFramebuffer` flip watchdog & deadlock fix (`MiniFramebufferFlip.inc`, `MiniIOMobileFramebuffer.cpp`)**: discovers `flip.lm_flush` from `CTL_LAYER_ACTIVE` (`0x130`) even when `fb_dim=0`, asserts LM flush + `CTL_START` on recovery kicks, and replaces the infinite `while (!flip_target())` loop under `fb_queue=1` with bounded 4-kick recovery + safe live-buffer fallback so `backboardd` can never deadlock on a stuck `CTL_FLUSH`.
2. `02-wip39c-metal-setowner.diff` — Implements `-[id<MTLResourceSPI> setOwnerWithIdentity:(unsigned int)]` returning `0` (`KERN_SUCCESS`) on `AnnibaleMetalBuffer`, `AnnibaleMetalTexture`, and `AnnibaleMetalHeap` (applied to both `/redwood/lib/libannibalemetal.dylib` and `/redwood/lib/RedwoodMetal.bundle/AnnibaleMetal`), fixing 25+ `com.apple.WebKit.GPU` `NSException` crash loops in `libANGLE-shared.dylib` (`mtl_resource_spi.h`).
3. `iris-vt-userland/` — Userland `libannibale-vt.dylib` sources (`videotoolbox_iris.c`, `videotoolbox_iris_codec.inc`, `vcphevc_register.inc`, `avfcapture_caps.inc`) injected into `videocodecd`, `mediaserverd`, `com.apple.WebKit.GPU`, `mediaplaybackd`, `replayd`, and `bili-universal`.

## Firmware Note (Building from Source)

This git repository does **not** include Xiaomi/Qualcomm proprietary firmware blobs. When rebuilding the ramdisk from source, extract `vpu35_4v.mbn` (`2,409,160 B`, SM8750 Iris Xtensa firmware) from your own Xiaomi 15 (`dada`) Android `/odm/firmware/vpu35_4v.mbn` and place it at `/redwood/fw/vpu35_4v.mbn` inside the ramdisk.
