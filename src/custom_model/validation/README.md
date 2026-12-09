# 自定义模型全量验证

本包在 CH582F 上验证同一个 INT8 模型的两条推理路径，统一入口为 `main.cc`。模型数据复用 `models/test_model/model_int8_data.cc`，输入形状为 `[1,53,40,1]`。

## 两条推理路径

通用版的全部节点使用本工程 TFLM 通用实现。优化版使用下表组合。

| 节点 | 算子 | 相对通用实现的优化 |
|---|---|---|
| 0 | 3×3 CONV_2D | 同时累加两个输出通道，复用输入读取。内部窗口直接计算，边缘窗口裁剪后计算，减少逐乘加边界判断。 |
| 2、4、6 | 1×1 CONV_2D | 同时累加两个输出通道，复用输入值及输入零点修正。输入通道内循环每次展开四项，减少循环控制开销。 |
| 1、3、5 | 3×3 DEPTHWISE_CONV_2D | 内部完整窗口预先按通道计算输入零点修正。一次计算两个相邻输出窗口，复用重叠输入，横向步幅 1 复用 6 个位置，步幅 2 复用 3 个位置。未配对的完整窗口采用双通道累加和九项展开，边缘窗口裁剪后计算。 |
| 7 | MEAN | 按 NHWC 连续通道累计 20 个空间位置，复用通用 Prepare 的累加缓冲区，沿用通用实现的整数量化规则。 |
| 8、9 | FULLY_CONNECTED | 使用 TFLM 通用实现。 |
| 10 | LOGISTIC | 使用 TFLM 通用实现。 |

普通卷积保留每项输入零点修正。所有优化沿用通用实现的偏置、逐通道量化、舍入及激活范围裁剪。

`operators.h` 封装两条路径，优化内核复用上层目录的 `pointwise_conv.h`、`depthwise_fast.h` 和 `mean_fast.h`。本包依赖当前工程的模型、TFLM、驱动和构建系统，后续独立移植时一起整理这些依赖。

## 全量校验

一次烧录 `dual` 验证固件后，按以下顺序运行。

1. 运行 12 组确定性输入，包括量化零值、全范围伪随机值、INT8 最小值、INT8 最大值及 8 组小幅伪随机值。
2. 每个节点先执行通用实现，将完整输出复制到 6720 字节的独立缓存，再用相同输入执行优化实现，逐元素比较整个输出张量。11 个节点全部覆盖，包括沿用通用实现的全连接与 LOGISTIC。
3. 每组输入检查 22154 个 INT8 值，12 组合计 265848 个值。每个节点输出元素数、差异数量、最大绝对误差和第一个差异下标都会输出日志。任一节点出现误差即停止后续测试并报告错误。
4. 使用量化零值输入，预热两条路径，交替执行顺序，记录 5 轮整网推理耗时。随后单独预热并记录 5 轮节点计时。
5. 输出 Arena 实际分配记录，最后输出 `validation_end,pass`。等待 5 秒后重复整批测试，方便串口重连后采集完整日志。

这些优化针对当前固定形状的前馈模型。逐节点复算要求输入与输出没有原地别名，固件会检查相同数据地址。每一步校验通过后，下一节点接收到的优化输出与通用输出逐值相等。这里的全量指每组测试输入下所有节点的全部输出元素，测试输入范围由上面的 12 组定义。

整网计时区间包含 `interpreter.Invoke()` 及两条路径共同使用的分派开销。节点计时单独执行。两种计时区间内均无串口输出和逐元素比较。

## 构建

在工程根目录执行，需要本工程配置的 WCH GCC 8.2.0 工具链，优化级别为 `O2`。

```bash
bash src/custom_model/validation/build.sh
```

脚本构建 `dual` 验证固件以及 `baseline`、`optimized` 两个资源统计版本，并将链接日志保存到 `build/custom-model-validation/resources/`。

| 版本 | 用途 | 输出目录 |
|---|---|---|
| dual | 板上全节点校验、性能和 Arena 统计 | `obj/custom_model_validation/O2/dual/` |
| baseline | 通用路径的独立链接资源统计 | `obj/custom_model_validation/O2/baseline/` |
| optimized | 优化路径的独立链接资源统计 | `obj/custom_model_validation/O2/optimized/` |

也可以单独重编验证固件。

```bash
make -j6 EXAMPLE=custom_model_validation OPT=O2
```

## 烧录与采集

先烧录验证固件。

```bash
ROOT=/home/kend/Guanxin/work/CH58X
"$ROOT/flash_ch582f.sh" "$ROOT/CH583/CH582_USB_ISP.INI" \
  "$PWD/obj/custom_model_validation/O2/dual/CH582F_LiteRT.hex"
```

烧录完成后采集串口。设备路径按实际枚举结果调整。

```bash
mkdir -p build/custom-model-validation/board
script -q -f -c 'picocom -b 115200 /dev/ttyACM0' \
  build/custom-model-validation/board/validation.log
```

采集到 `validation_end,pass` 后，按 `Ctrl+A` 再按 `Ctrl+Q` 退出。单批预计约两分钟，实际以结束标志为准。固件等待 USB CDC 就绪后开始。

```bash
python3 src/custom_model/validation/compare.py \
  build/custom-model-validation/board/validation.log \
  --resources build/custom-model-validation/resources
```

分析脚本使用最后一个完整批次，检查 132 条节点校验记录、265848 个比较值、5 轮整网计时、110 条节点计时和两条 Arena 记录。记录缺失、重复、出现误差或固件报错都会返回失败状态。输出包含整网耗时中位数与范围、加速比、逐节点平均耗时，以及三个构建版本的链接占用。

## 内存和 Flash 口径

两条路径共用通用算子的 Init、Prepare 和同一个 16 KiB Arena，切换 Invoke 实现。这使两条路径使用相同的权重、量化参数和 Arena 分配方案。日志打印两次同一分配方案，`arena_used` 数值包含 RecordingMicroInterpreter 的记录开销。

`dual` 的链接 RAM 包含 6720 字节的逐元素对比缓存，Flash 包含两套执行路径和校验、计时逻辑。`baseline` 和 `optimized` 通过编译选择各自的执行路径，比较缓存及双路径测试逻辑由条件编译排除。两者保留相同的 USB、模型加载、Arena 记录和基本推理入口，用于比较优化组合带来的链接占用变化。

Flash 和 RAM 使用链接器的区域统计，包含对齐与链接脚本预留空间。Arena 属于静态 RAM 中的一部分。优化内核的局部数组使用栈，当前日志没有测量运行时栈峰值。

## 板上结果

2026 年 12 月 9 日在 CH582F 上测试，系统时钟 60 MHz，WCH GCC 8.2.0，编译优化级别 `O2`。原始串口日志为 `build/custom-model-validation/board/validation.log`，链接统计来自 `build/custom-model-validation/resources/`。

日志开头一批缺少 `validation_begin` 起始标志，中间一批具备完整起止标志并以 `validation_end,pass` 结束，末尾一批在退出串口时尚未完成。本节采用中间的完整批次数据。

### 全节点一致性

12 组输入 × 11 个节点，共 132 个完整输出张量、265848 个 INT8 值，差异数量和最大绝对误差均为 0。全连接和 LOGISTIC 的完整输出也已纳入校验。

### 整网性能

两条路径预热后交替执行，以下为 5 轮整网计时。

| 轮次 | 通用实现 / ms | 优化实现 / ms |
|---|---:|---:|
| 1 | 2531.380 | 424.180 |
| 2 | 2531.352 | 424.159 |
| 3 | 2531.313 | 424.150 |
| 4 | 2531.349 | 424.145 |
| 5 | 2531.337 | 424.143 |

| 统计项 | 通用实现 / ms | 优化实现 / ms |
|---|---:|---:|
| 中位数 | 2531.349 | 424.150 |
| 最小值 | 2531.313 | 424.143 |
| 最大值 | 2531.380 | 424.180 |

按中位数计算，整网加速 **5.968 倍**，耗时减少 **83.244%**。

### 各节点性能

以下为单独节点计时的 5 轮均值。加速比使用未舍入的均值计算。

| 节点 | 算子 | 通用实现 / ms | 优化实现 / ms | 加速比 |
|---|---|---:|---:|---:|
| 0 | CONV_2D | 627.104 | 108.804 | 5.764× |
| 1 | DEPTHWISE_CONV_2D | 355.360 | 49.812 | 7.134× |
| 2 | CONV_2D | 675.024 | 124.413 | 5.426× |
| 3 | DEPTHWISE_CONV_2D | 178.063 | 26.185 | 6.800× |
| 4 | CONV_2D | 390.206 | 65.156 | 5.989× |
| 5 | DEPTHWISE_CONV_2D | 60.313 | 11.193 | 5.389× |
| 6 | CONV_2D | 216.511 | 34.777 | 6.226× |
| 7 | MEAN | 26.361 | 1.384 | 19.053× |
| 8 | FULLY_CONNECTED | 2.060 | 2.059 | 1.000× |
| 9 | FULLY_CONNECTED | 0.124 | 0.124 | 0.998× |
| 10 | LOGISTIC | 0.091 | 0.094 | 0.966× |

节点 8、9、10 两条路径均使用相同的 TFLM 通用内核，表中数值反映本次计时差异。

### Arena 与链接占用

| Arena 项目 | 通用路径 / B | 优化路径 / B |
|---|---:|---:|
| 预留 | 16384 | 16384 |
| 实际分配总量 | 13676 | 13676 |
| Head | 10080 | 10080 |
| Tail | 3596 | 3596 |

两列来自同一 Arena 分配方案，包含 RecordingMicroInterpreter 的记录开销。

| 构建版本 | Flash / B | 链接 RAM / B |
|---|---:|---:|
| baseline | 147412 | 21648 |
| optimized | 157796 | 21648 |
| dual | 161388 | 28432 |

优化版相对通用版 Flash 增加 **10384 B**，链接 RAM 变化 **0 B**。运行时栈峰值尚未测量。
