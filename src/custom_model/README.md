# CH582F 自定义 INT8 模型示例

整模型参考版与优化版的构建、烧录及输出对照见 [A/B 测试](ab/README.md)。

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

## 逐算子性能基准

基准和 profiler 固件均使用 GCC 8.2.0、`-O2`、`rv32imac`、`ilp32`、60 MHz、同一个 INT8 模型和 16 KiB Arena，输入填充量化零点（实数 0）。

本次基准首轮 `2483460 µs` 作为预热。后五轮为 `2483398 / 2483398 / 2483396 / 2483398 / 2483398 µs`，平均约 `2483398 µs`。六轮均输出 `0`，并打印 `test_model: passed`。链接器统计 Flash 为 `147324 B`，RAM 为 `21648 B`。

使用默认 MRS GCC 8.2.0 构建 profiler 固件：

```bash
make -j8 EXAMPLE=custom_model OPT=O2 PROFILE=1
```

烧录 `obj/custom_model/O2/profile/CH582F_LiteRT.hex`，按上文打开 USB CDC 串口。跳过首轮，保存后续五轮完整日志，再对照基准输出与耗时。

- `profile_node` 按执行顺序给出节点编号、算子标签和 tick。
- `profile_tag` 由 `LogTicksPerTagCsv()` 按算子标签输出调用次数和累计 tick。用 `total_ticks / invoke_ticks` 计算占整轮推理的比例。
- `profile_total` 给出时钟频率、整次 `Invoke()` 的 tick 和节点 tick 之和。节点事件也包含 TFLM 每个节点执行后的临时分配清理。
- `profile_invalid` 表示事件数量或完成次数不匹配，或者超过 32 个事件槽。丢弃这一轮。

计时区间内只记录 tick，CSV 在 `Invoke()` 返回后打印。Profiler 数据用于判断热点，优化后的整模型耗时应继续用基准构建方式测量。

### CH582F 实机热点

首轮作为预热。第 2 至 6 轮均记录到 11 个节点，INT8 输出均为 `0`，输出量化参数与基准一致，五轮均打印 `test_model: passed`。整轮 `Invoke()` 平均为 **148,994,227.2 tick（2,483.237 ms）**，基准平均约 2,483.398 ms。两者相差约 0.16 ms，该差值仅用于核对测量量级。节点合计与整轮平均相差 5,971.0 tick（99.5 µs）。占比以整轮 `Invoke()` 为分母。

| 算子 | 每轮调用次数 | 每轮平均 tick | 每轮平均耗时 (ms) | 占比 |
| --- | ---: | ---: | ---: | ---: |
| `CONV_2D` | 4 | 112,273,549.4 | 1,871.226 | 75.354% |
| `DEPTHWISE_CONV_2D` | 3 | 34,989,453.2 | 583.158 | 23.484% |
| `MEAN` | 1 | 1,589,296.0 | 26.488 | 1.067% |
| `FULLY_CONNECTED` | 2 | 130,261.6 | 2.171 | 0.087% |
| `LOGISTIC` | 1 | 5,696.0 | 0.095 | 0.004% |

| 节点 | 算子 | 平均 tick | 平均耗时 (ms) | 占比 |
| ---: | --- | ---: | ---: | ---: |
| 0 | `CONV_2D` | 36,993,762.4 | 616.563 | 24.829% |
| 1 | `DEPTHWISE_CONV_2D` | 20,951,483.2 | 349.191 | 14.062% |
| 2 | `CONV_2D` | 38,974,670.0 | 649.578 | 26.159% |
| 3 | `DEPTHWISE_CONV_2D` | 10,482,574.0 | 174.710 | 7.036% |
| 4 | `CONV_2D` | 23,342,034.0 | 389.034 | 15.666% |
| 5 | `DEPTHWISE_CONV_2D` | 3,555,396.0 | 59.257 | 2.386% |
| 6 | `CONV_2D` | 12,963,083.0 | 216.051 | 8.700% |
| 7 | `MEAN` | 1,589,296.0 | 26.488 | 1.067% |
| 8 | `FULLY_CONNECTED` | 122,722.6 | 2.045 | 0.082% |
| 9 | `FULLY_CONNECTED` | 7,539.0 | 0.126 | 0.005% |
| 10 | `LOGISTIC` | 5,696.0 | 0.095 | 0.004% |

`CONV_2D` 和 `DEPTHWISE_CONV_2D` 合计占 **98.84%**。单个节点中，`CONV_2D` 的节点 2（649.6 ms）和节点 0（616.6 ms）耗时最高。

### 节点 2 的 INT8 `1×1` 卷积实验

固件内嵌模型显示，节点 2 的输入、权重、偏置和输出形状分别为 `[1,14,20,12]`、`[24,1,1,12]`、`[24]` 和 `[1,14,20,24]`。步幅和膨胀均为 1，`SAME` 实际无需补零。权重按 24 个输出通道量化，零点为 0，融合激活为 ReLU6。

先烧录逐元素对照固件。它用量化零点、固定种子的伪随机值、全 `-128`、全 `127` 四组模型输入生成节点 2 的激活，每组比较 6,720 个输出元素。四组都应打印 `max_abs_diff=0`，最后打印 `conv_check: all patterns passed`。

```bash
make -j8 EXAMPLE=custom_model OPT=O2 POINTWISE=2
```

烧录 `obj/custom_model/O2/pointwise-check/CH582F_LiteRT.hex`。随后用快路径固件对比整轮 `time_us`，再用快路径 profiler 固件对比节点 2 的 tick。各跳过首轮，取后五轮。

```bash
make -j8 EXAMPLE=custom_model OPT=O2 POINTWISE=1
make -j8 EXAMPLE=custom_model OPT=O2 POINTWISE=1 PROFILE=1
```

两个 HEX 分别位于 `obj/custom_model/O2/pointwise/` 和 `obj/custom_model/O2/profile/pointwise/`。快路径沿用 TFLM 的逐通道缩放、舍入和饱和，直接将计算结果写入输出张量，无新增 scratch。

CH582F 实机对照中，四组输入各比较 6,720 个元素，共 26,880 个元素，最大绝对差均为 0。性能统计按约定剔除首轮，取接下来的五轮。

| 指标 | 参考实现 | 快路径 | 耗时降幅 |
| --- | ---: | ---: | ---: |
| 整轮 `Invoke()`（关闭 profiler） | 2,483.398 ms | 2,014.139 ms | 18.90% |
| 节点 2（开启 profiler） | 649.578 ms | 169.915 ms | 73.84% |

快路径版整轮五次耗时为 `2014075 / 2014075 / 2014150 / 2014246 / 2014150 µs`，模型输出均为 `0`。Profiler 版节点 2 平均为 10,194,926.6 tick，约为参考实现的 3.82 倍速度。关闭 profiler 时，链接器报告 Flash 从 147,324 B 增至 147,996 B（增加 672 B），RAM 均为 21,648 B。

### 节点 4 的 INT8 `1×1` 卷积实验

节点 4 的输入、权重和输出形状分别为 `[1,7,10,24]`、`[32,1,1,24]` 和 `[1,7,10,32]`。步幅和膨胀均为 1，实际无需补零。权重按输出通道量化，零点为 0，融合激活为 ReLU6。

```bash
make -j8 EXAMPLE=custom_model OPT=O2 POINTWISE=2 POINTWISE_NODE4=1
make -j8 EXAMPLE=custom_model OPT=O2 POINTWISE=1 POINTWISE_NODE4=1
make -j8 EXAMPLE=custom_model OPT=O2 POINTWISE=1 POINTWISE_NODE4=1 PROFILE=1
```

以上三份 HEX 分别位于 `obj/custom_model/O2/pointwise-check/node4/`、`obj/custom_model/O2/pointwise/node4/` 和 `obj/custom_model/O2/profile/pointwise/node4/`。先跑对照版，四组都应打印 `conv_check node=4 elements=2240 max_abs_diff=0`。随后对照仅优化节点 2 的固件，比较整轮耗时（2,014.139 ms）和节点 4 耗时（389.045 ms）。两项性能测量均跳过首轮，取接下来五轮。

实机性能取第 2 至 6 轮，全零输入的最终 INT8 输出均为 `0`，量化参数与基准一致。

| 指标 | 仅优化节点 2 | 同时优化节点 2、4 | 耗时降幅 |
| --- | ---: | ---: | ---: |
| 整轮 `Invoke()`（关闭 profiler） | 2,014.139 ms | 1,719.076 ms | 14.65% |
| 节点 4（开启 profiler） | 389.045 ms | 101.935 ms | 73.80% |

关闭 profiler 的五轮耗时为 `1719116 / 1719115 / 1719016 / 1719115 / 1719017 µs`。节点 4 平均为 6,116,117.2 tick，约加速 3.82 倍。关闭 profiler 的 Flash 由 147,996 B 增至 148,700 B，RAM 均为 21,648 B。

节点 4 的实机逐元素对照已通过。四组输入均打印 `node=4 elements=2240 max_abs_diff=0`，共比较 8,960 个 INT8 输出值，全部与参考实现一致。串口最终打印 `conv_check: all patterns passed`，Arena 实际分配 13,676 B。

### 节点 6 的 INT8 `1×1` 卷积实验

节点 6 的输入、权重和输出形状为 `[1,4,5,32]`、`[48,1,1,32]` 和 `[1,4,5,48]`。步幅和膨胀均为 1，实际无需补零。权重按 48 个输出通道量化，零点为 0，融合激活为 ReLU6。

```bash
make -j8 EXAMPLE=custom_model OPT=O2 POINTWISE=2 POINTWISE_NODE4=1 POINTWISE_NODE6=1
make -j8 EXAMPLE=custom_model OPT=O2 POINTWISE=1 POINTWISE_NODE4=1 POINTWISE_NODE6=1
make -j8 EXAMPLE=custom_model OPT=O2 POINTWISE=1 POINTWISE_NODE4=1 POINTWISE_NODE6=1 PROFILE=1
```

三个 HEX 分别位于 `obj/custom_model/O2/pointwise-check/node6/`、`obj/custom_model/O2/pointwise/node6/` 和 `obj/custom_model/O2/profile/pointwise/node6/`。对照版四组输入均应显示 `node=6 elements=960 max_abs_diff=0`。性能版和 profiler 版都跳过首轮，取后五轮。对照仅优化节点 2、4 的结果，整轮基准为 1,719.076 ms，节点 6 基准为 13,466,268 tick（224.438 ms）。

四组实机对照各比较 960 个输出，共 3,840 个 INT8 值与参考实现逐元素一致，最大绝对差为 0。测速版全零输入的最终输出均为 `0`，量化参数一致。

| 指标 | 优化节点 2、4 | 优化节点 2、4、6 | 耗时降幅 |
| --- | ---: | ---: | ---: |
| 整轮 `Invoke()`（关闭 profiler） | 1,719.076 ms | 1,527.859 ms | 11.12% |
| 节点 6（开启 profiler） | 224.438 ms | 55.772 ms | 75.15% |

测速版第 2 至 6 轮耗时为 `1527857 / 1527857 / 1527857 / 1527865 / 1527857 µs`，节点 6 平均为 3,346,332.4 tick。关闭 profiler 时，Flash 增加 672 B 至 149,372 B，RAM 均为 21,648 B。

### 节点 0 的 INT8 `3×3` 卷积实验

节点 0 的输入为 `[1,53,40,1]`，输出为 `[1,27,20,12]`，步幅为 2。快路径直接计算内部窗口，边缘窗口只对有效输入做乘加，沿用参考实现的逐通道量化。

在节点 2、4、6 快路径的构建参数上加 `STEM_CONV=1` 即可启用节点 0，产物位于对应的 `node6/stem/` 目录。四组实机对照各比较 6,480 个输出，共 25,920 个 INT8 值与参考实现一致。最大绝对差为 0。测速版全零输入的最终输出均为 `0`，量化参数一致。

| 指标 | 优化节点 2、4、6 | 加入节点 0 快路径 | 耗时降幅 |
| --- | ---: | ---: | ---: |
| 整轮 `Invoke()`（关闭 profiler） | 1,527.859 ms | 1,066.801 ms | 30.18% |
| 节点 0（开启 profiler） | 621.935 ms | 127.117 ms | 79.56% |

统计取第 2 至 6 轮。测速版耗时为 `1066802 / 1066801 / 1066802 / 1066801 / 1066801 µs`，节点 0 平均为 7,627,031.0 tick。关闭 profiler 时，Flash 增加 960 B 至 150,332 B，RAM 用量为 21,648 B。

### 节点 1 的 INT8 深度卷积实验

节点 1 使用 `3×3` 深度卷积，步幅为 `(2,1)`，深度乘数为 1。快路径按输出位置裁剪窗口，再沿连续通道做乘加，沿用参考实现的逐通道量化。

在节点 0 的构建参数上加 `DEPTHWISE_NODE1=1` 即可启用节点 1，三种产物均位于对应的 `node6/stem/depthwise1/` 目录。四组实机对照各比较 3,360 个输出，共 13,440 个 INT8 值与参考实现一致，最大绝对差为 0。测速版全零输入的最终输出均为 `0`，量化参数一致。

| 指标 | 加入节点 1 快路径前 | 加入后 | 耗时降幅 |
| --- | ---: | ---: | ---: |
| 整轮 `Invoke()`（关闭 profiler） | 1,066.801 ms | 789.113 ms | 26.03% |
| 节点 1（开启 profiler） | 349.437 ms | 77.414 ms | 77.85% |

统计取第 2 至 6 轮。测速版耗时为 `789107 / 789134 / 789106 / 789109 / 789107 µs`，节点 1 平均为 4,644,848.0 tick。关闭 profiler 时，Flash 增加 992 B 至 151,324 B，链接器报告的 RAM 为 21,648 B。

### 节点 3、5 的 INT8 深度卷积实验

在节点 1 的构建参数上加 `DEPTHWISE_ALL=1`，同时启用节点 3、5 的快路径。三种固件位于对应的 `node6/stem/depthwise1/all/` 目录。

四组实机输入中，节点 3 每组比较 1,680 个 INT8 输出，节点 5 每组比较 640 个，共 9,280 个输出均与参考实现逐元素一致，最大绝对差为 0。整轮测速的全零输入输出为 `0`，输出量化参数一致。

| 指标 | 仅优化深度卷积节点 1 | 同时优化节点 1、3、5 | 耗时降幅 |
| --- | ---: | ---: | ---: |
| 整轮 `Invoke()`（关闭 profiler） | 789.113 ms | 619.286 ms | 21.52% |
| 节点 3（开启 profiler） | 173.994 ms | 39.204 ms | 77.47% |
| 节点 5（开启 profiler） | 59.267 ms | 13.514 ms | 77.20% |

统计取第 2 至 6 轮。测速版耗时为 `619286 / 619285 / 619285 / 619287 / 619286 µs`。关闭 profiler 时，Flash 增加 1,872 B 至 153,196 B，链接器报告的 RAM 仍为 21,648 B。

### 节点 7 的 INT8 `MEAN` 实验

从模型读取的输入与输出形状分别为 `[1,4,5,48]` 和 `[1,48]`，归约轴为 `[1,2]`，`keep_dims=false`，输入和输出的量化零点均为 `-128`。快路径沿连续通道累加 20 个像素，复用参考实现的累加缓冲区和量化计算。其他配置回退到参考实现。

```bash
flags=(EXAMPLE=custom_model OPT=O2 POINTWISE=1 POINTWISE_NODE4=1 POINTWISE_NODE6=1
       STEM_CONV=1 DEPTHWISE_NODE1=1 DEPTHWISE_ALL=1)
make -j8 "${flags[@]}" MEAN_NODE7=2
make -j8 "${flags[@]}" MEAN_NODE7=1
make -j8 "${flags[@]}" MEAN_NODE7=1 PROFILE=1
```

对照版位于 `obj/custom_model/O2/pointwise/node6/stem/depthwise1/all/mean7-check/`，四组输入应各打印 `mean_check node=7 elements=48 max_abs_diff=0`，最后打印 `mean_check: all patterns passed`。测速版位于 `obj/custom_model/O2/pointwise/node6/stem/depthwise1/all/mean7/`，profiler 版位于 `obj/custom_model/O2/profile/pointwise/node6/stem/depthwise1/all/mean7/`。测速版和 profiler 版各采集至少六轮，统计第 2 至 6 轮，对照整轮基准 619.286 ms 和节点 7 基准 27.121 ms。

四组实机输入共对照 192 个 INT8 输出，各组的 `max_abs_diff` 均为 `0`，串口打印 `mean_check: all patterns passed`。全零输入的最终输出仍为 `0`，输出量化参数一致。

| 指标 | 加入节点 7 快路径前 | 加入后 | 耗时降幅 |
| --- | ---: | ---: | ---: |
| 整轮 `Invoke()`（关闭 profiler） | 619.286 ms | 589.389 ms | 4.83% |
| 节点 7（开启 profiler） | 27.121 ms | 1.322 ms | 95.13% |

测速版第 2 至 6 轮耗时为 `589300 / 589448 / 589451 / 589298 / 589450 µs`。节点 7 平均从 1,627,259 tick 降至 79,325 tick，约加速 20.51 倍。关闭 profiler 时，Flash 从 153,196 B 增至 153,788 B，RAM 为 21,648 B，Arena 实际分配为 13,676 B。

### 节点 8、9 的 INT8 `FULLY_CONNECTED` 实验

节点 8 的输入、权重和输出形状为 `[1,48]`、`[24,48]`、`[1,24]`，权重逐通道量化，融合激活为 ReLU6。节点 9 的形状为 `[1,24]`、`[1,24]`、`[1,1]`，权重逐张量量化，无融合激活。两个节点的权重零点均为 0，模型未提供偏置。快路径预先减去输入零点，再按四项展开点积，沿用 TFLM 的量化乘数、移位和激活范围。

```bash
flags=(EXAMPLE=custom_model OPT=O2 POINTWISE=1 POINTWISE_NODE4=1 POINTWISE_NODE6=1
       STEM_CONV=1 DEPTHWISE_NODE1=1 DEPTHWISE_ALL=1 MEAN_NODE7=1)
make -j8 "${flags[@]}" FC_NODES=2
make -j8 "${flags[@]}" FC_NODES=1
make -j8 "${flags[@]}" FC_NODES=1 PROFILE=1
```

三种固件分别位于 `obj/custom_model/O2/pointwise/node6/stem/depthwise1/all/mean7/fc89-check/`、同级的 `fc89/`，以及 `obj/custom_model/O2/profile/pointwise/node6/stem/depthwise1/all/mean7/fc89/`。对照版四组输入各检查节点 8 的 24 个输出和节点 9 的 1 个输出，共 100 个值。每组的两个节点均应打印 `max_abs_diff=0`，最终显示 `fc_check: all patterns passed`。

测速版与 profiler 版各采集至少六轮，统计第 2 至 6 轮。基准为上一轮节点 7 快路径固件，整轮推理为 589.389 ms，节点 8 为 123,138 tick（2.052 ms），节点 9 为 7,647 tick（0.127 ms）。

四组实机输入共比较 100 个 INT8 输出，最大绝对差为 0。全零输入的最终输出为 `0`，输出量化参数一致。

| 指标 | 参考全连接 | 启用节点 8、9 快路径 | 耗时变化 |
| --- | ---: | ---: | ---: |
| 节点 8（开启 profiler） | 2.052 ms | 1.497 ms | −27.07% |
| 节点 9（开启 profiler） | 0.127 ms | 0.149 ms | +17.10% |
| 整轮 `Invoke()`（关闭 profiler） | 589.389 ms | 592.916 ms | +0.60% |

测速版第 2 至 6 轮为 `592918 / 592916 / 592915 / 592915 / 592917 µs`。开启 profiler 时，整轮平均从 587.549 ms 增至 588.584 ms，其中节点 0 的平均耗时从 125.046 ms 增至 126.777 ms。此次实验观测到节点 8 局部提速，整轮推理耗时上升。关闭 profiler 时，Flash 从 153,788 B 增至 154,908 B，RAM 均为 21,648 B。
