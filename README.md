# CH582F LiteRT 移植与端侧推理验证

本项目记录 LiteRT for Microcontrollers（TensorFlow Lite Micro，简称 TFLM）在沁恒 CH582F 上的移植、模型运行和算子优化过程。项目从 MRS 工程与 RISC-V 构建链入手，完成 TFLM 平台适配、Hello World 板上推理、自定义 INT8 模型集成，并建立了通用实现与优化实现的全节点对照验证流程。

**当前状态：** CH582F 上的固定 INT8 测试模型已完成板上全节点正确性、性能和资源对照。本项目沉淀了 TFLM 移植、平台适配、算子优化与逐元素验证流程，为评估 CH 系列芯片的端侧 AI 部署提供工程基础。后续将评估向 CH585M 系列、CH587 系列等平台移植，并继续研究适用的优化内核。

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

## 后续方向

后续工作方向包括评估并移植适用的 RISC-V 加速内核、针对热点算子开展手写汇编实验，以及把 TFLM 移植和验证流程扩展到 CH585M 系列、CH587 系列等芯片，为公司构建覆盖更多 CH 系列芯片的端侧 AI 部署能力积累验证经验。每个新型号都需要单独核对芯片支持库、启动配置、构建工具链、平台接口、内存布局，并重新运行全节点正确性与性能测试。上述内核和新芯片系列工作目前尚未开展。

## 维护者

kendtank <kendtank@163.com>

## 致谢

感谢 [TensorFlow Lite for Microcontrollers（TFLM）开源项目](https://github.com/tensorflow/tflite-micro)及其贡献者提供推理框架，感谢[沁恒微电子](https://www.wch.cn/)提供 CH582F 芯片、SDK 和开发资料。
