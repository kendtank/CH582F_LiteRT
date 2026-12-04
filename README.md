# CH582F LiteRT Micro 移植工程

本工程用于学习和验证 LiteRT for Microcontrollers（也称 TensorFlow Lite Micro，简称 TFLM）在沁恒 CH582F 上的移植。

当前阶段：MRS 基础工程，尚未集成 TFLM、模型或推理代码。

## 硬件与资源

- 芯片：CH582F
- CPU：沁恒青稞 RISC-V
- 工程链接脚本配置：448 KB Code Flash、32 KB RAM
- 开发环境：Ubuntu + MounRiver Studio

上面的容量是当前工程的链接配置。实际可用于模型的内存还需要扣除程序、栈、外设和协议栈等占用。

## 当前目录

| 路径 | 用途 |
| --- | --- |
| `src/` | 应用入口和项目自己的代码 |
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

## 后续建议结构

以下目录在需要时再创建：

```text
src/                 项目自己的应用和推理接口
platform/ch582f/     CH582F 平台适配，如日志、计时、系统初始化
models/              模型字节数组、模型来源及输入输出说明
third_party/         TFLM 和所需第三方依赖，记录来源和版本
docs/                移植步骤、测试结果和内存分析


/home/kend/Guanxin/work/CH58X/flash_ch582f.sh  /home/kend/Guanxin/work/CH58X/CH583/CH582_USB_ISP.INI  /home/kend/Guanxin/work/CH58X/WorkSpeace/CH582F_LiteRT/obj/CH582F_LiteRT.hex