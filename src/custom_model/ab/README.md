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
