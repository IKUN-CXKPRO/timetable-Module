#!/usr/bin/env python3
"""在 vela_ap.bin 里按「MOVW/MOVT 立即数」找 32 位常量引用（字面量池之外的路径）。

    python3 toolchain/re/scan_imm.py 0x0cbf091c
    python3 toolchain/re/scan_imm.py --string "db_todolist_write"

固件里有大量字符串走 movw/movt 直接加载 32 位地址，字面量池里查不到。
本脚本线性扫 Thumb 的 MOVW/MOVT 编码并配对，输出引用点，再交给 find_xref 看上下文。
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

DEFAULT_IMAGE = Path("/Users/ikun_cxkpro/Projects/vela课程表/Research/Firmware/"
                     "10p-p67/3.101.043/miwear.watch.p67tc_v3.101.043_full_a4ce8564/vela_ap.bin")
BASE = 0x0C0C0000


def decode_mov(hw1: int, hw2: int):
    """返回 (reg, kind, imm16)；kind 'w' = MOVW, 't' = MOVT，否则 None。"""
    op = hw1 & 0xFBF0
    if op == 0xF240:
        kind = "w"
    elif op == 0xF2C0:
        kind = "t"
    else:
        return None
    if hw2 & 0x8000:
        return None
    i = (hw1 >> 10) & 1
    imm4 = hw1 & 0xF
    rd = (hw2 >> 8) & 0xF
    imm3 = (hw2 >> 12) & 0x7
    imm8 = hw2 & 0xFF
    return rd, kind, (imm4 << 12) | (i << 11) | (imm3 << 8) | imm8


def scan(image: bytes, targets: dict[int, str]) -> int:
    found = 0
    pending: dict[int, list[tuple[int, int]]] = {}
    size = len(image)
    for off in range(0, size - 4, 2):
        hw1 = struct.unpack_from("<H", image, off)[0]
        if (hw1 & 0xFBF0) not in (0xF240, 0xF2C0):
            continue
        hw2 = struct.unpack_from("<H", image, off + 2)[0]
        decoded = decode_mov(hw1, hw2)
        if decoded is None:
            continue
        rd, kind, imm = decoded
        if kind == "w":
            pending.setdefault(rd, []).append((off, imm))
            continue
        # MOVT：与同寄存器最近的 MOVW 配对
        for movw_off, low in reversed(pending.get(rd, [])):
            if off - movw_off > 32:
                break
            value = (imm << 16) | low
            if value in targets:
                print(f"  引用 @ VA 0x{movw_off + BASE:08x}  (movw@0x{movw_off:x} movt@0x{off:x})"
                      f"  → 0x{value:08x}  {targets[value]}")
                found += 1
                break
    return found


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description="按 MOVW/MOVT 立即数定位 32 位地址引用")
    parser.add_argument("addresses", nargs="*", help="十六进制地址，如 0x0cbf091c")
    parser.add_argument("--string", action="append", default=[], help="按字符串定位其 VA 再扫描")
    parser.add_argument("--image", type=Path, default=DEFAULT_IMAGE)
    args = parser.parse_args(argv)

    image = args.image.read_bytes()
    targets: dict[int, str] = {}
    for text in args.addresses:
        value = int(text, 0)
        targets[value] = text
    for needle in args.string:
        raw = needle.encode()
        start = 0
        while True:
            index = image.find(raw, start)
            if index < 0:
                break
            targets[index + BASE] = needle
            start = index + 1
    if not targets:
        parser.error("至少给一个地址或 --string")

    print(f"目标常量 {len(targets)} 个，开始扫描 {args.image.name}")
    found = scan(image, targets)
    print(f"命中 {found} 处")
    return 0 if found else 1


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
