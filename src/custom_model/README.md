# CH582F 自定义 INT8 模型示例

示例使用 `models/test_model/` 中的 INT8 模型数组。当前模型的输入为 `[1, 53, 40, 1]`，输出为单个 INT8 值。每轮用输入量化零点填满张量（对应实数 0），执行推理并通过 USB CDC 输出结果。模型使用随机初始化权重，示例用于检查推理流程和测量耗时。

## 构建与烧录

在仓库根目录执行。若 MounRiver Studio 安装在其他位置，将 `MRS_TOOLCHAIN` 改为实际的工具链目录。

```bash
export MRS_TOOLCHAIN="/usr/share/MRS3/MRS-linux-x64/resources/app/resources/linux/components/WCH/Toolchain/RISC-V Embedded GCC"
make -j"$(nproc)" EXAMPLE=custom_model
```

烧录 `obj/custom_model/CH582F_LiteRT.hex`。按仓库的 USB ISP 步骤操作，将命令中的 HEX 路径换成这个文件。[USB ISP 烧录步骤](../../构建烧录日志命令.md#usb-isp-烧录)

## 查看日志

烧录后连接开发板，打开实际枚举的 USB CDC 串口。

```bash
ls /dev/ttyACM*
picocom -b 115200 /dev/ttyACM0
```

以下是 GCC 8.2.0、`-Os` 参考固件的实机日志摘录。

```text
[RecordingMicroAllocator] Arena allocation total 13676 bytes
[RecordingMicroAllocator] Arena allocation tail 3596 bytes
test_model input_zp=-1 output=0 output_scale_u=3906 output_zp=-128 time_us=4964930
test_model: passed
test_model input_zp=-1 output=0 output_scale_u=3906 output_zp=-128 time_us=4964993
test_model: passed
```

张量 Arena 预留 16 KiB，实测分配 13,676 字节。两轮推理均通过，每轮耗时约 4.965 秒。

`output` 是 INT8 原始输出，`output_scale_u` 是量化比例乘以一百万后取整的值，`output_zp` 是输出零点。`time_us` 是 `Invoke()` 的耗时，单位为微秒。`test_model: passed` 表示本轮推理执行成功。

如需重新导出模型并更新固件里的数组，参见[模型导出流程](../../model_pipeline/README.md)。

## 性能验证

| 想查什么 | 文档 |
| --- | --- |
| 整模型优化前后对照、复测命令和实机基准 | [整模型 A/B 测试](ab/README.md) |
| Profiler 构建、参考版热点、各节点对照和优化记录 | [算子优化实验](../../docs/自定义模型算子优化实验.md) |
| 用历史数据或新串口日志对比 A/B/C 热力图 | [热力图脚本](profile/README.md) |
| GCC 8.2.0、GCC 12.2.0 和 `-Os`、`-O2` 实测 | [工具链对比](../../docs/自定义模型工具链对比.md) |

## 总结

模型算子优化之后速度为默认TFLM实现的 **4.23 倍**，耗时降低 **76.39%**， 从2.48s降低到0.58s。精度损失误差为0


TODO：下一轮节点优化以 A/B 优化版的 **586.359 ms** 为整轮基准。例如: 看 GCC 8.2.0 在 rv32imac 下生成的点积内循环汇编，确认每个输出通道是否重复加载输入、重复减输入零点，以及循环展开后有没有寄存器溢出导致的栈访问。根据汇编选一个改动单独测。
