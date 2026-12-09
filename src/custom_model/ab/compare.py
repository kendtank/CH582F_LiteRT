#!/usr/bin/env python3
"""Compare board logs from the custom model's A/B firmware."""

import argparse
from pathlib import Path
from statistics import median

SAMPLES = 17
NODES = 11
VARIANTS = ("reference", "optimized", "node2-pair", "conv-c2",
            "node2-unroll4", "pointwise-unroll4", "conv-d", "c4-depthwise-pair")


def load(path, variant, trace):
    samples = {}
    nodes = {}
    started = ended = False
    for line in path.read_text(errors="replace").splitlines():
        row = line.strip().split(",")
        tag = row[0]
        if started and tag == "ab_error":
            raise ValueError(f"{path}: {line}")
        if tag == "ab_begin":
            if row[1:] != [variant, str(int(trace)), str(SAMPLES)]:
                raise ValueError(f"{path}: 固件类型错误")
            samples.clear()
            nodes.clear()
            started = True
        elif tag in {"ab_sample", "ab_node", "ab_end"}:
            if not started:
                continue
            values = tuple(map(int, row[1:]))
            if tag == "ab_sample":
                sample, *data = values
                if len(data) != 5 or sample in samples:
                    raise ValueError(f"{path}: 样本记录格式错误或重复")
                samples[sample] = data
            elif tag == "ab_node":
                sample, node, digest = values
                if (sample, node) in nodes:
                    raise ValueError(f"{path}: 节点记录重复")
                nodes[sample, node] = digest
            else:
                ended = values == (SAMPLES,)
                if not ended:
                    raise ValueError(f"{path}: 结束记录的样本数错误")
                break
    expected_nodes = {(sample, node) for sample in range(SAMPLES)
                      for node in range(NODES)} if trace else set()
    if not ended or set(samples) != set(range(SAMPLES)) or set(nodes) != expected_nodes:
        raise ValueError(f"{path}: 日志不完整或记录编号错误")
    if any((elapsed != 0 if trace else elapsed <= 0)
           for _, _, _, _, elapsed in samples.values()):
        raise ValueError(f"{path}: 无效计时记录")
    return samples, nodes


def compare(reference, optimized, trace, baseline="reference", candidate="optimized"):
    a, a_nodes = load(reference, baseline, trace)
    b, b_nodes = load(optimized, candidate, trace)
    max_diff = 0
    mismatches = 0
    for sample in range(SAMPLES):
        input_a, value_a, scale_a, zp_a, _ = a[sample]
        input_b, value_b, scale_b, zp_b, _ = b[sample]
        if input_a != input_b or (scale_a, zp_a) != (scale_b, zp_b):
            raise ValueError(f"样本 {sample} 的输入校验值或输出量化参数不同")
        diff = abs(value_a - value_b)
        if diff:
            print(f"样本 {sample}: 参考输出 {value_a}，优化输出 {value_b}")
            mismatches += 1
        max_diff = max(max_diff, diff)
    print(f"最终输出: {SAMPLES - mismatches}/{SAMPLES} 条一致，max_abs_diff={max_diff}")
    if trace:
        different = [key for key in sorted(a_nodes) if a_nodes[key] != b_nodes[key]]
        print(f"节点校验值: {len(a_nodes) - len(different)}/{len(a_nodes)} 条一致")
        for sample, node in different:
            print(f"样本 {sample} 节点 {node}: 校验值不同")
        return bool(mismatches or different)
    timings = []
    for name, records in ((baseline, a), (candidate, b)):
        times = [records[sample][-1] / 1000 for sample in range(1, 6)]
        timings.append(median(times))
        print(f"{name}全零输入: 中位数 {timings[-1]:.3f} ms，"
              f"范围 {min(times):.3f}–{max(times):.3f} ms")
    print(f"速度比 {timings[0] / timings[1]:.2f}x，"
          f"耗时降幅 {(1 - timings[1] / timings[0]) * 100:.2f}%")
    return bool(mismatches)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("optimized", type=Path)
    parser.add_argument("--trace", action="store_true")
    parser.add_argument("--baseline", choices=VARIANTS, default="reference")
    parser.add_argument("--candidate", choices=VARIANTS, default="optimized")
    args = parser.parse_args()
    try:
        return int(compare(args.reference, args.optimized, args.trace, args.baseline, args.candidate))
    except (OSError, ValueError) as error:
        parser.exit(2, f"{error}\n")


if __name__ == "__main__":
    raise SystemExit(main())
