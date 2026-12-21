# 老游戏画质设置与下一轮手机验收

## 如何选档

现阶段保留游戏原画和原采样作为默认值。新设备先在目标分辨率跑基线，再按实测帧时间选效果。芯片名称只用于记录。下表给出验收规则，运行中的游戏不会自动切换档位。

| 目标 | 整帧 P95 上限 | AA 额外中位耗时上限 | 保守起点 |
|---|---:|---:|---|
| 60 帧 | 16.67 ms | 1.67 ms | 关闭 AA 和三项组合，纹理上传先单测 |
| 30 帧 | 33.33 ms | 3.33 ms | 同上，优先试 2× 各向异性过滤，再单测额外效果 |

- 两档都按精确值计算。整帧预算为 1000 / 目标帧率，AA 增量为本档中位数减同轮基线中位数，上限是整帧预算的 10%。持枪和转向都要满足这两个条件。完整 AA 通过则选完整，否则检查轻量，两者均超标则关闭。原版已超标时优先降低测试分辨率或目标帧率。
- 现有 M610BB 记录的原版持枪与转向 P95 分别为 12.41 和 15.62 ms。轻量 AA 的持枪 P95 为 32.71 ms，但增加了 17.71 ms。两档都建议关闭 AA。锐化、LUT 和 Bloom 组合的持枪 P95 为 35.61 ms，同样暂不推荐。单项画质快照不能用于推算单项耗时。
- 纹理生成在后台执行。2 MiB 分片是待测选项。只有在原图回退可靠、效果覆盖相当、最慢提交下降、总耗时和切换延迟可接受时才考虑启用。桌面 2048² 需要 9 个合格帧，若每帧都合格，相当于占用约 150 ms（60 帧）或 300 ms（30 帧）的上传机会，还要考虑队列和可见性。
- 探索均衡配置时，逐项测 2× 过滤、后台纹理、轻量 AA。高档再测完整 AA 和调色。当前各组独立回放，未测同时开启的成本。手机回放固定 60 Hz 脚本时钟，30 帧是离线预算判定，实际 30 帧限速、窗口显示帧率和长时温升需要另测。

## 先离线检查

工程根目录使用 PowerShell 7。以下两条只读历史归档，分别检查 58 份原始 RGBA 文件和 12 份纹理末帧。可以直接核对本轮 [效果基线](../../../out/offline-audit-591362351d7a4c849d66770b3c4ce890/effects-reference.txt) 和 [纹理基线](../../../out/offline-audit-591362351d7a4c849d66770b3c4ce890/texture-reference.txt)。

```powershell
$q = './tests/native/quality'
& "$q/compare-quality.ps1" -Kind Effects -Reference out/quality-runtime-ee66dd8d93d64739a7050dd6ec42875c
& "$q/compare-quality.ps1" -Kind TextureCache -Reference out/quality-runtime-3f7d0aa0f35643c692e0145b387263b8
```

## 手机重新接入后

主人确认手机可用后再运行以下区块。当前回放脚本只接受 M610BB。使用同一台空闲设备、相同构建、脚本、游戏和种子存档，保持 1280×720，避开其他测试和明显热降频。不要在两组之间改源码或种子。脚本在独立目录中运行 ARM64 程序，存档取副本，不更改已安装 APK。

```powershell
$ErrorActionPreference = 'Stop'
$q = './tests/native/quality'
$serial = Read-Host '输入已接回的测试机序列号'
function Invoke-QualitySample([hashtable]$Options) {
    & "$q/runtime.ps1" -Serial $serial @Options | Tee-Object -Variable lines | Out-Host
    $path = [string]($lines | Select-Object -First 1)
    if (!(Test-Path -LiteralPath "$path/inputs.json")) { throw '未找到回放输入记录' }
    return $path
}
$fxBase = Invoke-QualitySample @{Effects=$true}
$fxWait = Invoke-QualitySample @{Effects=$true; GpuWait=$true}
& "$q/compare-quality.ps1" -Kind Effects -Reference $fxBase -Candidate $fxWait
& "$q/check-page.ps1" -Effects -Folder $fxWait

$texBase = Invoke-QualitySample @{TextureCache=$true}
$texSplit = Invoke-QualitySample @{TextureCache=$true; UploadKiB=2048}
& "$q/compare-quality.ps1" -Kind TextureCache -Reference $texBase -Candidate $texSplit
& "$q/check-page.ps1" -TextureCache -Folder $texSplit
```

如考虑改变默认值，交换候选和原版的运行顺序再测一次，比较时仍把原版传给 Reference。每份结果保留原始日志、输入记录、对照页面和统计。比较脚本检查已有回放输出，不会自动重测或修改设备。

### 同步路径验收

1. 两轮都使用隔离 EGL 上下文和相同的帧末 glFinish，只切换两次上下文交接的等待方式。四档分别为原版、完整 AA、轻量 AA 和三项组合。逐档 4400 帧、650 条计时，核对脚本事件、GPU、着色器、场景判定和合成标志。候选日志的 GPU_WAIT 次数须覆盖进出两次和诊断绘制。
2. 3900、4309、4359 帧检查输入与原版、掩码、单项、组合及 AA 原始像素。EffectsReport 在各轮检查保护区与 alpha 零变化、恒等 LUT 每通道误差至多 1。4020、4210、4260 以及关闭后的 4400 帧必须逐字节回退。跨轮任何不一致先排查，不能凭耗时更低接受。
3. 核对持枪 3801–3959 和转向 4283–4370 两个窗口的整帧中位数、相对本轮原版增量和 P95。同步收益与 AA 是否达标分开判断。两次方向不一致、P95 恶化或无稳定收益时保留原路径。

### 纹理上传验收

1. 原版整图与 2 MiB 两轮都跑油井、监狱和菜单。每关核对首次生成、跨进程命中、单项损坏重建、关闭和原版。菜单不应提交任何增强任务，原版和关闭输出一致，增强结果跨模式和跨轮一致。实验失败时保留首个差异和日志，继续默认整图。
2. 看 cache.txt 中的 maxUploadUs、uploadUs、maxMipUs、steps、stripes、uploads 和 deferred。前两项是单次最大和累计 CPU 提交微秒数，不能当整帧 P95。分块模式必须实际提交条带，每帧最多一步，最后独立生成 mip。上传数量受可见性和异步就绪影响，若数量不同须说明原因，不把少上传当提速。
3. 比较脚本的 PASS 只表明一致性检查通过。最后查看页面、末帧和实际切换过程，另测正式窗口的触摸响应、连续卡顿与持续发热后再考虑发布。
