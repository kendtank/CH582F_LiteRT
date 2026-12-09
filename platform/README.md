# CH582F 平台适配

`ch582f/` 提供 TFLM 在 CH582F 上使用的日志、计时、初始化和 USB CDC 支持。芯片外设驱动位于根目录 `StdPeriphDriver/`。

| 文件 | 用途 |
|---|---|
| `ch582f/tflm_debug_log.cc` | 实现 `DebugLog` 和 `DebugVsnprintf`，将 TFLM 日志发送到 USB CDC |
| `ch582f/tflm_micro_time.cc` | 读取 SysTick，使用系统时钟频率提供 TFLM tick 计时接口 |
| `ch582f/tflm_system_setup.cc` | 在 `InitializeTarget()` 中将 SysTick 配置为自由运行计数器 |
| `ch582f/usb_cdc.c/.h` | USB CDC 枚举、就绪检查、发送及初始化和释放接口 |
| `ch582f/c_runtime_hooks.c` | 提供 C 运行库需要的 `_init` 和 `_fini` 钩子 |

根目录 Makefile 将这些适配文件加入构建，并排除 TFLM 同名默认日志、计时和系统初始化实现。各示例入口负责配置系统时钟、初始化 USB CDC，并调用 TFLM 平台初始化。

SysTick 与主机时间的对照方法和实测结果见[计时测试](../src/timing_test/README.md)。
