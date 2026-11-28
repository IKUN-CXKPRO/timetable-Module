#!/usr/bin/env python3
"""生成表盘容器的预览块（LVGL v8 lv_img_dsc + 小米 RLE 压缩流）。

格式取自 Chaos-Module `tools/gen_preview.py` 的还原结论（固件解码器 @ RVA 0x0CA91EC4）：

  +0  u8  cf    = 0x10   厂商图像格式
  +1  u8  flags = 0x04   bits 2..4 == 1 → “小米 RLE 压缩”分支
  +2  u16 0
  +4  u16 width
  +6  u16 height
  +8  u32 data_size     压缩流长度
  +12     压缩流

压缩流：
  +0  u32 magic 0x5AA521E0
  +4  u32 低 4 位 = RLE 单元 m（1 = 8bpp 索引），bits 4..27 = 解压总长 T
      （T = 1024 调色板 + w*h 索引）
  +8  RLE 流：c < 0x80 → 重复下一字节 c 次（c == 0 为跳过）；
              c >= 0x80 → 原样复制后 (c & 0x7F) 字节
解压结果：1024B 调色板（256 × B,G,R,A）+ w*h 个调色板索引。

与参考实现的差别：不依赖 PIL、不绘制文字，纯像素算出深色底 + 圆角卡片 + 课表网格，
保证构建可复现、任何机器都能跑。生成后会做一次解码回环校验。
"""

from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

MAGIC = 0x5AA521E0
CF_VENDOR = 0x10
FLAGS_RLE = 0x04

DEFAULT_WIDTH = 336
DEFAULT_HEIGHT = 480

# 调色板（B, G, R, A）
PALETTE = [
    (0, 0, 0, 0),          # 0 透明（圆角外侧）
    (0x28, 0x18, 0x10, 255),  # 1 深底 #101828
    (0xFC, 0xF9, 0xF7, 255),  # 2 卡片纸面 #F7F9FC
    (0xFF, 0x6B, 0x2F, 255),  # 3 主色 #2F6BFF
    (0xEC, 0xDF, 0xD7, 255),  # 4 分割线 #D7DFEC
    (0x26, 0x1F, 0x1B, 255),  # 5 次色 #1B1F26
]


def _inside_round_rect(x: int, y: int, left: int, top: int, right: int, bottom: int,
                       radius: int) -> bool:
    if x < left or x >= right or y < top or y >= bottom:
        return False
    cx = min(max(x, left + radius), right - radius - 1)
    cy = min(max(y, top + radius), bottom - radius - 1)
    dx, dy = x - cx, y - cy
    return dx * dx + dy * dy <= radius * radius


def render_indices(width: int, height: int) -> bytearray:
    """按像素算出预览缩略图：深底 + 圆角卡片 + 课表网格 + 顶部色条。"""
    indices = bytearray(width * height)
    card = (24, 84, width - 24, height - 84)
    header_h = 44
    for y in range(height):
        for x in range(width):
            idx = 0
            if not _inside_round_rect(x, y, 0, 0, width, height, 48):
                idx = 0
            elif not _inside_round_rect(x, y, card[0], card[1], card[2], card[3], 26):
                idx = 1
            elif y < card[1] + header_h:
                idx = 3
            else:
                # 课表网格：5 列分割线 + 每 60px 一条横向课时线
                grid_y = (y - card[1] - header_h) % 60
                grid_x = (x - card[0]) % 57
                if grid_y == 0 or grid_x == 0:
                    idx = 4
                elif (y - card[1] - header_h) % 60 > 40:
                    idx = 5
                else:
                    idx = 2
            indices[y * width + x] = idx
    return indices


def rle_encode(data: bytes) -> bytes:
    out = bytearray()
    literal = bytearray()

    def flush() -> None:
        nonlocal literal
        while literal:
            chunk = literal[:127]
            out.append(0x80 | len(chunk))
            out.extend(chunk)
            literal = literal[len(chunk):]

    i = 0
    total = len(data)
    while i < total:
        run = 1
        while i + run < total and data[i + run] == data[i] and run < 127:
            run += 1
        if run >= 4:
            flush()
            out.append(run)
            out.append(data[i])
            i += run
        else:
            literal.append(data[i])
            i += 1
    flush()
    return bytes(out)


def rle_decode(stream: bytes, total: int) -> bytes:
    out = bytearray()
    i = 0
    while i < len(stream) and len(out) < total:
        control = stream[i]
        i += 1
        if control < 0x80:
            value = stream[i]
            i += 1
            out.extend(bytes((value,)) * control)
        else:
            count = control & 0x7F
            out.extend(stream[i : i + count])
            i += count
    return bytes(out)


def build_preview(width: int = DEFAULT_WIDTH, height: int = DEFAULT_HEIGHT) -> bytes:
    indices = render_indices(width, height)
    palette = bytearray()
    for entry in PALETTE:
        palette += bytes(entry)
    palette += b"\0" * (1024 - len(palette))

    plain = bytes(palette) + bytes(indices)
    total = 1024 + width * height
    if len(plain) != total:
        raise SystemExit("预览像素数与声明的解压长度不一致")

    stream = struct.pack("<II", MAGIC, (total << 4) | 1) + rle_encode(plain)
    header = bytes((CF_VENDOR, FLAGS_RLE, 0, 0)) + struct.pack("<HH", width, height) + \
        struct.pack("<I", len(stream))

    block = header + stream
    # 回环校验：解码头里的 data_size 必须能还原出完整的调色板 + 索引。
    decoded = rle_decode(stream[8:], total)
    if decoded != plain:
        raise SystemExit("预览块 RLE 回环校验失败")
    return block


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description="生成表盘容器预览块")
    parser.add_argument("output", type=Path)
    parser.add_argument("--width", type=int, default=DEFAULT_WIDTH)
    parser.add_argument("--height", type=int, default=DEFAULT_HEIGHT)
    args = parser.parse_args(argv)
    data = build_preview(args.width, args.height)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(data)
    print(f"preview: {args.output} ({len(data)} bytes, {args.width}x{args.height})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
