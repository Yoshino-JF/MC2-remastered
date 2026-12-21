# RetroDroid 插值实验交接 · 0.6.17

2026-12-18 · 内部研究快照，暂停迭代。此快照保存渲染和时序实验，未包含完整运行器、工具链、原游戏、存档、贴图包和签名材料。完整工程中对应 APK 的版本号为 41，SHA-256 为 `f71f4a4ee312761061ce5acb7bd140f078572a7d365d52227228cbb5487081ff`。快照含打包后补充的桌面测试，不用于逐字节重建 APK。

## 先读哪些文件

| 问题 | 源码入口 | 不能破坏的行为 |
|---|---|---|
| 为什么是 60 → 90 | `native/preview/cadence.h`、`RenderMode.java` | 逻辑每秒 60 步，连续两步共三次显示机会，受保护时可少提交 |
| 逻辑和渲染如何交接 | `render_pipe.h`、`vertex_snapshot.h`、`LiveMenu.java` | 异步绘制不引用已失效的游戏内存，暂停和切档重建历史 |
| 怎样识别切镜 | `motion_guard.h`、`camera_turn.h` | 运动一致的小角度转动可插值，传送和变焦仍保护 |
| 为什么枪臂跳动 | `draw_stream.h`、`near_pose.h` | 同时处理默认与离屏目标。切换目标重新建立历史，枪臂无法匹配时整帧回退 |

## 不需要游戏的独立自测

从快照根目录运行下列命令。需要 PowerShell 7、支持 C++20 的 clang++ 和 JDK。自测只写入新建的临时目录，运行后可保留输出用于定位问题。

```powershell
$d = Join-Path ([IO.Path]::GetTempPath()) ("rd-check-" + [guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $d | Out-Null
clang++ -std=c++20 -O2 -Wall -Wextra -Werror tests/native/cadence.cpp -o "$d/cadence.exe"
if ($LASTEXITCODE) { throw 'C++ build failed' }
& "$d/cadence.exe"
if ($LASTEXITCODE) { throw 'Cadence tests failed' }
javac -encoding UTF-8 -d $d native/preview/MenuInput.java native/preview/RenderMode.java native/preview/Warmup.java tests/native/MenuTest.java
if ($LASTEXITCODE) { throw 'Java build failed' }
java -ea -cp $d local.retrodroid.lab.MenuTest
if ($LASTEXITCODE) { throw 'Presentation tests failed' }
```

## 完整工程回归

使用独立的完整工程副本，核对清单中的相关源码。需要工程原有的构建环境、本地游戏输入、预览构建产物和第二关测试存档。以下命令从工程根目录执行，`$profile` 指向测试档目录。请勿在开发中的主目录直接覆盖源码。

```powershell
./tests/native/transition.ps1 -FixedRate -SplitAbove 2048 -FlushAbove 1024 -ProfileDir $profile
./tests/native/transition.ps1 -LiveDraw -Warp -ProfileDir $profile
./tests/native/transition.ps1 -Shake4K -ProfileDir $profile
```

已记录的桌面回归中，监狱和油井分别有 270、1201 张画面的时间戳与像素匹配。4K 移动射击叠加 120 步模拟震动，115 步完成插值，枪臂漏配 0 次，57 次离屏武器像素与对应原帧有差异。7 次强制切镜均在下一步恢复。该测试没有在手机上重现玩家的受击过程。

## 恢复研究时先做什么

1. 在同一场景比较直接 60、直接 90、双线程 60 → 90。保持相同镜头、材质、显示刷新率和热状态，分开记录冷启动与预热后的表现。
2. 优先录制监狱关移动受击、爆炸、转身和开镜，核对 `cuts`、`poseGuard`、`offPose`、`walkShake`、`earlySlot` 和 `texGap`。日志窗口不完全对齐，不能单靠平均 FPS 证明无重影。
3. 复核高负载时新增最多约 4.17 ms 的排队余量是否值得。实测输入延迟，统计每款游戏新增的专用规则和适配工时。

归档校验使用根目录的 `SHA256SUMS.txt`。如计划对外协作，另行审查源码许可、依赖和可公开的测试数据。当前未发布。
