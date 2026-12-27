# redwood-audio-plugin — `RedwoodAudio` CoreAudio HAL 插件

arm64e Mach-O bundle，安装于 ramdisk `lib/RedwoodAudio.driver/RedwoodAudio`（系统卷 HAL 目录通过符号链接加载），
提供 `/dev/redwood-audio`（外放 / 听筒）与 `/dev/redwood-mic`（通话麦克风）的 CoreAudio 设备。

v0.35i 内容（wip35a）：

- Speaker / Receiver 两个设备 UID（输出流 `'rcvr'` 终端类型、mono 优先 `{1,1}`）；
- `StartIO` 按设备发送 `REDWOOD_AUDIO_SET_ROUTE`（0=speaker，1=receiver，经 GPIO67 + 功放增益切换）；
- Receiver 写入 mono→L/R 512 帧分块；输入流静音；
- 麦克风防削波（内核 `gain=6, vol=6`）；
- 独立 receiver 音量/静音属性实现。

## 文件

- `audio_plugin.c`（包含 `audio_plugin_actuator.inc`、`audio_plugin_codec.inc`）
- `redwood_audio.h`（与内核 `bsd/sys/redwood_audio.h` 同步的 ioctl 定义）

## 构建

```bash
xcrun --sdk <iPhoneOS26.0.sdk> clang -target arm64e-apple-ios26.0 -isysroot <SDK> -O1 -c \
  audio_plugin.c -o audio_plugin.o -I.
xcrun --sdk <iPhoneOS26.0.sdk> clang -target arm64e-apple-ios26.0 -isysroot <SDK> \
  -bundle -Wl,-undefined,dynamic_lookup -framework CoreFoundation -lSystem \
  audio_plugin.o -o RedwoodAudio
codesign -f -s - -i RedwoodAudio RedwoodAudio
```

原产物：88,000 B，SHA-256 `debb8e4c70a8eb0082e8eca4b18248048cce0307c1c716d1b009323989583e7e`
（`minos 26.0 / sdk 26.5`，CoreFoundation 5026.5.4，libSystem 1356.0.0；使用标准 iPhoneOS26.0.sdk 时版本号/哈希可能不同）。

v0.35i 不包含 wip35g 的 `codec ssrc` 调试日志版本。
