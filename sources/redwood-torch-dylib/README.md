# redwood-torch-dylib — `libredwood_torch.dylib`

注入 `cameracaptured` / `mediaserverd` 的 arm64e dylib（由 `etc/inject.conf` 加载），v0.35i 使用 wip35f 版本。

功能（按版本累积）：

- **手电筒**：`+[BWFigCaptureDeviceVendor sharedCaptureDeviceVendor]` 仅对 FigFlashlight 调用方返回
  假的 `RedwoodFlashlightVendor`（PM8550 手电筒，`/dev/redwood-torch`，45°C 温控），其他调用方返回 nil；
- **语音备忘录 / 相机会话**：发布 `Microphone`（`soun`）源（`mic_vendor`），
  绕过无 ANE 时 `AudioRemixSessionManager` 的 libdispatch 重入 SIGTRAP（`startNewSessionBlocking` /
  `finishAndGetResultsBlockingWithStartingPTS:andEndingPTS:` 返回 0）；
- 裁剪麦克风能力键（单麦诚实能力）与 `BWAudioSourceNode` 音频模式钳制（wip35g/h 调试逻辑未包含在 v0.35i）。

## 构建（原构建实测可逐字节复现）

```bash
xcrun --sdk <iPhoneOS26.0.sdk> clang -arch arm64e -miphoneos-version-min=16.0 \
  -dynamiclib -O2 -Wall -Wextra \
  -install_name /redwood/lib/libredwood_torch.dylib -framework CoreFoundation \
  redwood_torch_dylib.c -o libredwood_torch.dylib
codesign --force --sign - --timestamp=none libredwood_torch.dylib
```

原产物：89,104 B，SHA-256 `d68c51729ee1aa999d1873f179efca5d71bb750ae629149d261a5aecafa0ec4b`。
