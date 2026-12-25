# MC2 · 黑色飞马 Android 兼容版

**源码公开，仅限非商业使用。禁止一切商业盈利行为，禁止商业平台转载 APK。允许个人免费分享传播。** 第三方内容遵循各自的授权条款。 详见 [非商业使用与个人分享声明](LICENSE.md)。

当前源码对应 **0.8.12-standalone**，版本码 46。关卡内从暂停 → 选项 → 控制 → 自定义拖动原版按键。已移除额外的圆形按键和缩放条。桌面名称为 MC2，使用原版 HD 图标。包名为 `local.mc2.runner`，支持 Android 10（API 29）及以上的 ARM64 设备，需 OpenGL ES 3.0。

## 下载与使用

在 [GitHub Releases 下载 0.8.12](https://github.com/Yoshino-JF/MC2-remastered/releases/tag/v0.8.12)。下载后可用 PowerShell 的 `Get-FileHash 文件名 -Algorithm SHA256` 与同页的 `SHA256SUMS.txt` 对照。

| 文件 | 用途 |
| --- | --- |
| `MC2-0.8.12-standalone.apk` | 可直接安装。内含游戏数据和两段片头，无需联网或另行导入 |
| `MC2-0.8.12-dev.zip` | 源码、测试、文档、片头素材、兼容层基包、映射表、原版操作界面运行库及本版打包输入 |

安装包沿用开发测试签名。同包名覆盖安装需要签名一致，请保留旧存档。

## 从开发包重打包

1. 在 Windows 上将开发包解压至短路径，保持 `mc2-android` 与 `资源` 两个文件夹并列。GitHub 自动生成的源码压缩包不包含大文件和打包输入。
2. 安装带 `py -3` 启动器的 Python 3 和支持 `--release 17` 的 JDK。验证环境使用 Python 3.14 和 JDK 25。
3. 在 `mc2-android/.tools/sdk` 下准备 Android SDK，确认 `build-tools/37.0.0` 以及 `platforms/android-37.0/android.jar` 存在。可将该目录联接至已有 SDK。
4. 从自己保管的备份恢复原签名文件 `mc2-android/.tools/runner-debug.jks`。私钥未上传。脚本要求签名与兼容层基包一致，新建密钥不能通过原签名检查。
5. 预留至少 1.4 GiB 构建空间，双击 `一键打包黑色飞马.cmd`，或在项目根目录运行 `& .\一键打包黑色飞马.cmd --batch`。成品写入 `out/standalone/`。

0.8.12 开发包已包含 `out/rd-preview/libretro_preview-stock.so`，生成方法见[开发记录](docs/mc2-mainline.md)。打包流程重新编译启动器，沿用 `out/MC2-Runner-v0.8.8-player.apk` 的 CPU 库与工作室片头。脚本会验证原始输入、签名、清单、图标、数据映射、对齐及读取测试。构建时间戳可能改变 APK 文件哈希。

## 开发入口

- [打包脚本](tools/build-standalone.py) 和 [直装入口](native/standalone/Runner.java) 对应当前版本。
- [原生预览](native/preview/README.md) 和 [开发记录](docs/mc2-mainline.md) 记录此前的实验和构建依赖。历史文档中的版本号不代表当前发布版。
- 通用 ARM32 兼容层和跨游戏测试单独维护在 [RetroDroid](https://github.com/Yoshino-JF/RetroDroid)。直装重打包可直接使用开发包。运行依赖旧目录布局的 CPU 实验时，请从[对应提交](https://github.com/Yoshino-JF/RetroDroid/tree/f7dafbf185d14d52cef309a88c4f36082664553d/native/rd) 将 `native/rd` 目录复制回本项目同名路径。旧版 N.O.V.A. 2 记录也已迁至该仓库。
- [原生运行时参考提交](https://github.com/aryanbaburajan/modern-combat-2/tree/096714007fd04f8b0a139bd515f7f99131eba8f9) 与 [Dynarmic 参考提交](https://github.com/Vita3K/dynarmic/tree/e6fc9c5d8e6bad0572fd916a734d144d5048258c) 供后续研究使用。开发包未收录第三方工具链、历史构建缓存、设备数据及存档。从头编译历史实验版本需另行准备对应依赖。
