# 离线画质研发记录

## 2026-12-19 · 后处理同步对照已完成

主人已经拿走手机。离线阶段使用本地文件、桌面 ANGLE 和 ARM64 编译。等主人明确告知设备重新接入再进行手机实验。现有 APK 与正式渲染器保持原样。

两次桌面硬件回放及一次 WARP 软件回放均退出 0。通过 [首轮硬件](../../../out/desktop-post-d7d9384e502743e8b2e9731e75bfc881/hardware.txt)、[软件校验](../../../out/desktop-post-d7d9384e502743e8b2e9731e75bfc881/warp.txt)、[复测](../../../out/desktop-post-d3e0d6a09a724c75b70ac0e63ae7640e/hardware.txt) 核对。输入为先前手机保存的 1280×720 油井、监狱 HUD 前后颜色及 D24 深度。9 个输出模式在各后端内的旧路径与新路径逐字节相同，保护掩码与原采样一致，透明度、上下文和帧缓冲绑定检查通过。

`sequence.h` 的可选双向 GPU 同步在生产端插入栅栏并提交，消费端等待。保留帧末 glFinish 作为统一计时边界。默认仍使用原有同步。两次 RX 9070 XT 的组合后处理中位数分别从 326.95 降到 258.70 微秒、319.00 降到 261.95 微秒。单独切换上下文的中位数反而升高。两次均每行 120 次采样，报告中每项包含自己的完成等待，不能相加。桌面已上传静态场景，不含游戏执行、纹理上传或读回，不能推断手机提速或据此开放 AA。

在工程根目录执行以下 PowerShell 7 命令。四项已验证退出 0。桌面和手机共用 assemble-shader.ps1。两个 BuildOnly 输出分别为 out/quality-runtime-d4a252fdc1c6497f96b12be5a0e6c60e 与 out/quality-runtime-715df01afb9a443cbc5063bf9e106554。

```powershell
./tests/native/quality/desktop-replay.ps1 -Warp
./tests/native/quality/check-effects.ps1
./tests/native/quality/runtime.ps1 -Serial offline -Effects -GpuWait -BuildOnly
./tests/native/quality/runtime.ps1 -Serial offline -Sequence -BuildOnly
```

## 2026-12-19 · 分帧纹理上传对照已完成

`auto-texture.h` 增加可选分行上传，原版整图路径仍是默认。实验回放使用 `-TextureCache -UploadKiB 2048` 开启。每帧全局最多一步，末尾单独生成 mip，完成前保持原纹理。源图失效或删除时同时清理未完成的代理。

在 RX 9070 XT 的 ANGLE 上按交错顺序测试合成 RGBA8 纹理，每档预热 4 次、记录 32 次。下表均为毫秒，斜杠分隔首测和复测。峰值取每张图最慢的 CPU 提交，再统计 32 次的 P95 和最大值。每步提交后另行 glFinish，不含在 CPU 计时内。未运行手机或实际游戏帧。

| 边长 / 每步上限 | 步数 | 峰值 P95 | 全部最慢提交 | 累计提交中位数 |
|---|---:|---:|---:|---:|
| 1024 / 整张 | 1 | 0.557 / 0.555 | 0.568 / 0.570 | 0.484 / 0.479 |
| 1024 / 2 MiB | 3 | 0.299 / 0.309 | 0.302 / 0.362 | 0.501 / 0.509 |
| 2048 / 整张 | 1 | 1.718 / 1.628 | 1.777 / 1.699 | 1.467 / 1.477 |
| 2048 / 2 MiB | 9 | 0.592 / 0.569 | 0.655 / 0.588 | 1.552 / 1.577 |

建议下次真机先对照 2 MiB 和整图。2048² 的峰值 P95 在桌面降低约 65%，累计 CPU 耗时增加约 6–7%，需 9 个实际允许上传的帧。512 KiB 与 1 MiB 分别要 33 和 17 步。按需上传仍可能因纹理不再绘制而暂停，不能承诺固定延迟。手机此前的 18.21 ms 需要重新实测。

[首测](../../../out/texture-upload-a9910174206049e59e03c115f9640195/hardware.txt) · [软件验证](../../../out/texture-upload-a9910174206049e59e03c115f9640195/warp.txt) · [复测](../../../out/texture-upload-0630ed75529f4bd69bb0bfcbca75a165/hardware.txt)。`check-upload.ps1 -Warp`、`check-upload.ps1`、`check-cache.ps1` 及 `runtime.ps1 -TextureCache -Serial offline -BuildOnly` 默认和另加 `-UploadKiB 1024` 的编译均退出 0。ARM64 输出分别位于 out/quality-runtime-4904b3b5f57d452e971f05b513042fc4 和 out/quality-runtime-7c151ef4d2154f6ea4f9a7f884175b83。硬件和 WARP 均通过所有 mip 层逐字节比较、3 行尾块、状态恢复、混合绕过、失效与名称复用、截断数据回退。未调用 ADB。

## 2026-12-19 · 离线验收完成

[配置与手机对照方案](DEVICE-PLAN.md) 已整理。新增 [离线对照脚本](compare-quality.ps1)，可以单独核查归档，也可对比两份手机回放。脚本复算 30/60 帧门槛、核对画面与掩码、检查同步次数及缓存统计。当前 M610BB 归档在两档都建议关闭 AA，三项组合也超预算，保留原版回退。

本轮只读历史数据，未重跑前两项基准。[后处理归档检查](../../../out/offline-audit-591362351d7a4c849d66770b3c4ce890/effects-reference.txt)、[纹理归档检查](../../../out/offline-audit-591362351d7a4c849d66770b3c4ce890/texture-reference.txt)、[命令语法与合成数据单测](../../../out/offline-audit-591362351d7a4c849d66770b3c4ce890/plan.txt) 和 [ARM64 2 MiB 编译](../../../out/offline-audit-591362351d7a4c849d66770b3c4ce890/build.txt) 均退出 0。重复目录与错误栅栏次数按预期被拒绝。合成数据只验证脚本分支，不代表新设备测量。

离线事项全部完成。剩余工作是主人确认手机接回后，分别实测 GPU 等待与 2 MiB 分块上传，核对原版、效果和性能，观察窗口与持续热负载。未调用 ADB，未更改正式 APK，不再定时轮询。
