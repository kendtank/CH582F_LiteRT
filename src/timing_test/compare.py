#!/usr/bin/env python3
"""Compare CH582F SysTick with the Linux host clock over USB CDC."""

import argparse
import os
import re
import select
import termios
import time
import tty


MARKER = re.compile(rb"TICK (\d+) (\d+) (\d+)\r?")
TICK_MASK = (1 << 32) - 1


def measure(fd, duration):
    buffer = b""
    first_ns = previous = None
    started_ns = time.monotonic_ns()
    total_ticks = 0
    count = 0
    while True:
        ready, _, _ = select.select([fd], [], [], 5)
        if not ready:
            raise RuntimeError("5 秒内未收到计时标记，请确认烧录文件和串口设备。")
        chunk = os.read(fd, 256)
        received_ns = time.monotonic_ns()
        if not chunk:
            raise RuntimeError("串口已断开。")
        lines = (buffer + chunk).split(b"\n")
        buffer = lines.pop()[-256:]
        for line in lines:
            match = MARKER.fullmatch(line)
            if match is None:
                continue
            sequence, ticks, nominal_hz = map(int, match.groups())
            if nominal_hz <= 0 or ticks > TICK_MASK:
                raise RuntimeError("收到无效的计数或标称频率。")
            if previous is None:
                first_ns = received_ns
            else:
                prev_sequence, prev_ticks, prev_hz, prev_ns = previous
                if sequence != ((prev_sequence + 1) & TICK_MASK) or nominal_hz != prev_hz:
                    raise RuntimeError("计时标记不连续或时钟配置变化，请重新采样。")
                if received_ns - prev_ns > 5_000_000_000:
                    raise RuntimeError("相邻标记间隔过长，请重新采样。")
                total_ticks += (ticks - prev_ticks) & TICK_MASK
            previous = sequence, ticks, nominal_hz, received_ns
            count += 1
            host_seconds = (received_ns - first_ns) / 1e9
            if host_seconds >= duration:
                board_seconds = total_ticks / nominal_hz
                estimated_hz = total_ticks / host_seconds
                deviation_ppm = (estimated_hz / nominal_hz - 1) * 1e6
                print(f"标记数 {count}，累计 {total_ticks} tick")
                print(f"主机 {host_seconds:.6f} s，按标称频率换算 {board_seconds:.6f} s")
                print(f"SysTick 估算 {estimated_hz:,.0f} Hz，标称 {nominal_hz:,} Hz")
                print(f"相对偏差 {deviation_ppm:+.1f} ppm，累计时间差 "
                      f"{(board_seconds - host_seconds) * 1000:+.3f} ms")
                return
        last_valid_ns = previous[3] if previous is not None else started_ns
        if received_ns - last_valid_ns > 5_000_000_000:
            raise RuntimeError("未收到新的有效计时标记。")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("device", help="USB CDC 设备，例如 /dev/ttyACM0")
    parser.add_argument("--seconds", type=int, default=60, help="采样秒数，默认 60")
    args = parser.parse_args()
    if args.seconds <= 0:
        parser.error("--seconds 必须大于 0")
    try:
        fd = os.open(args.device, os.O_RDWR | os.O_NOCTTY)
        try:
            original = termios.tcgetattr(fd)
            tty.setraw(fd)
            try:
                termios.tcflush(fd, termios.TCIFLUSH)
                print(f"正在读取 {args.device}，采样至少 {args.seconds} 秒。", flush=True)
                measure(fd, args.seconds)
            finally:
                termios.tcsetattr(fd, termios.TCSANOW, original)
        finally:
            os.close(fd)
    except (OSError, termios.error, RuntimeError) as error:
        parser.exit(1, f"测量失败：{error}\n")
    except KeyboardInterrupt:
        parser.exit(130, "\n已停止测量。\n")


if __name__ == "__main__":
    main()
