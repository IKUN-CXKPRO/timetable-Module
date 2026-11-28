#!/usr/bin/env python3
"""在 vela_ap.bin 里按字符串找引用（静态 xref 定位），用于确证固件函数地址。

    python3 toolchain/re/find_xref.py db_todolist_write
    python3 toolchain/re/find_xref.py --image <path> --window 0x80 "todo list main page create"

原理：
  1. 全镜像搜 ASCII 串，得到文件偏移；VA = 偏移 + 0x0C0C0000（本项目固件已核对：
     app_install 0x0CA6A30C / app_launcher_add 0x0C513A44 / lvx_label_create 0x0C588F30 均命中）。
  2. 全镜像搜该 VA 的 4 字节小端字面量（literal pool），得到引用点。
  3. 在引用点之前反汇编一个窗口，打印上下文，人工确认谁是函数入口。

只做定位与取证，不改固件。
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

try:
    import capstone
except ImportError:  # pragma: no cover
    print("需要 capstone：pip install capstone", file=sys.stderr)
    raise SystemExit(2)

DEFAULT_IMAGE = Path("/Users/ikun_cxkpro/Projects/vela课程表/Research/Firmware/"
                     "10p-p67/3.101.043/miwear.watch.p67tc_v3.101.043_full_a4ce8564/vela_ap.bin")
BASE = 0x0C0C0000


def find_string(image: bytes, needle: str) -> list[int]:
    raw = needle.encode()
    hits, start = [], 0
    while True:
        index = image.find(raw, start)
        if index < 0:
            return hits
        hits.append(index)
        start = index + 1


def find_literals(image: bytes, value: int) -> list[int]:
    packed = struct.pack("<I", value)
    hits, start = [], 0
    while True:
        index = image.find(packed, start)
        if index < 0:
            return hits
        hits.append(index)
        start = index + 1


def disassemble(image: bytes, va: int, size: int) -> str:
    offset = va - BASE
    if offset < 0 or offset >= len(image):
        return ""
    md = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_THUMB)
    md.detail = False
    lines = []
    for ins in md.disasm(image[offset:offset + size], va):
        lines.append(f"    {ins.address:08x}  {ins.mnemonic:<10} {ins.op_str}")
    return "\n".join(lines)


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description="按字符串定位固件函数地址")
    parser.add_argument("needle")
    parser.add_argument("--image", type=Path, default=DEFAULT_IMAGE)
    parser.add_argument("--window", type=lambda s: int(s, 0), default=0x60,
                        help="反汇编窗口（引用点之前的字节数）")
    parser.add_argument("--limit", type=int, default=4, help="最多分析多少个引用点")
    args = parser.parse_args(argv)

    image = args.image.read_bytes()
    strings = find_string(image, args.needle)
    if not strings:
        print(f"未找到字符串：{args.needle}")
        return 1
    print(f"字符串 {args.needle!r}：{len(strings)} 处")
    total_refs = 0
    for string_off in strings:
        string_va = string_off + BASE
        print(f"\n  串 @ file 0x{string_off:x} → VA 0x{string_va:08x}")
        literals = find_literals(image, string_va)
        print(f"  引用字面量：{len(literals)} 处")
        for literal_off in literals[:args.limit]:
            total_refs += 1
            literal_va = literal_off + BASE
            print(f"    字面量 @ VA 0x{literal_va:08x}")
            start_va = max(BASE, literal_va - args.window)
            print(disassemble(image, start_va, literal_va - start_va + 4))
    if total_refs == 0:
        print("\n没有找到字面量引用：该串可能只用于日志宏的格式化参数表，"
              "需要改用 movw/movt 立即数扫描。")
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
