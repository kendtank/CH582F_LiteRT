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

## GCC 8.2.0 与 GCC 12.2.0 对照

保持同一个 INT8 模型、全零输入、CH582F 60 MHz 系统时钟和 `-Os`/`-O2` 优化级别，对比两套 MRS RISC-V GCC 工具链。Flash 和 RAM 取自链接器的内存区域统计，推理耗时取串口日志中的 `time_us`。

```bash
# GCC 8.2.0
make -j8 EXAMPLE=custom_model OPT=Os TOOLCHAIN="/usr/share/MRS3/MRS-linux-x64/resources/app/resources/linux/components/WCH/Toolchain/RISC-V Embedded GCC" TOOLCHAIN_PREFIX=riscv-none-embed-
make -j8 EXAMPLE=custom_model OPT=O2 TOOLCHAIN="/usr/share/MRS3/MRS-linux-x64/resources/app/resources/linux/components/WCH/Toolchain/RISC-V Embedded GCC" TOOLCHAIN_PREFIX=riscv-none-embed-

# GCC 12.2.0
GCC12="/usr/share/MRS3/MRS-linux-x64/resources/app/resources/linux/components/WCH/Toolchain/RISC-V Embedded GCC12"
make -j8 EXAMPLE=custom_model OPT=Os TOOLCHAIN="$GCC12" TOOLCHAIN_PREFIX=riscv-wch-elf-
make -j8 EXAMPLE=custom_model OPT=O2 TOOLCHAIN="$GCC12" TOOLCHAIN_PREFIX=riscv-wch-elf-
```

| 工具链 | 优化级别 | Flash (B) | RAM (B) | `Invoke()` 实测平均值 | INT8 输出 |
| --- | --- | ---: | ---: | ---: | ---: |
| GCC 8.2.0 | `-Os` | 123,668 | 21,400 | 4,964,962 µs | 0 |
| GCC 8.2.0 | `-O2` | 147,324 | 21,648 | 2,483,375 µs | 0 |
| GCC 12.2.0 | `-Os` | 116,346 | 22,274 | 4,975,350 µs | 0 |
| GCC 12.2.0 | `-O2` | 126,241 | 22,769 | 2,864,759 µs | 0 |

四种组合都成功编译、链接并在板上输出 `test_model: passed`，全零输入的 INT8 输出均为 `0`，量化参数也一致。GCC 12 的 `-Os` 比 GCC 8 的 `-Os` 少 7,322 B Flash，但多 874 B RAM，平均推理耗时慢约 0.2%。GCC 12 的 `-O2` 比 GCC 8 的 `-O2` 少 21,083 B Flash，但多 1,121 B RAM，平均推理耗时慢约 15.4%。在本次模型和输入下，GCC 8 的 `-O2` 耗时最低。
