# 移植诊断示例

保存 CH582F 移植初期用于检查 C++ 运行环境和 TFLM 日志链路的小程序。

| 文件 | 用途 |
|---|---|
| `cpp17_check.cc` | 检查 C++17 编译支持及全局对象构造，构造完成后 `cpp_constructor_check` 为 17 |
| `tflm_log_check.cc` | 调用 TFLM 平台初始化，通过 `MicroPrintf` 输出测试日志 |
| `cdc_cpp_check.c` | 提供 `cdc_cpp_check_run()`，初始化 USB CDC，循环输出语言版本、构造结果和 TFLM 日志 |

根目录 Makefile 将本目录排除在固件源码列表之外。需要复用这些检查时，将对应源文件加入构建，并由固件入口调用 `cdc_cpp_check_run()`。该函数持续循环运行。

日常推理验证入口见 [Hello World 示例](../../src/hello_world/README.md)，构建与串口操作见[构建烧录日志命令](../../构建烧录日志命令.md)。
