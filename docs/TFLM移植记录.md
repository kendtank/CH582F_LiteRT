# CH582F TFLM 移植记录

本文记录按照 TensorFlow Lite Micro 官方新平台移植指南，将 TFLM 基础功能移植到沁恒 CH582F 的过程、问题和验证结果。

## 1. 参考资料

- [TFLM New Platform Support](https://github.com/tensorflow/tflite-micro/blob/main/docs/new_platform_support.md)
- [TFLM 源码仓库](https://github.com/tensorflow/tflite-micro)

### 1.1 获取官方源码并固定版本

本次把官方源码放在 CH582F 工程的同级目录。先进入工作目录并克隆：

```bash
cd /home/kend/Guanxin/work/CH58X/WorkSpeace
git clone https://github.com/tensorflow/tflite-micro.git tflite-micro-src
cd tflite-micro-src
```

克隆后用 `git rev-parse HEAD` 记录版本。本次使用的提交为：

```text
4952ab5ce4a291ec56a8e427b45756590601d4d0
```

若将来重新克隆，需要复现本次版本，可在 `tflite-micro-src` 中执行：

```bash
git checkout --detach 4952ab5ce4a291ec56a8e427b45756590601d4d0
git rev-parse HEAD
```

### 1.2 生成源码树

在 `tflite-micro-src` 根目录运行官方脚本：

```bash
python3 tensorflow/lite/micro/tools/project_generation/create_tflm_tree.py \
  -e hello_world \
  ../tflm-generated
```

`-e hello_world` 同时生成官方示例。
`../tflm-generated` 是相对于 `tflite-micro-src` 的输出路径，生成后与源码和 CH582F 工程并列：

```text
WorkSpeace/
├── tflite-micro-src/   # 官方 Git 仓库，用于生成源码树
├── tflm-generated/     # 脚本生成结果
│   ├── examples/       # 包含 hello_world
│   ├── tensorflow/     # TFLM 核心和参考算子
│   ├── third_party/    # 生成所需的第三方依赖
│   ├── signal/         # 本次生成的信号处理代码
│   └── LICENSE
└── CH582F_LiteRT/      # 本项目
```

首次运行脚本可能下载依赖，需要网络。可以用 `ls ../tflm-generated` 检查生成结果；输出目录若已存在，应先检查内容并自行选择新的空目录，避免覆盖已有工作。

### 1.3 复制到 MRS 工程

本次从生成树复制了 `tensorflow/`、`third_party/` 和 `signal/` 到工程根目录，并把生成树中的 `LICENSE` 保存为工程根目录的 `TFLM_LICENSE`。若目标路径尚不存在，可从 `WorkSpeace` 执行：

```bash
cd /home/kend/Guanxin/work/CH58X/WorkSpeace
cp -a tflm-generated/tensorflow tflm-generated/third_party \
  tflm-generated/signal CH582F_LiteRT/
cp -a tflm-generated/LICENSE CH582F_LiteRT/TFLM_LICENSE
```

复制前请检查目标目录：这些命令适用于初次接入，不能直接用来覆盖已有修改。
官方 `examples/hello_world` 没有整目录复制进工程，我从其中复制了模型数据到 `models/`，并编写了适合 CH582F 的测试入口。后续在 MRS 中配置源码扫描、头文件路径和平台实现，具体见第 5、6 节。

## 2. 平台基线

- 芯片：WCH CH582F
- CPU：RISC-V RV32IMAC
- ABI：ILP32
- 工具链：MRS3 RISC-V Embedded GCC 8.2.0
- 工程：MounRiver Studio managed build
- 链接区域：448 KB Flash、32 KB RAM
- TFLM 集成方式：源码直接加入 MRS 工程

在接入 TFLM 前，原始工程已经可以独立编译、链接和生成 HEX 文件。

## 3. C++17 工程支持

本次使用的 TFLM 版本要求工具链支持 C++17。本项目最初按 C 工程配置，因此需要先让 MRS 接受并编译 `.cc/.cpp` 文件，再启用 `-std=gnu++17`。

### 3.1 问题：MRS 工程只接受 C 源文件

加入 `.cc` 文件后，MRS 报错：

```text
Detected C++ source files ... in C project build queue
```

### 3.2 解决

- 将 MRS 工程类型切换为支持 C/C++；
- 保留原有 `.c` 文件；
- 添加 `src/cpp17_check.cc`；
- 添加 `-std=gnu++17`。

MRS 生成的命令中同时出现了 `-std=gnu++11` 和 `-std=gnu++17`。GCC 使用最后一个 `-std` 参数，因此最终按 GNU C++17 编译。后续需要整理配置，避免同时保留两个标准选项，我这里暂时没有处理。

### 3.3 C++ 启动初始化

原启动代码直接跳转到 `main()`，没有执行 C++ 全局对象构造函数。

解决方式：

- 在 `Startup/startup_CH583.S` 进入 `main()` 前调用 `__libc_init_array`；
- 添加 `src/c_runtime_hooks.c` 中的空 `_init()`；
- 链接阶段触发 GCC 8 newlib-nano 的 `_fini` 依赖后，再添加空 `_fini()`。

通过全局 C++ 对象和 CDC 输出验证：

```text
C++ __cplusplus=201703 constructor=17
```

这同时证明了 C++17 编译和全局构造函数初始化均正常。

## 4. USB CDC 输出 （如果你有串口输出工具这里可以直接忽略）

为了观察芯片运行结果，接入原有 CH582F USB CDC 测试代码：

- 添加 `src/usb_cdc.c` 和 `src/usb_cdc.h`；
- 将 `StdPeriphDriver/CH58x_usbdev.c` 从 MRS 排除列表中移除；
- 解决 `pEP0_RAM_Addr`、`USB_DeviceInit`、`DevEP1_IN_Deal` 等链接错误；
- 通过 `CDC_Send()` 输出测试日志。

CDC 正常枚举后使用终端查看，例如：

```bash
picocom -b 115200 /dev/ttyACM0
```

这里的 115200 是终端配置，不代表 USB 总线速率。

## 5. 接入 TFLM 源码

将官方生成树中的以下目录复制到工程：

```text
tensorflow/
third_party/
signal/
```

### 5.1 头文件路径问题

最初 MRS 没有将工程根目录加入 C++ 编译参数，导致大量头文件找不到，例如：

```text
tensorflow/lite/micro/memory_planner/linear_memory_planner.h
```

检查 `obj/makefile` 后发现工程变量没有正确展开，改为明确的工程路径后解决。当前主要 include 路径包括工程根目录、FlatBuffers 和 KissFFT。

### 5.2 GCC 8 数学函数兼容

GCC 8 的 newlib-nano 缺少部分 `std::` 数学函数，出现以下错误：

```text
'round' is not a member of 'std'
'expm1' is not a member of 'std'
'fmax' is not a member of 'std'
'fmin' is not a member of 'std'
```

在 C++ 预处理宏中启用 TFLM 提供的兼容开关：

```text
TF_LITE_USE_GLOBAL_CMATH_FUNCTIONS
TF_LITE_USE_GLOBAL_MAX
TF_LITE_USE_GLOBAL_MIN
```

### 5.3 链接问题：缺少 `_fini`

TFLM 源码已经编译通过，但链接器报告：

```text
undefined reference to `_fini'
```

在 `src/c_runtime_hooks.c` 中添加空的 `_fini()` 后解决。这个错误来自 GCC 8 newlib-nano 的运行库依赖，不是 TFLM 算子错误。

### 5.4 KissFFT 警告

当前仍有以下非致命警告：

```text
"DEBUG" redefined
```

原因是工程定义了 `DEBUG=1`，而 KissFFT 头文件定义了 `DEBUG=4`。它不影响当前构建和推理，后续可通过调整 KissFFT 配置或宏命名清理。

## 6. CH582F 平台接口适配

按照[官方平台移植指南](https://github.com/tensorflow/tflite-micro/blob/main/docs/new_platform_support.md)，日志、计时和系统初始化接口需要有适合目标平台的实现。实现可放在任意目录；构建时排除对应的默认实现，避免重复定义。

| 官方接口 | CH582F 实现 | 当前作用 |
| --- | --- | --- |
| `debug_log.cc` | `platform/ch582f/tflm_debug_log.cc` | `vsnprintf` 格式化后通过 USB CDC 输出 |
| `micro_time.cc` | `platform/ch582f/tflm_micro_time.cc` | 用 `GetSysClock()` 和 SysTick 计数提供活动态计时 |
| `system_setup.cc` | `platform/ch582f/tflm_system_setup.cc` | 配置自由运行 SysTick，不启用其计数中断 |

`.cproject` 排除了 TFLM 的三个默认 `.cc` 实现。应用先初始化系统时钟和 CDC，再调用 `InitializeTarget()`。SysTick 已在运行状态下通过 USB CDC 与主机单调时钟对照。60 秒与 120 秒采样的累计时间差分别为 −0.353 ms 和 +0.263 ms，继续按标称 60 MHz 换算推理耗时。深睡期间的行为尚未验证。[实机测试结果](../src/timing_test/README.md#ch582f-实机结果)`DebugLog` 使用固定缓冲区，过长消息会截断，CDC 未就绪时日志会丢失。

接入计时文件时曾报 `CH58x_common.h: No such file or directory`：C 编译器有 SDK 头文件路径，C++ 编译器没有。将 `../StdPeriphDriver/inc` 和 `../RVMSIS` 加入 C++ Include paths 后解决。

## 7. hello_world 示例验证

将官方浮点模型加入 `models/`，使用 `MicroMutableOpResolver` 注册 `FullyConnected`，通过 `AllocateTensors()` 和 `Invoke()` 执行。早期 Arena 使用 3000 字节，加入 `RecordingMicroInterpreter` 后改为 4096 字节。示例头文件使用本版本生成树的 `tensorflow/lite/micro/schema/schema_generated.h`。

CDC 实测摘录：

```text
[RecordingMicroAllocator] Arena allocation total 904 bytes
[RecordingMicroAllocator] Arena allocation head 128 bytes
[RecordingMicroAllocator] Arena allocation tail 776 bytes
hello_world x=0 y_milli=26 error_milli=26
hello_world x=1000 y_milli=863 error_milli=21
hello_world x=3000 y_milli=127 error_milli=13
hello_world x=5000 y_milli=-956 error_milli=2
hello_world: passed
```

`y_milli` 和 `error_milli` 是相应浮点值的千倍整数表示。代码用 `sinf(x)` 与模型输出比较，四个测试点的误差均小于 0.05。
904 字节是启用记录器时报告的分配量，包含记录器相关开销；4096 字节是静态预留量，不等于运行时实际分配量。

> 当前默认固件从 `src/hello_world/main.cc` 启动，每轮执行四个测试输入。自定义 INT8 模型已整理为 `src/custom_model/` 中的独立示例。

## 8. 自定义 INT8 模型验证

### 8.1 模型导出

`model_pipeline/model/model.py` 定义了输入为 `[1, 53, 40, 1]`、输出为 `[1, 1]` 的网络，共 5321 个参数。`model_pipeline/export_model.py` 不训练，使用随机初始化权重，导出 FP32 TFLite，再用随机数据校准并导出全 INT8 TFLite 和 `.h/.cc` 数组。

本次导出报告：FP32 文件 23160 B，INT8 文件 15480 B；输入 scale 为 `0.034626539796590805`、zero point 为 `-1`，输出 scale 为 `0.00390625`、zero point 为 `-128`。

> 随机权重和随机校准数据仅用于验证移植流程，不代表识别效果或正式量化精度。

### 8.2 板上测试

将 INT8 数组复制到 `models/test_model/`。现由 `src/custom_model/main.cc` 注册 `CONV_2D`、`DEPTHWISE_CONV_2D`、`MEAN`、`FULLY_CONNECTED` 和 `LOGISTIC`。

测试用输入零点填充 53×40 个 INT8 元素，使用 `RecordingMicroInterpreter` 分配张量并执行 `Invoke()`。实测摘录：

```text
[RecordingMicroAllocator] Arena allocation total 13676 bytes
[RecordingMicroAllocator] Arena allocation head 10080 bytes
[RecordingMicroAllocator] Arena allocation tail 3596 bytes
test_model input_zp=-1 output=0 output_scale_u=3906 output_zp=-128 time_us=4877263
test_model: passed
```

输出 INT8 值 0 按 `(q - zero_point) × scale` 反量化为 0.5。`passed` 仅表示模型初始化及 `Invoke()` 成功，不代表分类结果或准确率经过验证。

Arena 实际记录值为 13676 B，静态预留 16384 B；记录器也有开销。

`time_us` 约 4.88 秒是当前自定义模型实现的数值基准。

### 8.3 遇到的问题

- **模型符号重复定义**：`model_pipeline/exported/` 和 `models/test_model/` 的模型数组都被 MRS 扫描，导致 `g_model_int8_data` 重复。将 PC 端 `model_pipeline/` 排除出 MRS 源文件扫描，保留 `models/test_model/` 供固件使用。
- **12 KB Arena 不足**：分配时提示 `Requested: 10080, available 8820`。将 Arena 增至 16 KB 后成功，并用记录器取得上面的分配数据。
- **重复注册算子**：首次初始化失败后，循环再次向静态 resolver 注册相同算子。加入初始化尝试标记，失败后不重复注册。

## 9. 当前结论

> CH582F 已完成 TFLM 基础源码集成、三个接口的本地实现、官方 hello_world 推理及随机权重自定义 INT8 模型的板上执行。
> 
> 当前结果证明运行链路可用；正式模型的分类准确率、特征对齐、实时性能和低功耗行为仍需验证。


## 10. 待办与优化顺序

- [x] **逐算子统计**。自定义模型 `CONV_2D` 和 `DEPTHWISE_CONV_2D` 合计占推理耗时的 98.84%。[实机热点明细](自定义模型算子优化实验.md#ch582f-实机热点)
- [x] **比较 `-Os` 和 `-O2`**。在相同模型、输入和工具链下比较耗时、Flash、RAM 和输出。[工具链对比](自定义模型工具链对比.md)
- [x] **比较 GCC 8 和 GCC 12**。验证编译兼容性、输出一致性、构建大小和耗时。[工具链对比](自定义模型工具链对比.md)
- [x] **评估热点算子优化**。根据 profiler 结果验证卷积、深度卷积和 `MEAN` 的首轮快路径，并与参考实现对照。[各节点实验](自定义模型算子优化实验.md#各节点实验) · [整模型 A/B 实机结果](../src/custom_model/ab/README.md#实机结果)

### 其他后续工作

- [x] 清理 KissFFT 的 `DEBUG` 重定义警告。
- [x] 将工程根目录的绝对 include 路径改为经过 MRS 验证的可移植写法。
- [x] 整理 C++ 检查循环和示例入口。
- [x] 验证低功耗下计数器行为。
- [ ] 接入正式权重、真实校准数据，完成 Python 与 MCU 的特征及量化结果对齐。
- [ ] 模型使用真实数据集训练后，重新部署、评估开销和准确率。
