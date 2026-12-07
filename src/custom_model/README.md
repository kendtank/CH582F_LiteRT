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

以下是当前独立示例烧录到 CH582F 后的 USB CDC 日志摘录。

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

## `-Os` 与 `-O2` 对照

使用同一套 MRS RISC-V GCC、同一个模型和全零输入。`OPT` 选择编译优化级别，两份固件分别输出，方便交替烧录。

```bash
make -j8 EXAMPLE=custom_model OPT=Os
make -j8 EXAMPLE=custom_model OPT=O2
```

Flash 和 RAM 取自链接器的内存区域统计。推理耗时取串口日志中的 `time_us`。

| 优化级别 | HEX 路径 | Flash (B) | RAM (B) | `Invoke()` 实测 | INT8 输出 |
| --- | --- | ---: | ---: | --- | --- |
| `-Os` | `obj/custom_model/CH582F_LiteRT.hex` | 123,668 | 21,400 | 4,964,930 / 4,964,993 µs | 0 |
| `-O2` | `obj/custom_model/O2/CH582F_LiteRT.hex` | 147,324 | 21,648 | 2,483,307 / 2,483,398 / 2,483,398 / 2,483,396 µs | 0 |

`-Os` 两轮平均耗时 4.965 秒，`-O2` 四轮平均耗时 2.483 秒，耗时减少约 50.0%（约 2.00 倍加速）。`-O2` 增加 23,656 B Flash（19.1%）和 248 B RAM（1.2%）。本次全零输入下，两组 INT8 输出均为 `0`，日志中的输出量化参数一致，所有轮次均通过。
