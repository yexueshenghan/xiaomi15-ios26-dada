# android-to-ios-ksu — 安卓侧 KernelSU 一键切回 iOS 26

- `switch_to_ios.sh`：在 Android 通过官方 `android.hardware.boot.IBootControl/default` 服务检查
  Slot B 后缀/可启动性，调用 `setActiveBootSlot(1)`，验证 active=1 后重启。
  需要手机已部署 KernelSU（root）。
- `switch_to_ios_v1.0.zip`（在 Release 资产 `android-to-ios-ksu-os3.0.307.tar.gz` 中）：封装为 KernelSU 模块
  （`module.prop` + `action.sh` = 本脚本），在 KernelSU Manager 模块页点击运行按钮即可。
- `SHA256SUMS.txt`：Release 包内全部文件的校验值（含大体积的 KernelSU APK 与 `init_boot_a` 镜像）。

> ⚠️ 应用包内 `init_boot_a_ksu_v3.3.2.img` **仅匹配国行 `OS3.0.307.0.WOCCNXM`** 的原厂 `init_boot_a`。
> 其他系统版本请用 KernelSU Manager 自行修补你本机的 `init_boot_a`，切勿刷错版本。
