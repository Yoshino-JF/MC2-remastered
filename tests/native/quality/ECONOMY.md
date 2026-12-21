# 通用画质经济版

2026-12-20 桌面验收及 ARM64 链接完成。主线会话 `01a27e29-d48a-7101-b540-0d4bd058cf0d` 负责最终 UI 和打包。本线没有替换正式渲染器、改 UI、连接手机或打包 APK。

## 主线接入和回退

1. 使用 PowerShell 7，在工程根目录、构建专用目录已创建后执行以下两行。每次生成新文件，保留原版源码。若挂接点发生变化，脚本会拒绝生成，直接保留原版即可。

```powershell
$qualityRenderer = Join-Path $work ("renderer-economy-" + [guid]::NewGuid().ToString('N') + ".cpp")
& ./native/preview/economy-renderer.ps1 -OutputFile $qualityRenderer
```

2. 仅在需要经济版的直接转译构建中，将编译命令的 `native/preview/renderer.cpp` 参数换成 `$qualityRenderer`，保留 `-Inative/preview` 和主线自己的 HUD 参数。回退直接编译原文件。无需新增 Java 设置或引入测试目录。原有构建默认仍是原画。生成文件不可与原版同时编译，不能与分帧实验混用。
3. 安卓只在窗口会话且私有存档布局为 `<files>/profiles/<slot>` 时启动，缓存位于 `<files>/rd-economy-v1`，不写入存档。每个目录限单写者。显式材质包优先。桌面用绝对目录 `RD_ECONOMY_DIR` 开启，未设置时关闭。运行中逐绘制恢复绑定，原版纹理不被覆盖。测试用的强制中途关闭没有接入玩家 UI。
4. [economy.h](../../../native/preview/economy.h) 与 [texture_proxy.h](../../../native/preview/texture_proxy.h) 复用后台放大和缓存。限 128–1024 的 2 次幂长宽、线性采样、完整 mip、不透明 RGB/RGBA8。只尝试默认目标、深度测试且写深度、无混合、超过两个三角形的三角形列表。代理才使用 2× AF，驱动不支持则跳过 AF。源像素待选上限 32 MiB，代理预估上限 64 MiB，硬盘上限 128 MiB，这些不是总内存上限。每帧最多一步，分块数据最多 2 MiB，mip 最后单独生成。没有可靠分层时保持基础后处理关闭。

## 验收记录

- [首次测试](../../../out/quality-economy-f8db5397303c4e59a400970f473b8960/cold.log) 三组均跑完 2040 帧。脚本退出 1，首轮退出时 7 个任务只完成 6 个，第二轮命中 6 个并补建 1 个。工作线程退出取消排队项符合预期。首次和第二次在 2030 帧结果一致。未降低完整缓存的要求，增加独立热缓存轮次及灰底 HUD 比对。
- [完整缓存复测](../../../out/quality-economy-4f86eb101b1e4beca5fca418a7391bff/report.txt) 运行 `pwsh -File tests/native/quality/check-economy.ps1 -PrewarmFrom out/quality-economy-f8db5397303c4e59a400970f473b8960` 退出 0，直接转译 1218×560、60 Hz 脚本，存档副本，原档哈希不变。ARM64 Android 29 链接含 JNI、HUD 和音频，见同目录 arm64.txt，未运行 Android 二进制。
- 复核用 `java tests/native/quality/EconomyReport.java out/quality-economy-4f86eb101b1e4beca5fca418a7391bff out/quality-court-abe96b19a2164b38a106d8ec58b18c16` 退出 0。缓存命中 7/7，上传 7，代理绘制与恢复各 3838 次，错误 0，资源限制跳过 41 次。桌面 60 帧含同步耗时中位数 1.620 → 1.711 ms，P95 2.157 → 2.039 ms，单次短测只供量级参考。
- 2030 帧 682080 像素中 44750 个 RGB 改变，平均每通道绝对差 0.179/255，提升较轻。半透明叠加区域有 16034 个像素随底图变化。2031 帧仅在测试副本以灰底隔离 HUD，含字幕、目标、弹药和触控，完整 RGBA 逐字节一致。2040 帧关闭后与原画一致，输入、存档及音频事件相同。诊断边界只用于测试，未写入经济版。
- 共享模块回归 `check-upload.ps1 -Warp` 和 `runtime.ps1 -Serial offline -TextureCache -BuildOnly` 均退出 0，证据 `out/texture-upload-a9b13732ebdc4e22bba4b082827b367b`、`out/quality-runtime-ac18ae8018dc4d40971e3f3f23c44998`。硬件与软件渲染的各级 mip 内容、动态失效和状态恢复通过。
- 限制为单款游戏短场景，GL 状态不能识别全部 3D 菜单、不透明 UI 或数据图。真机待核对首载卡顿、缓存目录、内存、发热、后台恢复和画面。没有据此承诺其他游戏兼容或手机性能。

## 交接回执

2026-12-20 12:11（本地）已向上述主线发送一次经济版完成消息，工具返回成功，turnId 为 `01a29199-90ce-7450-85a0-3dba62851320`。不再重复通知。主线自行决定接入并打包，未确认出包。回放期间主线新增自定义按键编辑，生成文件对比检测到源码变化（退出 1），用更新后的主线重新生成并链接 ARM64 成功（退出 0，同复测目录 `arm64-latest.txt`）。桌面回放在该改动之前使用预设 3，未覆盖新增自定义页。

后续只在独立测试路径研究通用分层，禁止回写已交接版本。现有样本只证明可靠分层输入下的效果。下一步以不带游戏名、坐标或深度区间的合成绘制序列验证边界识别与歧义回退。

## 交付范围

- 只针对直接渲染。静态不透明纹理后台生成 2× 代理并缓存，支持时使用 2× 各向异性过滤。按通用 GL 状态筛选，跳过动态纹理、手动材质包、混合和非场景绘制。失败、等待、关闭或条件不明时保留原图。
- 现有分层着色器见 [README](README.md)。桌面合成和三个存量场景的证据在 `out/effects-test-4b3076aa6b8d4533abac65056d6c9e5e`。直接渲染器尚无可靠的同帧场景层，锐化、LUT、Bloom 保持关闭。AA、专用深度区间和逻辑分帧均不接入。
- 预算约 10 小时。先做独立接入、桌面正反例和短回放、ARM64 构建，检查开关、回退、HUD 与耗时。复用 [离线记录](OFFLINE.md)，历史手机数据不算本版实测。不接 ADB、不改原档、不改正式 APK。
- 验收成功即向主线交接，不等后续研究。另用最多约 4 小时独立研究跨游戏分层，无法通用则记录并结束。
