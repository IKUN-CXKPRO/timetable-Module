#!/usr/bin/env python3
"""生成课程表应用图标（LVGL v9 图片 bin）。

格式与固件 / Manager 图标一致：
    12 字节头  0x19 0x10 0x00 0x00 | w(u16) | h(u16) | stride(u16) | 0(u16)
    之后 h*stride 字节 ARGB8888（内存序 B,G,R,A）

不依赖任何图像库：直接按像素算出一张“日历”图标，保证构建可复现。
"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

SIZE = 117
RADIUS = 26

BG = (0x24, 0x2C, 0x3A)        # 深灰蓝底
ACCENT = (0x2F, 0x6B, 0xFF)    # 顶部色条
PAPER = (0xF7, 0xF9, 0xFC)     # 卡片纸面
INK = (0xD7, 0xDF, 0xEC)       # 网格线
EDGE = (0x12, 0x16, 0x1E)      # 外描边


def _inside_round_rect(x: int, y: int, left: int, top: int, right: int, bottom: int,
                       radius: int) -> bool:
    if x < left or x >= right or y < top or y >= bottom:
        return False
    cx = min(max(x, left + radius), right - radius - 1)
    cy = min(max(y, top + radius), bottom - radius - 1)
    dx, dy = x - cx, y - cy
    return dx * dx + dy * dy <= radius * radius


def render() -> bytes:
    pixels = bytearray()
    cal_left, cal_top, cal_right, cal_bottom = 20, 26, SIZE - 20, SIZE - 20
    for y in range(SIZE):
        for x in range(SIZE):
            if not _inside_round_rect(x, y, 0, 0, SIZE, SIZE, RADIUS):
                colour, alpha = (0, 0, 0), 0
            elif not _inside_round_rect(x, y, 2, 2, SIZE - 2, SIZE - 2, RADIUS - 2):
                colour, alpha = EDGE, 255
            elif not _inside_round_rect(x, y, cal_left, cal_top, cal_right, cal_bottom, 14):
                colour, alpha = BG, 255
            elif y < cal_top + 18:
                colour, alpha = ACCENT, 255
            elif (y - cal_top - 26) % 20 == 0 and y > cal_top + 26 and y < cal_bottom - 8:
                colour, alpha = INK, 255
            elif (x - cal_left - 8) % 22 == 0 and x < cal_right - 8:
                colour, alpha = INK, 255
            else:
                colour, alpha = PAPER, 255
            pixels += bytes((colour[2], colour[1], colour[0], alpha))
    header = bytes((0x19, 0x10, 0x00, 0x00)) + struct.pack(
        "<4H", SIZE, SIZE, SIZE * 4, 0)
    return header + bytes(pixels)


def main(argv: list[str]) -> int:
    if len(argv) != 2:
        print("usage: make_icon.py <output.bin>", file=sys.stderr)
        return 2
    out = Path(argv[1])
    out.parent.mkdir(parents=True, exist_ok=True)
    data = render()
    assert len(data) == 12 + SIZE * SIZE * 4, len(data)
    out.write_bytes(data)
    print(f"icon: {out} ({len(data)} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
