# 2026-12-30 `v0.38` Milestone Patches (Power + APFS + Wi-Fi/Wake + TrollStore + MiniAMFI + Metal/AIR)

Cumulative patches from `v0.35i` (`wip35i`) to `v0.38` (`wip38`):

1. `01-wip37a-power-dcs-touch.diff` — `hakios_dada_panel_is_off()`, `fb_dcs_sleep=1`, 30 ms dark-screen touch polling.
2. `02-wip37c-gmu-park.diff` — K90 G30 GMU `force_off` recovery + `adreno8_ifpc=1` + HFI 30 row 0 bandwidth release + zero-perf-loss Prime CPU parking (`dadacpu_park=1`).
3. `03-wip38c-ath12k-rekey.diff` — 1-byte Wi-Fi fix (`control_port_no_encrypt=false`) preventing plaintext GTK/PTK Rekey drops.
4. `04-wip38e-trollstore-der-streaming.diff` — Streaming 1 MiB in-place Mach-O signer + CoreEntitlements ASN.1 DER slot 7 (`0xfade7172`) + App Group inheritance (fixes Files → LocalSend share sheet crash) + fast same-volume rename / single-pass `fts_open` installer.
5. `05-wip38-kernel-from-wip37c.diff` — Full kernel delta from `wip37c` to `wip38`:
   - K90 APFS hardening (`4c88e4f6` et al.) + real `/` (12 GiB) & `/private/var` (52 GiB) capacity reporting
   - Wi-Fi auto-reconnect (`redwood_sta_lost`) + long-standby wake hardening (`LCK_MTX` SPMI retries, DSI TPG timeout reset, `hakios_dada_cpu_panel_wake()`)
   - K90 MiniAMFI (`CS_PLATFORM_BINARY` separation + `CS_ENTITLEMENTS_VALIDATED`) + `CNTKCTL_EL1.PL0VCTEN` (fixes QQ crashes)
   - `AnnibaleGPU` SMMU recovery lockout fix (`gpu_recover=1` no longer freezes UI) + K90 `7fcca1fb`/`d3539463` guard PTE TLB invalidation & queue drain
   - K90 `MiniIOMobileFramebuffer` video compositing (`408b8332`/`29bcc851`/`0e3bcccf`/`9f098177`) + `MiniIOSurface` ABI26 12-byte values header (`12a0a6fc`)
6. `mesa-air/` — K90 Mesa (`0038`, `0041`–`0049`) + AIR (`a8aad6da`, `9b525ef5`, `a4f01d87`, `a4623813`, `58e9c59d_tex`) patches for `libannibaleair.dylib`.
7. `metal-driver/` — K90 Metal driver fixes (`ce620f80`, `f8bb8363`, `7fcca1fb`, `bf287759`) applied to both `libannibalemetal.dylib` and `RedwoodMetal.bundle/AnnibaleMetal`.
