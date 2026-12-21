# ARM 指令转译实验

本页保留早期 WebView 热点实验。当前原生运行器见 [版本记录](preview/README.md)，跨项目经验见 [MC2 故障与优化记录](../docs/mc2-compatibility.md) 和 [N.O.V.A. 2 首轮测试清单](https://github.com/Yoshino-JF/RetroDroid/blob/main/docs/nova2-checklist.md)。

启动器的「热点指令转译」只对单人战役生效，默认关闭。关闭后加载原版引擎 `mc2engine.wasm`，开启时加载 `mc2hot.wasm`。两者使用同一个玩家存档。自动陪练和局域网启动模式始终使用原版引擎。从单人战役中途转入陪练时，玩家沿用当前引擎，陪练席位单独使用原版引擎。

## 构建和验证

在项目根目录用 PowerShell 7 运行下列命令。构建需要项目内的 Android 工具链、Rust 编译器和 wasm32-unknown-unknown 标准库。原生对照测试另需 aarch64-linux-android 标准库、NDK 和 Python Unicorn 2.1.4。

```powershell
.\build.ps1
.\verify.ps1
.\verify-translation.ps1
```

- `build-engine.ps1` 检查固定版本的上游代码，将源码复制到本次构建目录后再应用 `prepare-engine.mjs`。原始检出目录保持不变。上游版本变动需要重新检查插入位置和解码语义。
- `hot.rs` 从解码后的 ARM 和 Thumb 指令中选择连续片段。访问达到 2,048 次才尝试编译，片段至少 7 条指令。0.4.7 按生成的字节码去重，每个工作线程最多保留 1,024 个模块，累计代码上限为 1 MiB。模块只在内存中使用，退出后释放。
- `dispatch.rs` 先执行片段前的普通指令，再调用转译片段，最后执行剩余部分。片段仅读取客体内存，全部检查通过后才写回寄存器。跨越客体地址空间尾部的读取交回解释器。条件执行、控制流、写内存和需要保留标志的操作由原解释器处理。
- 调用 `build-engine.ps1 -Work $work -CheckHot` 可构建逐段校验版。需要全新工作目录和 assets 子目录。校验版同时跑解释器，适合找差异，不适合测帧率。
- `arm_translate.rs` 是独立的 ARM64 机器码原型。它的测试覆盖不代表手机启动器已使用原生 ARM64 后端。
- [RetroDroid 原生 CPU 实验](https://github.com/Yoshino-JF/RetroDroid/blob/main/native/rd/README.md) 使用独立的 Dynarmic 后端，支持在桌面回放 MC2 第一关的真实指令片段并编译 Android ARM64 版本。启动器尚未加载该后端。

## 真机对照

在相同画质、平稳模式和预载选项下，从同一个检查点开始。分别关闭和开启转译，保持路线和视角接近，再交换先后顺序复测。通过「导出上局日志」保留每轮结果。读数按场景区分加载、静止和移动。两轮游戏进度不同或温度差异较大时，不要直接比较帧率。

日志里的 `jit` 为模块个数，关闭时是 `off`。`jit_ops`、`jit_back`、`jit_reject`、`jit_ms` 依次为累计转译指令数、执行回退次数、编译失败次数和模块编译毫秒数。用同一时段的 `jit_ops` 增量除以 `instructions` 增量估算覆盖率。它不代表耗时占比。检查卡死时同时看 `last_stage`、`gap_ms`、`game_ms`、`input_ms` 和 `hud_ms`。
