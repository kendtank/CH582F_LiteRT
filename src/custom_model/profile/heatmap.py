#!/usr/bin/env python3
"""Compare CH582F custom_model profiler logs and optionally write an SVG."""

import argparse
from collections import defaultdict
from html import escape
from pathlib import Path
import re
from statistics import mean


OPS = ('CONV_2D', 'DEPTHWISE_CONV_2D', 'CONV_2D', 'DEPTHWISE_CONV_2D',
       'CONV_2D', 'DEPTHWISE_CONV_2D', 'CONV_2D', 'MEAN',
       'FULLY_CONNECTED', 'FULLY_CONNECTED', 'LOGISTIC')
NODE = re.compile(r'^profile_node,(\d+),(\d+),([A-Z0-9_]+),(\d+)$')
TOTAL = re.compile(r'^profile_total,(\d+),(\d+),(\d+),(\d+)$')


def summarize(log, runs):
    nodes, totals = defaultdict(dict), {}
    for line in log:
        line = line.strip()
        if match := NODE.fullmatch(line):
            run, node, op, ticks = match.groups()
            run, node, ticks = int(run), int(node), int(ticks)
            if run in runs:
                if node in nodes[run]:
                    raise ValueError(f'第 {run} 轮节点 {node} 重复，请使用单次启动采集的日志')
                nodes[run][node] = op, ticks
        elif match := TOTAL.fullmatch(line):
            run, hz, invoke, subtotal = map(int, match.groups())
            if run in runs:
                if run in totals:
                    raise ValueError(f'第 {run} 轮总耗时重复，请使用单次启动采集的日志')
                totals[run] = hz, invoke, subtotal

    for run in runs:
        if run not in totals or set(nodes[run]) != set(range(len(OPS))):
            raise ValueError(f'第 {run} 轮不完整：需要 11 条 profile_node 和 1 条 profile_total')
        if tuple(nodes[run][node][0] for node in range(len(OPS))) != OPS:
            raise ValueError(f'第 {run} 轮的节点类型与自定义 INT8 模型不符')
        hz, invoke, subtotal = totals[run]
        if hz <= 0 or not 0 < subtotal <= invoke or subtotal != sum(t for _, t in nodes[run].values()):
            raise ValueError(f'第 {run} 轮的计数不一致')

    def ms(run, ticks):
        return 1000 * ticks / totals[run][0]

    invoke = mean(ms(run, totals[run][1]) for run in runs)
    rows = [(node, op, mean(ms(run, nodes[run][node][1]) for run in runs))
            for node, op in enumerate(OPS)]
    return invoke, sorted(rows, key=lambda row: -row[2])


def write_svg(path, profiles, files, runs):
    # One color scale for every column, so a given time has the same color.
    peak = max(elapsed for _, _, rows in profiles for _, _, elapsed in rows)
    width = max(540, 240 + 152 * len(profiles))
    height = 515 + 22 * len(profiles)
    parts = [
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {width} {height}" role="img" aria-labelledby="title">',
        '<title id="title">CH582F 自定义 INT8 模型热力图</title>',
        f'<rect width="{width}" height="{height}" fill="#fff"/>',
        '<g font-family="sans-serif" fill="#172036" font-size="15">',
        '<text x="24" y="40" font-size="23" font-weight="bold">CH582F 自定义 INT8 模型热力图</text>',
        f'<text x="24" y="68">第 {runs.start}–{runs.stop - 1} 轮均值 · ms · 颜色越深越慢</text>',
        '<text x="24" y="104">节点 / 算子</text>',
        '<text x="24" y="133">整轮 Invoke</text>',
    ]
    lookup = []
    for col, (label, invoke, rows) in enumerate(profiles):
        x = 230 + col * 152
        parts.extend([
            f'<text x="{x + 68}" y="104" text-anchor="middle">{escape(label)}</text>',
            f'<text x="{x + 68}" y="133" text-anchor="middle" font-weight="bold">{invoke:,.3f}</text>',
        ])
        lookup.append({node: elapsed for node, _, elapsed in rows})
    for index, (node, op, _) in enumerate(profiles[-1][2]):
        y = 144 + 32 * index
        parts.append(f'<text x="24" y="{y + 19}">{node:02d}  {op}</text>')
        for col, (label, invoke, _) in enumerate(profiles):
            elapsed = lookup[col][node]
            x = 230 + col * 152
            strength = elapsed / peak
            details = f'{label} · 节点 {node}: {elapsed:.3f} ms · 占 Invoke {elapsed / invoke:.2%}'
            parts.extend([
                f'<g><title>{escape(details)}</title>',
                f'<rect x="{x}" y="{y}" width="136" height="27" rx="4" fill="#2164a7" opacity="{0.05 + 0.38 * strength:.3f}"/>',
                f'<text x="{x + 68}" y="{y + 19}" text-anchor="middle">{elapsed:.3f}</text></g>',
            ])
    for index, ((label, _, _), log) in enumerate(zip(profiles, files)):
        parts.append(f'<text x="24" y="{516 + 22 * index}">{escape(label)}: {escape(log.name)}</text>')
    parts.extend(['</g>', '</svg>'])
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text('\n'.join(parts) + '\n', encoding='utf-8')


def print_report(profiles, runs):
    print(f'第 {runs.start}–{runs.stop - 1} 轮均值（ms）')
    totals = '  '.join(f'{label}={invoke:,.3f} ms' for label, invoke, _ in profiles)
    print(f'Invoke: {totals}')
    if len(profiles) == 1:
        _, invoke, rows = profiles[0]
        print(f'{"Node":>4}  {"Operator":<20} {"Mean (ms)":>10} {"Share":>8}')
        for node, op, elapsed in rows:
            print(f'{node:4d}  {op:<20} {elapsed:10.3f} {elapsed / invoke:8.2%}')
        return

    for (before, old, _), (after, new, _) in zip(profiles, profiles[1:]):
        print(f'{before} → {after}: Invoke {new - old:+,.3f} ms ({new / old - 1:+.2%})，速度 {old / new:.3f}×')
    labels = [label for label, _, _ in profiles]
    pairs = [f'{before}/{after}' for before, after in zip(labels, labels[1:])]
    widths = [max(10, len(label)) for label in labels + pairs]
    headers = ' '.join(f'{label:>{width}}' for label, width in zip(labels + pairs, widths))
    print('按算子汇总：左侧为毫秒，右侧为前版耗时 / 后版耗时')
    print(f'{"":>4}  {"Operator":<20} {headers}')

    def format_values(times):
        ratios = [f'{old / new:.3f}x' if new else 'n/a'
                  for old, new in zip(times, times[1:])]
        fields = [f'{time:.3f}' for time in times] + ratios
        return ' '.join(f'{field:>{width}}' for field, width in zip(fields, widths))

    for op in dict.fromkeys(OPS):
        times = [sum(elapsed for _, name, elapsed in rows if name == op)
                 for _, _, rows in profiles]
        print(f'{"":>4}  {op:<20} {format_values(times)}')
    print('逐节点：左侧为毫秒，右侧为前版耗时 / 后版耗时')
    print(f'{"Node":>4}  {"Operator":<20} {headers}')
    lookup = [{node: elapsed for node, _, elapsed in rows} for _, _, rows in profiles]
    for node, op, _ in profiles[-1][2]:
        print(f'{node:4d}  {op:<20} {format_values([column[node] for column in lookup])}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('logs', nargs='+', metavar='[LABEL=]LOG',
                        help='one or more profiler logs; for example A=a.log B=b.log C=c.log')
    parser.add_argument('--svg', type=Path, help='write a heatmap that opens in a browser')
    parser.add_argument('--first-run', type=int, default=2, help='default: 2 (skip warmup)')
    parser.add_argument('--runs', type=int, default=5, help='default: 5')
    args = parser.parse_args()
    if args.first_run < 1 or args.runs < 1:
        parser.error('--first-run and --runs must be positive')
    runs = range(args.first_run, args.first_run + args.runs)
    profiles, files, labels = [], [], set()
    for index, arg in enumerate(args.logs, 1):
        label, sep, filename = arg.partition('=')
        if not sep:
            label, filename = f'V{index}', arg
        if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_.-]{0,11}', label) or not filename:
            parser.error(f'无效的 [LABEL=]LOG：{arg}')
        if label in labels:
            parser.error(f'版本名重复：{label}')
        labels.add(label)
        path = Path(filename)
        try:
            with path.open(encoding='utf-8', errors='replace') as log:
                invoke, rows = summarize(log, runs)
        except (ValueError, OSError) as error:
            parser.exit(1, f'{label} ({path})：{error}\n')
        profiles.append((label, invoke, rows))
        files.append(path)

    if args.svg:
        if args.svg.resolve() in {path.resolve() for path in files}:
            parser.error('SVG 输出路径不能和输入日志相同')
        try:
            write_svg(args.svg, profiles, files, runs)
        except OSError as error:
            parser.exit(1, f'{error}\n')
    print_report(profiles, runs)
    if args.svg:
        print(f'SVG: {args.svg}')


if __name__ == '__main__':
    main()
