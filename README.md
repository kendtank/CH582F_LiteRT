# CH582F LiteRT 移植与端侧推理验证

本项目记录 LiteRT for Microcontrollers（TensorFlow Lite Micro，简称 TFLM）在沁恒 CH582F 上的移植、模型运行和算子优化过程。项目从 MRS 工程与 RISC-V 构建链入手，完成 TFLM 平台适配、Hello World 板上推理、自定义 INT8 模型集成，并建立了通用实现与优化实现的全节点对照验证流程。

**当前状态：** CH582F 已完成 TFLM 移植、全节点正确性验证和算子优化。后续 CH585M 移植、指令集对照、热点优化及存储路径实验已完成归档。CH582F 的复现入口见本仓库，CH585M 的固件、板测日志和构建步骤见独立工程。 [TFLM-Platform-CH585](https://github.com/kendtank/TFLM-Platform-CH585)

## 验证结果

| 项目 | CH582F 实测结果 |
|---|---:|
| 全节点正确性 | 12 组输入 × 11 个节点，265,848 个 INT8 值逐元素一致，差异为 0 |
| 通用实现整网耗时 | 2,531.349 ms 中位数 |
| 优化实现整网耗时 | 424.150 ms 中位数 |
| 整网加速 | 5.968 倍，耗时减少 83.244% |
| 独立构建 Flash | 优化路径比通用路径增加 10,384 B |
| 独立构建链接 RAM | 两条路径均为 21,648 B |

测试平台为 CH582F、60 MHz、WCH GCC 8.2.0、`-O2`。数据来自 2026 年 12 月 9 日的单固件双路径验证。RAM 为链接器统计值，不代表运行时栈峰值。

当前测试模型为验证移植和算子实现而使用的固定 INT8 模型，权重由随机初始化生成。本项目已验证推理链路、算子数值一致性、性能和资源占用，尚未评估正式业务模型的精度。优化实现按当前模型的算子和张量形状开发；更换模型或芯片后，需要重新验证正确性、性能和资源占用。

## 系统架构与项目演进

### 系统架构

[![CH582F LiteRT 系统架构图](images/ch582f-litert-system-architecture.png)](images/ch582f-litert-system-architecture.png)

### 项目演进流程

[![CH582F LiteRT 项目演进流程图](images/ch582f-litert-project-evolution.png)](images/ch582f-litert-project-evolution.png)

两张图的说明和 Mermaid 源图见[项目演进与系统架构](docs/项目演进与系统架构.md)。

## 算子实验结果

### 节点耗时热力图

图中比较 TFLM 通用实现、第一轮 B 优化、D 实验与最终采用组合的逐节点 profiler 均值。颜色越深表示耗时越长。整网中位数与 profiler 节点均值属于不同测量口径，图中分别注明。

[![A、B、D 与最终方案的节点耗时热力图](images/custom-model-a-b-d-final-heatmap.png)](images/custom-model-a-b-d-final-heatmap.png)

### Flash 与 RAM

图中为四种历史实验固件的链接器 Flash 和 RAM 统计。B、D、最终方案相对通用实现的 Flash 分别增加 6,480 B、10,800 B、10,520 B；四个版本的链接 RAM 均为 21,648 B。

[![A、B、D 与最终方案的 Flash 和 RAM 对比](images/custom-model-a-b-d-final-memory.png)](images/custom-model-a-b-d-final-memory.png)

实验方法、算子改动、各轮数据和测量条件见[自定义模型算子优化实验](docs/自定义模型算子优化实验.md)。

## 快速开始

默认构建入口为 Hello World 固件。请在仓库根目录执行；如果 MounRiver Studio 安装路径不同，将 `MRS_TOOLCHAIN` 改为本机的 WCH RISC-V GCC 目录。

```bash
export MRS_TOOLCHAIN="/usr/share/MRS3/MRS-linux-x64/resources/app/resources/linux/components/WCH/Toolchain/RISC-V Embedded GCC"
make -j"$(nproc)"
```

默认 HEX 文件为 `obj/CH582F_LiteRT.hex`。按住开发板 BOOT 并连接 USB，确认 ISP 设备后执行：

```bash
ls -l /dev/ch37x*
INI="$PWD/CH582_USB_ISP.INI"
HEX="$PWD/obj/CH582F_LiteRT.hex"
/home/kend/Guanxin/work/CH58X/flash_ch582f.sh "$INI" "$HEX"
```

烧录后连接 USB CDC 串口查看输出。完整的构建、烧录、日志命令和 `WCHISPTool_CMD` 参数说明见[构建烧录日志命令](构建烧录日志命令.md)。Hello World 的操作和实机输出见[示例说明](src/hello_world/README.md)。

## 文档导航

### 构建与移植基础

| 文档 | 内容 |
|---|---|
| [构建烧录日志命令](构建烧录日志命令.md) | 构建、USB ISP 烧录、官方 INI 配置及 USB CDC 日志查看 |
| [MRS 工程编译与链接逻辑](docs/MRS工程编译与链接逻辑.md) | MRS 工程配置、源文件编译、链接脚本、启动代码与 TFLM 平台接口 |
| [TFLM 移植记录](docs/TFLM移植记录.md) | TFLM 源码集成、CH582F 平台适配、Hello World 和 INT8 模型验证历程 |
| [项目演进与系统架构](docs/项目演进与系统架构.md) | 系统分层、项目推进路线、当前完成情况及后续方向 |
| [VS Code 开发配置](docs/VSCode开发配置.md) | VS Code 工程浏览与开发环境配置 |

### 模型与性能验证

| 文档 | 内容 |
|---|---|
| [自定义 INT8 模型示例](src/custom_model/README.md) | 模型运行入口、构建方法和实验文档导航 |
| [模型导出流程](model_pipeline/README.md) | PC 端模型导出、量化与固件模型数组生成 |
| [单固件全量验证包](src/custom_model/validation/README.md) | 通用与优化路径逐节点逐元素比较、性能和资源统计 |
| [整模型 A/B 测试](src/custom_model/ab/README.md) | 基线与优化版本的构建、板上测试和输出比较 |
| [Profiler 热力图工具](src/custom_model/profile/README.md) | 逐节点耗时采集、A/B/D/最终方案对照与热力图生成 |
| [算子优化实验记录](docs/自定义模型算子优化实验.md) | 逐节点基准、C1～C4、D、最终组合和完整验证结果 |
| [工具链性能对比](docs/自定义模型工具链对比.md) | 不同编译器和优化选项的实机对比 |

### 固件入口和目录说明

| 路径 | 用途 |
|---|---|
| `src/hello_world/` | 默认 FP32 Hello World 固件 |
| `src/custom_model/` | 自定义 INT8 模型和算子优化实验 |
| `src/custom_model/validation/` | 单固件双路径全节点验证 |
| `src/timing_test/` | CH582F SysTick 与主机计时对照 |
| `models/` | 固件使用的 FP32、INT8 模型数组 |
| `platform/ch582f/` | TFLM 日志、计时、系统初始化与 USB CDC 适配 |
| `examples/diagnostics/` | C++ 与 TFLM 日志诊断代码 |

## 当前优化组合

- **节点 0：** 3×3 普通卷积双输出通道累加，内部窗口直接计算，边缘窗口裁剪。
- **节点 2、4、6：** 1×1 普通卷积双输出通道累加，点积内循环四项展开。
- **节点 1、3、5：** 深度卷积完整窗口零点修正、乘加展开和相邻双窗口复用。
- **节点 7：** 连续通道 MEAN 快路径。
- **节点 8、9、10：** 保留 TFLM 通用实现。

这些优化方法基于当前固定模型的算子和张量形状。扩展到其他模型时，应先运行全节点逐元素验证，再测量性能与资源占用。

## CH585M 移植与板测结论

CH585M 在 78 MHz、WCH GCC 15、`-O2` 下复用了 CH582F 的优化内核组合。在随机权重模型、10 段 Log-Mel 输入的对照中，优化路径比同板的 TFLM 参考路径快约 **4.49 倍**。两种权重版本和两类输入均通过逐节点校验。 [CH585M 移植与板测记录](https://github.com/kendtank/TFLM-Platform-CH585/blob/main/README.md)

| 实验 | 结果与适用条件 |
|---|---|
| 编译目标 | 同一优化路径启用 RISC-V B 扩展后耗时减少约 8.8%。在 B 组上加 WCH XW 的额外降幅约 0.02% |
| 热点与内核 | 热力图定位 Conv2D。节点 2 的权重和修正 C++ 版本领先两份通过校验的手写汇编候选。修正扩展到普通卷积后，同组整网 `Invoke()` 耗时减少约 3.49%，各层收益不同 |
| 主频 | 另一组 `-Os` Bark 基准从 62.4 MHz 提到 78 MHz，`Invoke()` 仅缩短约 1%。该对照提示需继续检查存储访问和生成代码 |
| 模型数据位置 | 同一 78 MHz 固件将 15,480 B 的完整模型从 CodeFlash 复制到内部 SRAM，`Invoke()` 中位数由 **415.15 ms 降至 264.07 ms**，减少 **36.39%**，输出一致。算子代码位置与 24 KiB 的 arena 配置相同 |
| 外设与 Flash 时序 | 单独关闭 NFC 主时钟和 LCD 时钟，两组推理周期均与基线一致。依赖读取循环中 Flash 耗时约为 SRAM 的 5 倍。公开资料未给出当前 Flash 等待周期数，封版沿用 WCH SDK 时序 |

存储对照使用随机权重和固定量化零输入。`Invoke()` 计时从输入填充和模型复制完成后开始。ESP32-C3 的 INT8 模型参考值为 **160 MHz、32.5 ms**，同样仅计 `Invoke()`，按 C3 组件源码读取映射 Flash 中的模型。跨平台结果用于比较时延量级，模型二进制、输入和完整构建配置仍需统一后才能归因。 [CH585M 存储实验与原始日志](https://github.com/kendtank/TFLM-Platform-CH585/tree/main/tests/ch585_memory)

## 端侧推理跨平台移植与性能工程方法论

### 1. 完成框架移植与板上验收

- 核对目标平台 SDK、工具链、ISA、ABI、启动代码和链接脚本，接通 TFLM 的系统初始化、日志和计时接口。先确认固件可编译、链接和烧录，再在目标板运行 Hello World，核对推理输出。
- 接入目标模型，验证算子注册、`AllocateTensors()`、`Invoke()` 和参考输出。固定模型二进制、输入、量化参数、TFLM 版本和编译选项，建立可复现的正确性、时延和资源基线。

### 2. 定位模型热点并优化算子

- 采集逐节点周期并生成热力图，结合算子类型、张量形状和整网耗时占比挑选热点。正式测量 `Invoke()` 时关闭逐节点 profiler，预热后重复测量。模型加载、输入准备和端到端耗时分别记录。
- 根据算子特性优化 C++ 内核。普通卷积采用多输出通道复用、独立累加链和定宽循环展开。深度卷积评估相邻窗口复用与边缘快路径。量化路径检查内联和零点修正外提，并验证舍入、饱和与累加范围。
- 对照 C++ 源码检查编译后的反汇编，比较展开前后的访存、地址计算、分支和寄存器溢出。先根据生成指令调整 C++，再用手写或内联汇编验证具体指令序列。候选实现通过逐元素校验后，再看单节点和整网收益。
- 将峰值 RAM 纳入算子优化验收，与基线比较 tensor arena、scratch、栈和堆，同时记录代码 Flash 增量。优先复用现有缓冲区，把允许的峰值 RAM 增量设为零。独立评估需要额外 SRAM 的存储布局方案，并明确占用与收益。

### 3. 验证存储、时钟与硬件加速

- 用 map 和 ELF 核对模型原件、权重副本、算子代码和 arena 的位置。分别比较从 Flash 或 SRAM 读取权重、从 Flash 或 SRAM 执行热点代码。记录 Flash 容量和分区、运行时峰值 RAM、启动搬运成本与稳态时延收益。
- 固定模型和内核，逐项切换 CPU 主频、Flash 时序和外设门控，读回寄存器确认状态。Flash 时序以原厂支持的设置为基线。只有在适用频率和稳定性有依据时才试验新时序。NFC、LCD 等外设通过同固件开关对照确认是否影响当前工况。
- 对 SIMD、DSP、专用 MAC 或 NPU，先核对算子覆盖、数据布局、对齐和量化语义，再实测权重打包、数据搬运、同步和回退算子的开销。用整网时延和峰值 RAM 判断收益，有功耗约束时同步测量能耗。CH585M 的 B 与 XW 结果属于编译目标对照，专用 AI 加速器收益仍待评估。

### 4. 完成回归、实验报告与归档

- 用代表性真实输入、量化零输入和边界值逐节点逐元素校验。将候选内核扩展到其他层后复测整图时延、代码体积和峰值 RAM，记录有收益和有回退的节点。业务准确率和端到端时延分别验收。
- 实验报告写明假设、对照组、变量、计时边界、重复次数、结果和适用范围。保留未带来收益的候选及原因，并在结论中注明最终采用的实现与资源成本。
- 归档工具链与构建选项、模型和测试输入版本、构建烧录命令、固件变体、map、反汇编、逐节点数据、热力图和原始日志。README 汇总平台状态、部署结论与报告入口，供后续平台移植复现。

## 维护者

kendtank <kendtank@163.com>

## 致谢

感谢 [TensorFlow Lite for Microcontrollers（TFLM）开源项目](https://github.com/tensorflow/tflite-micro)及其贡献者提供推理框架，感谢[沁恒微电子](https://www.wch.cn/)提供 CH582F 芯片、SDK 和开发资料。
