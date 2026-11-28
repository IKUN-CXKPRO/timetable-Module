#!/usr/bin/env python3
"""在 Mirage 的 nand.img 里按字符串定位并抠出文件内容。

    python3 toolchain/re/carve_nand.py --find todolist.db --find schedules.txt
    python3 toolchain/re/carve_nand.py --find "test|" --dump 0xd1c4cd0:0x800 --out /tmp/x.bin

背景（已实测）：Mirage 的 `/data` 分区把文件内容**明文**落在 nand.img 里，
页之间夹 16 字节头 + 0xFF 填充；因此「按内容特征切出来」是可行的取证手段，
不需要先实现文件系统。

只读镜像，不做任何写操作。
"""
from __future__ import annotations

import argparse
import mmap
import sys
from pathlib import Path

DEFAULT_IMAGE = Path("/Users/ikun_cxkpro/Library/Application Support/Mirage/Devices/"
                     "600AC092-C1A9-4D75-9D10-34AB15797988/nand.img")


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description="Mirage nand.img 取证切分")
    parser.add_argument("--image", type=Path, default=DEFAULT_IMAGE)
    parser.add_argument("--find", action="append", default=[], help="按 ASCII 串定位（可多次）")
    parser.add_argument("--context", type=lambda s: int(s, 0), default=48,
                        help="命中点前后打印的字节数")
    parser.add_argument("--limit", type=int, default=5, help="每个串最多打印几处")
    parser.add_argument("--dump", help="十六进制区间 start:len，配合 --out 导出")
    parser.add_argument("--out", type=Path, help="导出文件路径")
    args = parser.parse_args(argv)

    if not args.image.is_file():
        print(f"镜像不存在：{args.image}", file=sys.stderr)
        return 2

    with args.image.open("rb") as handle:
        image = mmap.mmap(handle.fileno(), 0, access=mmap.ACCESS_READ)
        print(f"镜像 {args.image}，{image.size()} 字节")

        for needle in args.find:
            raw = needle.encode()
            hits, start = [], 0
            while len(hits) < args.limit:
                index = image.find(raw, start)
                if index < 0:
                    break
                hits.append(index)
                start = index + 1
            print(f"\n== {needle!r}：{len(hits)} 处（上限 {args.limit}）")
            for index in hits:
                lo = max(0, index - args.context)
                hi = min(image.size(), index + len(raw) + args.context)
                print(f"   0x{index:x}  {image[lo:hi]!r}")

        if args.dump:
            begin, _, length = args.dump.partition(":")
            start = int(begin, 0)
            size = int(length, 0) if length else 0x400
            data = image[start:start + size]
            target = args.out or Path(f"/tmp/carve-0x{start:x}.bin")
            target.write_bytes(data)
            print(f"\n导出 0x{start:x} + {len(data)} 字节 → {target}")
        image.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
