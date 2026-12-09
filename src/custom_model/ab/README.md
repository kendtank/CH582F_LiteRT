# 自定义 INT8 模型 A/B 测试

参考版使用项目内的 TFLM 参考内核。优化版启用已验证的卷积节点 0、2、4、6，深度卷积节点 1、3、5，以及 `MEAN` 节点 7。两版的全连接和 `LOGISTIC` 都使用参考实现。固定 GCC 8.2.0、`-O2`、`rv32imac`、`ilp32`、60 MHz、16 KiB Arena 和 `models/test_model/model_int8_data.cc`。

在项目根目录构建。前两份固件用于正式测速，后两份用于节点输出诊断。

```bash
make -j8 EXAMPLE=custom_model OPT=O2 AB=reference
make -j8 EXAMPLE=custom_model OPT=O2 AB=optimized
make -j8 EXAMPLE=custom_model OPT=O2 AB=reference AB_TRACE=1
make -j8 EXAMPLE=custom_model OPT=O2 AB=optimized AB_TRACE=1
```

每份固件循环输出测试批次，每批有 17 条记录。记录 0–5 为六轮量化全零输入，另有一条全范围伪随机、一条最小值、一条最大值和八条固定种子的低幅伪随机输入。两版生成相同的 INT8 输入字节，日志包含输入校验值、原始输出和精确的输出量化参数。计时版只测 `Invoke()`，统计全零输入第 2 至 6 轮的中位数和范围。节点诊断版在各算子结束时计算输出校验值，避免 Arena 复用覆盖中间结果。校验值一致可以帮助检查中间结果，最终输出则逐值对照。

用同一块板测试四份 HEX。每次进入 USB ISP 模式后执行烧录命令，等串口重新出现再单独执行采集命令。看到一整批从 `ab_begin` 到 `ab_end,17` 后，按 `Ctrl-A`、`Ctrl-Q` 退出 `picocom`。串口设备号以实际枚举为准。

```bash
ROOT=/home/kend/Guanxin/work/CH58X
LOG=/tmp/ch582f-model-ab
mkdir -p "$LOG"
variant=reference  # 依次使用 reference、optimized、reference-trace、optimized-trace
"$ROOT/flash_ch582f.sh" "$ROOT/CH583/CH582_USB_ISP.INI" \
  "$PWD/obj/custom_model/O2/ab/$variant/CH582F_LiteRT.hex"
```

```bash
script -q -e -f -c 'picocom -b 115200 /dev/ttyACM0' "$LOG/$variant.log"
```

采集后比较两对日志。

```bash
python3 src/custom_model/ab/compare.py "$LOG/reference.log" "$LOG/optimized.log"
python3 src/custom_model/ab/compare.py --trace "$LOG/reference-trace.log" "$LOG/optimized-trace.log"
```

## 实机结果

同一块 CH582F 上，全零输入取第 2 至 6 轮的 `Invoke()` 耗时。优化版速度为参考版的 **4.23 倍**，耗时降低 **76.39%**。

| 指标 | 参考版 | 优化版 |
| --- | ---: | ---: |
| 耗时中位数 | 2,483.110 ms | 586.359 ms |
| 耗时范围 | 2,483.031–2,483.115 ms | 586.358–586.453 ms |
| Flash（链接器） | 147,532 B | 154,012 B |
| RAM（链接器） | 21,648 B | 21,648 B |
| Arena 实际分配 | 13,676 B | 13,676 B |

两对固件各有 17/17 条最终 INT8 输出与对应参考版逐值一致，最大绝对差为 0，输入校验值和输出量化参数也一致。
诊断版的 187 条节点输出校验值（17 条记录 × 11 个节点）全部一致。
以上结果验证了本批合成输入的输出一致性，任务准确率需要另用带标签的真实样本评估。

## C1：节点 2 双通道累加

`AB=node2-pair` 在 B（`AB=optimized`）的基础上，只将节点 2 的 `1×1` INT8 卷积改成两个输出通道共用一次输入读取和输入零点校正。两个累加器分别使用原来的权重和偏置，保留各通道的量化乘数、移位和激活范围。节点 4、6 继续使用 B 的卷积内核。

### 构建和验收

```bash
# 精确比对节点 2 与 TFLM 参考实现的每个 INT8 输出
make -j8 EXAMPLE=custom_model OPT=O2 POINTWISE=2 NODE2_PAIR=1

# B/C1 整轮测速（无 profiler）
make -j8 EXAMPLE=custom_model OPT=O2 AB=optimized
make -j8 EXAMPLE=custom_model OPT=O2 AB=node2-pair

# C1 逐节点 profiler（在 B 的完整算子组合上启用实验）
make -j8 EXAMPLE=custom_model OPT=O2 PROFILE=1 \
  POINTWISE=1 POINTWISE_NODE4=1 POINTWISE_NODE6=1 \
  STEM_CONV=1 DEPTHWISE_NODE1=1 DEPTHWISE_ALL=1 MEAN_NODE7=1 NODE2_PAIR=1
```

以 `obj/custom_model/O2/` 为起点，烧录目录如下。每个目录下的固件文件名均为 `CH582F_LiteRT.hex`。

| 固件 | 目录 | 看什么 |
| --- | --- | --- |
| 节点 2 逐值对照 | `pointwise-check/node2-pair/` | 四组分别报告 `conv_check node=2 elements=6720 max_abs_diff=0`，最后报告 `conv_check: all patterns passed` |
| B 整轮测速 | `ab/optimized/` | 采集到 `ab_end,17`，保存为 `build/b.log` |
| C1 整轮测速 | `ab/node2-pair/` | 采集到 `ab_end,17`，保存为 `build/c1.log` |
| C1 profiler | `profile/pointwise/node6/stem/depthwise1/all/mean7/node2-pair/` | 至少采集到第 6 轮 `profile_total`，保存为 `build/c1-profile.log` |

烧录和采集沿用上文。对照 B/C1 的 17 条最终 INT8 输出以及整轮耗时：

```bash
python3 src/custom_model/ab/compare.py --baseline optimized --candidate node2-pair \
  build/b.log build/c1.log
```

也可以给 B 和 C1 的测速命令同时加 `AB_TRACE=1`，用各自的 `*-trace/` 固件采集日志，并在比较命令中加 `--trace`，检查所有节点的输出校验值。

把 C1 profiler 日志加进热力图：

```bash
python3 src/custom_model/profile/heatmap.py \
  B=src/custom_model/profile/model-b-sample.csv C1=build/c1-profile.log \
  --svg build/model-b-c1-heatmap.svg
```

以 B 的节点 2 历史记录 **169.908 ms** 检查方向，以同板复测的 B/C1 整轮中位数判断是否有收益。B 的历史整轮中位数为 **586.359 ms**。两组数据分别来自打开和关闭 profiler 的固件。

### 编译检查

GCC 8.2.0 `-O2` 已成功生成逐值对照、测速和 profiler 固件。关闭 profiler 时，Flash 从 B 的 154,012 B 增至 C1 的 154,092 B，链接器报告的 RAM 都是 21,648 B。反汇编中，C1 的点积内循环每次读取一个输入和两个权重，一次零点校正供两次乘法使用，循环内没有栈读写。节点输出和实机耗时待上板验证。

## C2：全部卷积节点

`AB=conv-c2` 覆盖模型里四个 `CONV_2D` 节点（0、2、4、6）和三个 `DEPTHWISE_CONV_2D` 节点（1、3、5）。普通卷积每次计算两个输出通道，共用一次输入读取和零点校正。深度卷积对完整的 `3×3` 窗口预先合并输入零点校正，以两个通道为一组展开九个乘加；边缘继续按有效窗口计算。C2 沿用 B 的 `MEAN`，全连接和 `LOGISTIC` 保持 TFLM 通用实现。

```bash
make -j8 EXAMPLE=custom_model OPT=O2 AB=reference
make -j8 EXAMPLE=custom_model OPT=O2 AB=conv-c2

C2_FLAGS=(EXAMPLE=custom_model OPT=O2 POINTWISE_NODE4=1 POINTWISE_NODE6=1
          STEM_CONV=1 DEPTHWISE_NODE1=1 DEPTHWISE_ALL=1 CONV_C2=1)
make -j8 "${C2_FLAGS[@]}" POINTWISE=2
make -j8 "${C2_FLAGS[@]}" POINTWISE=1 MEAN_NODE7=1 PROFILE=1
```

| 固件 | `obj/custom_model/O2/` 下的 HEX 目录 | 采集日志 |
| --- | --- | --- |
| C2 七节点逐值检查 | `pointwise-check/node6/stem/depthwise1/all/conv-c2/` | `check.log` |
| A（TFLM 通用实现）整轮测速 | `ab/reference/` | `a.log` |
| C2 整轮测速 | `ab/conv-c2/` | `c2.log` |
| C2 profiler | `profile/pointwise/node6/stem/depthwise1/all/mean7/conv-c2/` | `c2-profile.log` |

逐值检查固件在四种输入下，将七个节点的每个 INT8 输出与同一算子的 TFLM 参考结果比较。每种输入应有七条 `max_abs_diff=0`，最终打印 `conv_check: all patterns passed`。A 和 C2 的测速日志各采集一批，以 `ab_end,17` 为结束；profiler 日志至少包含第 1–6 轮。

```bash
LOG="$PWD/build/conv-c2/board"
python3 src/custom_model/ab/compare.py --candidate conv-c2 "$LOG/a.log" "$LOG/c2.log"
python3 src/custom_model/ab/compare.py --baseline node2-pair --candidate conv-c2 \
  build/node2-pair/board/c1.log "$LOG/c2.log"
python3 src/custom_model/profile/heatmap.py \
  A=src/custom_model/profile/model-a-sample.csv \
  B=src/custom_model/profile/model-b-sample.csv \
  C1=build/node2-pair/board/c1-profile.log C2="$LOG/c2-profile.log" \
  --svg "$LOG/heatmap.svg"
```

整轮比较使用关闭 profiler 的第 2–6 轮耗时中位数，并逐值对比 17 条最终输出。热力图脚本另给出带 profiler 的逐节点、按算子汇总的耗时及相邻版本加速倍数。如果还需要 A→C2 的直接算子加速比，可只传入 A 和 C2 两列。C1 及 A/B profiler 的日志来自此前的同类实验，重测可缩小不同采集批次带来的差异。

## C3：节点 2 点积每次展开四项

`AB=node2-unroll4` 基于 C2，只调整节点 2 的双输出通道点积循环：12 个输入通道每次处理四项。保留累加顺序、输入零点修正、偏置和逐通道重新量化。节点 0、4、6 和三个深度卷积节点使用 C2 的代码。

```bash
make -j8 EXAMPLE=custom_model OPT=O2 AB=node2-unroll4
C3_FLAGS=(EXAMPLE=custom_model OPT=O2 POINTWISE_NODE4=1 POINTWISE_NODE6=1
          STEM_CONV=1 DEPTHWISE_NODE1=1 DEPTHWISE_ALL=1 CONV_C2=1 NODE2_UNROLL4=1)
make -j8 "${C3_FLAGS[@]}" POINTWISE=2
make -j8 "${C3_FLAGS[@]}" POINTWISE=1 MEAN_NODE7=1 PROFILE=1
```

| 固件 | `obj/custom_model/O2/` 下的 HEX 目录 | 采集日志 |
| --- | --- | --- |
| C3 七节点逐值检查 | `pointwise-check/node6/stem/depthwise1/all/conv-c2/node2-unroll4/` | `check.log` |
| C3 整轮测速 | `ab/node2-unroll4/` | `c3.log` |
| C3 profiler | `profile/pointwise/node6/stem/depthwise1/all/mean7/conv-c2/node2-unroll4/` | `c3-profile.log` |

检查固件每组应有七条 `max_abs_diff=0`，四组完成后打印 `conv_check: all patterns passed`。测速采集至 `ab_end,17`；profiler 采集至 `profile_total,6,...`。对照 C2 实测日志：

```bash
C2_LOG="$PWD/build/conv-c2/board"
LOG="$PWD/build/node2-unroll4/board"
python3 src/custom_model/ab/compare.py --baseline conv-c2 --candidate node2-unroll4 \
  "$C2_LOG/c2.log" "$LOG/c3.log"
python3 src/custom_model/profile/heatmap.py \
  C2="$C2_LOG/c2-profile.log" C3="$LOG/c3-profile.log" \
  --svg "$LOG/c2-vs-c3.svg"
```

C2 整轮中位数为 **454.197 ms**（关闭 profiler），节点 2 平均耗时为 **135.138 ms**（开启 profiler）。先核对逐值输出和 17 条最终结果，再用同一板上的测量判断展开是否值得保留。

GCC 8.2.0 `-O2` 编译通过。关闭 profiler 时，C3 较 C2 增加 88 B Flash，链接器报告的 RAM 仍为 21,648 B。反汇编中每对输出通道的点积循环从 12 次迭代降到 3 次，循环体无栈读写，重新量化仍调用原函数。实机的输出和耗时待采集。

## C4：全部 `1×1` 卷积每次展开四项

`AB=pointwise-unroll4` 在 C3 的基础上，把节点 2 的四项展开推广到节点 4、6。三处输入通道分别为 12、24、32，均可整除 4。节点 0 的 `3×3` 卷积和三个深度卷积保留原实现。

```bash
make -j8 EXAMPLE=custom_model OPT=O2 AB=pointwise-unroll4
C4_FLAGS=(EXAMPLE=custom_model OPT=O2 POINTWISE_NODE4=1 POINTWISE_NODE6=1
          STEM_CONV=1 DEPTHWISE_NODE1=1 DEPTHWISE_ALL=1 CONV_C2=1 POINTWISE_UNROLL4=1)
make -j8 "${C4_FLAGS[@]}" POINTWISE=2
make -j8 "${C4_FLAGS[@]}" POINTWISE=1 MEAN_NODE7=1 PROFILE=1
```

| 固件 | `obj/custom_model/O2/` 下的 HEX 目录 | 采集日志 |
| --- | --- | --- |
| C4 七节点逐值检查 | `pointwise-check/node6/stem/depthwise1/all/conv-c2/pointwise-unroll4/` | `check.log` |
| C4 整轮测速 | `ab/pointwise-unroll4/` | `c4.log` |
| C4 profiler | `profile/pointwise/node6/stem/depthwise1/all/mean7/conv-c2/pointwise-unroll4/` | `c4-profile.log` |

逐值检查每组应有七条 `max_abs_diff=0`，四组结束后打印 `conv_check: all patterns passed`。测速采集至 `ab_end,17`，profiler 采集至 `profile_total,6,...`。用 C3 板上日志比较：

```bash
C3_LOG="$PWD/build/node2-unroll4/board"
LOG="$PWD/build/pointwise-unroll4/board"
python3 src/custom_model/ab/compare.py --baseline node2-unroll4 --candidate pointwise-unroll4 \
  "$C3_LOG/c3.log" "$LOG/c4.log"
python3 src/custom_model/profile/heatmap.py \
  C3="$C3_LOG/c3-profile.log" C4="$LOG/c4-profile.log" \
  --svg "$LOG/c3-vs-c4.svg"
```

C3 的整轮中位数为 **438.285 ms**（关闭 profiler），节点 4、6 的平均耗时分别为 **73.629 ms**、**39.758 ms**（开启 profiler）。

GCC 8.2.0 `-O2` 编译通过。反汇编确认节点 4、6 的每对输出通道分别从 24、32 次循环降到 6、8 次，循环内没有栈读写。测速固件比 C3 多 160 B Flash，链接器报告 RAM 仍为 21,648 B。实机输出和耗时待采集。

## D：卷积预计算零点修正，深度卷积复用相邻窗口

`AB=conv-d` 从 C4 同时启用两项实验。节点 0、2、4、6 的完整卷积窗口使用每次调用预计算的通道零点修正；节点 0 的裁剪窗口继续逐项修正。节点 1、3、5 的深度卷积在两个相邻窗口均完整时一起计算：横向步幅为 1 时复用 6 个输入，步幅为 2 时复用 3 个输入。裁剪窗口和落单窗口使用 C4 路径。

```bash
make -j8 EXAMPLE=custom_model OPT=O2 AB=conv-d
D_FLAGS=(EXAMPLE=custom_model OPT=O2 POINTWISE_NODE4=1 POINTWISE_NODE6=1
         STEM_CONV=1 DEPTHWISE_NODE1=1 DEPTHWISE_ALL=1 CONV_C2=1 POINTWISE_UNROLL4=1
         CONV_ZERO_POINT=1 DEPTHWISE_SPATIAL_PAIR=1)
make -j8 "${D_FLAGS[@]}" POINTWISE=2
make -j8 "${D_FLAGS[@]}" POINTWISE=1 MEAN_NODE7=1 PROFILE=1
```

| 固件 | `obj/custom_model/O2/` 下的 HEX 目录 | 采集日志 |
| --- | --- | --- |
| D 七节点逐值检查 | `pointwise-check/node6/stem/depthwise1/all/conv-c2/pointwise-unroll4/conv-zero-point/depthwise-spatial-pair/` | `check.log` |
| D 整轮测速 | `ab/conv-d/` | `d.log` |
| D profiler | `profile/pointwise/node6/stem/depthwise1/all/mean7/conv-c2/pointwise-unroll4/conv-zero-point/depthwise-spatial-pair/` | `d-profile.log` |

分别采集到 `conv_check: all patterns passed`、`ab_end,17` 和 `profile_total,6,...`。整轮以关闭 profiler 的 `Invoke()` 中位数为准，逐节点与算子耗时使用 profiler 日志。

```bash
C4_LOG="$PWD/build/pointwise-unroll4/board"
LOG="$PWD/build/conv-d/board"
python3 src/custom_model/ab/compare.py --baseline pointwise-unroll4 --candidate conv-d \
  "$C4_LOG/c4.log" "$LOG/d.log"
python3 src/custom_model/profile/heatmap.py \
  C4="$C4_LOG/c4-profile.log" D="$LOG/d-profile.log" --svg "$LOG/c4-vs-d.svg"
```

验收要求：七个卷积节点四组输入逐值一致，17 组整轮输出一致，且整轮中位数较 C4 的 424.040 ms 至少降低 5%（不高于 402.838 ms）。

### 单独验证深度卷积双窗口复用

`AB=c4-depthwise-pair` 保留 C4 的普通卷积，只启用节点 1、3、5 的双窗口复用。用同一块板与 C4、D 对比，区分两项优化各自对整轮的影响。Flash 用关闭 profiler 的三份固件比较。

```bash
make -j8 EXAMPLE=custom_model OPT=O2 AB=c4-depthwise-pair
DW_FLAGS=(EXAMPLE=custom_model OPT=O2 POINTWISE_NODE4=1 POINTWISE_NODE6=1
          STEM_CONV=1 DEPTHWISE_NODE1=1 DEPTHWISE_ALL=1 CONV_C2=1 POINTWISE_UNROLL4=1
          CONV_ZERO_POINT=0 DEPTHWISE_SPATIAL_PAIR=1)
make -j8 "${DW_FLAGS[@]}" POINTWISE=2
make -j8 "${DW_FLAGS[@]}" POINTWISE=1 MEAN_NODE7=1 PROFILE=1
```

| 固件 | `obj/custom_model/O2/` 下的 HEX 目录 | 采集日志 |
| --- | --- | --- |
| 七节点逐值检查 | `pointwise-check/node6/stem/depthwise1/all/conv-c2/pointwise-unroll4/depthwise-spatial-pair/` | `check.log` |
| 整轮测速 | `ab/c4-depthwise-pair/` | `c4-depthwise-pair.log` |
| profiler | `profile/pointwise/node6/stem/depthwise1/all/mean7/conv-c2/pointwise-unroll4/depthwise-spatial-pair/` | `c4-depthwise-pair-profile.log` |

```bash
C4_LOG="$PWD/build/pointwise-unroll4/board"
D_LOG="$PWD/build/conv-d/board"
LOG="$PWD/build/c4-depthwise-pair/board"
python3 src/custom_model/ab/compare.py --baseline pointwise-unroll4 --candidate c4-depthwise-pair \
  "$C4_LOG/c4.log" "$LOG/c4-depthwise-pair.log"
python3 src/custom_model/ab/compare.py --baseline conv-d --candidate c4-depthwise-pair \
  "$D_LOG/d.log" "$LOG/c4-depthwise-pair.log"
python3 src/custom_model/profile/heatmap.py C4="$C4_LOG/c4-profile.log" \
  D="$D_LOG/d-profile.log" DW="$LOG/c4-depthwise-pair-profile.log" --svg "$LOG/c4-d-dw.svg"
```
