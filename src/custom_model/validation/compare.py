#!/usr/bin/env python3
"""分析单固件的全节点校验、整网耗时、节点耗时和内存日志。"""
import argparse
import re
import statistics
import sys
from pathlib import Path

PATTERNS = 12
RUNS = 5
ELEMENTS = (6480, 3360, 6720, 1680, 2240, 640, 960, 48, 24, 1, 1)
OPERATORS = (
    "CONV_2D", "DEPTHWISE_CONV_2D", "CONV_2D", "DEPTHWISE_CONV_2D",
    "CONV_2D", "DEPTHWISE_CONV_2D", "CONV_2D", "MEAN",
    "FULLY_CONNECTED", "FULLY_CONNECTED", "LOGISTIC",
)
HEADERS = {
    "validation_node,pattern,node,elements,mismatches,max_abs_diff,first_mismatch",
    "validation_time,run,baseline_us,optimized_us",
    "validation_profile,variant,run,node,ticks",
}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def unique_insert(target, key, value):
    require(key not in target, f"重复记录 {key}")
    target[key] = value


def parse(text):
    rows = re.findall(r"validation_[a-z_]+,[^\r\n]*", text)
    require(not any(row.startswith("validation_error,") for row in rows),
            "固件报告 validation_error，请检查原始日志")
    complete = []
    current = None
    for row in rows:
        if row.startswith("validation_begin,"):
            current = [row]
        elif current is not None:
            current.append(row)
            if row.startswith("validation_end,"):
                complete.append(current)
                current = None
    require(complete, "缺少完整批次，请采集到 validation_end,pass")
    # Firmware repeats batches so a late serial connection can recover.
    batch = complete[-1]
    begin = batch[0].split(",")
    require(len(begin) == 4, "批次头格式错误")
    patterns, nodes, hz = map(int, begin[1:])
    require((patterns, nodes, hz) == (PATTERNS, len(ELEMENTS), 60000000),
            "输入组数、节点数或时钟不符合当前验证配置")
    require(batch[-1] == "validation_end,pass", "批次未通过")
    tensors, times, profiles, memory = {}, {}, {}, {}
    correctness = []
    for row in batch[1:-1]:
        if row in HEADERS:
            continue
        fields = row.split(",")
        kind = fields[0]
        if kind == "validation_node":
            require(len(fields) == 7, "节点校验记录格式错误")
            pattern, node, count, mismatch, maximum, first = map(int, fields[1:])
            require(0 <= pattern < PATTERNS and 0 <= node < len(ELEMENTS),
                    "节点校验索引越界")
            require(count == ELEMENTS[node], f"节点 {node} 输出元素数错误")
            require((mismatch, maximum, first) == (0, 0, -1),
                    f"输入组 {pattern} 节点 {node} 存在误差，详见原始日志")
            unique_insert(tensors, (pattern, node), count)
        elif kind == "validation_correctness":
            correctness.append(fields[1:])
        elif kind == "validation_time":
            require(len(fields) == 4, "整网计时记录格式错误")
            run, baseline, optimized = map(int, fields[1:])
            require(1 <= run <= RUNS and baseline > 0 and optimized > 0, "整网计时无效")
            unique_insert(times, run, (baseline, optimized))
        elif kind == "validation_profile":
            require(len(fields) == 5, "节点计时记录格式错误")
            variant = fields[1]
            run, node, ticks = map(int, fields[2:])
            require(variant in ("baseline", "optimized") and 1 <= run <= RUNS
                    and 0 <= node < len(ELEMENTS) and ticks > 0, "节点计时无效")
            unique_insert(profiles, (variant, run, node), ticks)
        elif kind == "validation_memory":
            require(len(fields) == 4 and fields[1] in ("baseline", "optimized"),
                    "内存记录格式错误")
            reserved, used = map(int, fields[2:])
            require(reserved == 16384 and 0 < used <= reserved, "Arena 使用量无效")
            unique_insert(memory, fields[1], (reserved, used))
        else:
            raise ValueError(f"未知验证记录 {row}")
    require(len(tensors) == PATTERNS * len(ELEMENTS), "全节点校验记录缺失")
    total = sum(ELEMENTS) * PATTERNS
    require(correctness == [[str(PATTERNS), str(len(ELEMENTS)), str(total), "pass"]],
            "校验汇总缺失或与逐节点记录不一致")
    require(len(times) == RUNS, "整网计时轮次缺失")
    require(len(profiles) == 2 * RUNS * len(ELEMENTS), "节点计时轮次缺失")
    require(len(memory) == 2, "内存记录缺失")
    require(memory["baseline"] == memory["optimized"], "共享 Prepare 的 Arena 记录不一致")
    return hz, total, times, profiles, memory, len(complete), current is not None


def read_resources(directory):
    resources = {}
    for variant in ("dual", "baseline", "optimized"):
        text = (directory / f"{variant}.log").read_text(errors="replace")
        values = {}
        for region, amount, unit in re.findall(
                r"^\s*(FLASH|RAM):\s+(\d+)\s+(B|KB|MB)\b", text, re.MULTILINE):
            values[region] = int(amount) * {"B": 1, "KB": 1024, "MB": 1048576}[unit]
        require(set(values) == {"FLASH", "RAM"}, f"{variant}.log 缺少链接资源统计")
        resources[variant] = values
    return resources


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("--resources", type=Path, help="build.sh 生成的 resources 目录")
    args = parser.parse_args()
    try:
        hz, total, times, profiles, memory, batches, trailing = parse(
            args.log.read_text(errors="replace"))
        resources = read_resources(args.resources) if args.resources else None
    except (OSError, ValueError) as error:
        print(f"分析失败，{error}", file=sys.stderr)
        return 1

    print(f"采用最后一个完整批次，共 {batches} 个完整批次")
    if trailing:
        print("末尾还有一批未完成的数据")
    print(f"逐元素校验通过，{PATTERNS} 组输入 × {len(ELEMENTS)} 节点，"
          f"共 {total} 个 INT8 值，误差为 0")
    base = [pair[0] / 1000 for pair in times.values()]
    fast = [pair[1] / 1000 for pair in times.values()]
    print(f"整网耗时，{RUNS} 轮，中位数及最小值～最大值")
    print(f"通用实现 {statistics.median(base):.3f} ms，{min(base):.3f}～{max(base):.3f} ms")
    print(f"优化实现 {statistics.median(fast):.3f} ms，{min(fast):.3f}～{max(fast):.3f} ms")
    print(f"整网加速比 {statistics.median(base) / statistics.median(fast):.3f}×")
    print("\n节点耗时，单独计时轮次的均值")
    print("节点  算子                   通用/ms    优化/ms    加速比")
    for node, operator in enumerate(OPERATORS):
        means = [statistics.mean(profiles[(variant, run, node)] for run in range(1, RUNS + 1))
                 * 1000 / hz for variant in ("baseline", "optimized")]
        print(f"{node:>4}  {operator:<21} {means[0]:>9.3f} {means[1]:>10.3f}"
              f" {means[0] / means[1]:>8.3f}×")
    reserved, used = memory["baseline"]
    print(f"\n两条路径共用通用 Prepare，Arena 预留 {reserved} B，实际使用 {used} B")
    print("上述 Arena 数值包含 RecordingMicroInterpreter 的记录开销")
    if resources:
        print("\n链接占用，RAM 包含静态分配和链接脚本预留空间")
        print("版本            Flash/B      RAM/B")
        for variant, values in resources.items():
            print(f"{variant:<12} {values['FLASH']:>10} {values['RAM']:>10}")
        delta = {key: resources["optimized"][key] - resources["baseline"][key]
                 for key in ("FLASH", "RAM")}
        print(f"优化版相对通用版，Flash {delta['FLASH']:+d} B，RAM {delta['RAM']:+d} B")
    return 0


if __name__ == "__main__":
    sys.exit(main())



"""
采用最后一个完整批次，共 1 个完整批次
末尾还有一批未完成的数据
逐元素校验通过，12 组输入 × 11 节点，共 265848 个 INT8 值，误差为 0
整网耗时，5 轮，中位数及最小值～最大值
通用实现 2531.349 ms，2531.313～2531.380 ms
优化实现 424.150 ms，424.143～424.180 ms
整网加速比 5.968×

节点耗时，单独计时轮次的均值
节点  算子                   通用/ms    优化/ms    加速比
   0  CONV_2D                 627.104    108.804    5.764×
   1  DEPTHWISE_CONV_2D       355.360     49.812    7.134×
   2  CONV_2D                 675.024    124.413    5.426×
   3  DEPTHWISE_CONV_2D       178.063     26.185    6.800×
   4  CONV_2D                 390.206     65.156    5.989×
   5  DEPTHWISE_CONV_2D        60.313     11.193    5.389×
   6  CONV_2D                 216.511     34.777    6.226×
   7  MEAN                     26.361      1.384   19.053×
   8  FULLY_CONNECTED           2.060      2.059    1.000×
   9  FULLY_CONNECTED           0.124      0.124    0.998×
  10  LOGISTIC                  0.091      0.094    0.966×

两条路径共用通用 Prepare，Arena 预留 16384 B，实际使用 13676 B
上述 Arena 数值包含 RecordingMicroInterpreter 的记录开销

链接占用，RAM 包含静态分配和链接脚本预留空间
版本            Flash/B      RAM/B
dual             161388      28432
baseline         147412      21648
optimized        157796      21648
优化版相对通用版，Flash +10384 B，RAM +0 B

"""