# CH582F LiteRT Micro 移植工程

本工程用于学习和验证 LiteRT for Microcontrollers（也称 TensorFlow Lite Micro，简称 TFLM）在沁恒 CH582F 上的移植。

默认固件运行 TFLM Hello World 示例，通过 USB CDC 输出正弦近似结果、误差和推理耗时。编译烧录后打开 USB 串口，四个测试输入均通过时会看到 `hello_world: passed`。

## 硬件与资源

- 芯片：CH582F
- CPU：沁恒青稞 RISC-V
- 工程链接脚本配置：448 KB Code Flash、32 KB RAM
- 开发环境：Ubuntu + MounRiver Studio

上面的容量是当前工程的链接配置。实际可用于模型的内存还需要扣除程序、栈、外设和协议栈等占用。

## 当前目录

| 路径 | 用途 |
| --- | --- |
| `src/hello_world/` | Hello World 示例入口和推理逻辑 |
| `StdPeriphDriver/` | 沁恒 CH58x 外设驱动、头文件及芯片支持库 |
| `StdPeriphDriver/libISP583.a` | SDK 提供的预编译库，工程链接可能需要，保留并纳入版本管理 |
| `Startup/` | 芯片复位后的启动和中断向量代码 |
| `RVMSIS/` | RISC-V 内核寄存器、中断等底层支持 |
| `Ld/` | 链接脚本，定义 Flash、RAM 和各程序段的布局 |
| `.project` | MRS 工程名称和项目类型 |
| `.cproject` | MRS 编译选项、头文件路径、链接和源文件配置 |
| `.template` | MRS 创建工程时附带的配置文件 |
| `CH582F_LiteRT.launch` | MRS 运行和调试配置 |
| `CH582F_LiteRT.wvproj` | MRS 附带的项目文件 |

平台相关代码位于 `platform/ch582f/`，模型数组位于 `models/`。早期的 C++ 和日志检查保存在 `examples/diagnostics/`。自定义 INT8 模型有独立的固件入口，构建和烧录步骤见[自定义模型示例](src/custom_model/README.md)。

构建、烧录和日志查看命令见 [构建烧录日志命令](构建烧录日志命令.md)。

自定义模型的性能基准、复测命令和实测数据见 [整模型 A/B 测试](src/custom_model/ab/README.md)。逐节点优化历史见 [算子优化实验](docs/自定义模型算子优化实验.md)。
