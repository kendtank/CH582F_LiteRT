# 对比 CH582F 算子热力图

在项目根目录运行。需要 Python 3.8 或以上，无需装第三方包。

```bash
python3 src/custom_model/profile/heatmap.py \
  src/custom_model/profile/model-b-sample.csv \
  --svg build/model-b-heatmap.svg
xdg-open build/model-b-heatmap.svg
```

终端会直接显示按耗时排序的 11 个节点。样例 CSV 来自 2026 年 12 月 7 日 CH582F 板上 profiler 记录，保留第 2–6 轮的节点和总计数。节点 0–7 使用快路径，节点 8–10 使用 TFLM 通用实现。应看到整轮 `Invoke()` **587.550 ms**，节点 2 **169.908 ms（28.92%）**。

## 用实测样例对比 A 和 B

- **A**：所有节点使用 TFLM 通用实现。
- **B**：节点 0–7 使用第一轮快路径，节点 8–10 使用 TFLM 通用实现。
- **C**：下一轮实验。可以在 B 上先改节点 2 的内核，再将编译器选项、汇编展开等改动各自作为独立实验记录。

```bash
python3 src/custom_model/profile/heatmap.py \
  A=src/custom_model/profile/model-a-sample.csv \
  B=src/custom_model/profile/model-b-sample.csv \
  --svg build/model-ab-heatmap.svg
xdg-open build/model-ab-heatmap.svg
```

同一行对齐同一节点，各列用同一耗时色阶。行按最后一个版本的耗时排序。命令行另外给出相邻版本的整轮 `Invoke()` 差值、降幅和加速倍数。历史样例预期 A 为 **2,483.237 ms**，B 为 **587.550 ms**；它们是 profiler 的均值。

拿到 C 的日志后，从左到右列出要对比的版本，例如：

```bash
python3 src/custom_model/profile/heatmap.py \
  A=build/model-a-profile.log B=build/model-b-profile.log \
  C=build/model-c-profile.log --svg build/model-abc-heatmap.svg
```

## 自己上板采集

先编译 A 版 profiler 固件。HEX 位于 `obj/custom_model/O2/profile/CH582F_LiteRT.hex`：

```bash
make -j8 EXAMPLE=custom_model OPT=O2 PROFILE=1
```

用 B 版的算子组合编译 profiler 固件。`AB=optimized` 用于正式测速，会关闭 profiler；这里显式传入相同的算子开关。

```bash
make -j8 EXAMPLE=custom_model OPT=O2 PROFILE=1 \
  POINTWISE=1 POINTWISE_NODE4=1 POINTWISE_NODE6=1 \
  STEM_CONV=1 DEPTHWISE_NODE1=1 DEPTHWISE_ALL=1 MEAN_NODE7=1 FC_NODES=0
```

让 CH582F 进入 USB ISP 模式，然后烧录。下面以 B 为例，烧录 A 或 C 时替换 HEX 路径：

```bash
CH58X_ROOT="$(realpath ../..)"
HEX="$PWD/obj/custom_model/O2/profile/pointwise/node6/stem/depthwise1/all/mean7/CH582F_LiteRT.hex"
"$CH58X_ROOT/flash_ch582f.sh" "$CH58X_ROOT/CH583/CH582_USB_ISP.INI" "$HEX"
```

串口重新枚举后开始采集。按实际情况替换 `/dev/ttyACM0`。看到 `profile_total,6,...` 后，按 `Ctrl-A` 再按 `Ctrl-Q` 退出。

```bash
mkdir -p build
script -q -f -c 'picocom -b 115200 /dev/ttyACM0' build/model-b-profile.log
python3 src/custom_model/profile/heatmap.py build/model-b-profile.log \
  --svg build/model-b-heatmap.svg
xdg-open build/model-b-heatmap.svg
```

默认统计第 2–6 轮。晚接入串口时，可用 `--first-run 4 --runs 5` 等参数选择已完整采集的连续轮次。请每次只采集一次启动的日志。脚本只能验证节点类型及计数，A/B/C 标签由你按实际固件配置指定。对比时保持同一块板、模型权重、输入、系统时钟和采样方法；若要评估编译器，就把编译器作为本次唯一改动。脚本用各日志的 `tick_hz` 换算毫秒，不能判断这些实验条件是否相同。
