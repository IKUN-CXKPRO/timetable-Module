#!/usr/bin/env python3
"""把 Chaos 的 pinyin_data.rs 转成 C 数组，供 C 版键盘使用。

    python3 toolchain/packaging/gen_pinyin_data.py --out features/timetable/src/ui/keyboard/pinyin_data.c

数据本身来自 Chaos-Module（AGPL-3.0-only）的 `supervisor/src/pinyin_data.rs`，
由它的 `scripts/gen_pinyin.py` 离线生成。这里只做「Rust 字符串/数组 → C 数组」的
机械转换，不改数据内容：

    COMMON        高频字（拼音为空时的候选）
    PREFIXES     所有拼音前缀串，OFF[i]..OFF[i+1] 切出第 i 段
    CANDIDATES   候选字 blob，CAND_OFF[i]..CAND_OFF[i+1] 切出第 i 段
    COMPLETE[i]  该前缀是否本身是完整多字音节
"""
from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

DEFAULT_SOURCE = Path("/Users/ikun_cxkpro/Projects/vela课程表/Research/Chaos-Module/"
                      "supervisor/src/pinyin_data.rs")


def parse_str(src: str, name: str) -> bytes:
    """支持 &str = "..." 与 &str = concat!("...", "...",) 两种写法。"""
    head = re.search(rf'static {name}:\s*&str\s*=\s*', src)
    if head is None:
        raise SystemExit(f"找不到字符串 {name}")
    rest = src[head.end():]
    if rest.startswith("concat!"):
        depth, i = 0, rest.index("(")
        start = i
        while i < len(rest):
            if rest[i] == "(":
                depth += 1
            elif rest[i] == ")":
                depth -= 1
                if depth == 0:
                    break
            i += 1
        body = rest[start:i + 1]
    else:
        body = rest[:rest.index(";")]
    pieces = re.findall(r'"((?:[^"\\]|\\.)*)"', body)
    if not pieces:
        raise SystemExit(f"{name} 里没有字符串片段")
    text = "".join(pieces)
    text = text.replace('\\"', '"').replace("\\\\", "\\").replace("\\n", "\n")
    return text.encode("utf-8")


def parse_array(src: str, name: str, pattern: str) -> list[int]:
    match = re.search(rf'static {name}:\s*\[({pattern});\s*\d+\]\s*=\s*\[(.*?)\]\s*;', src, re.S)
    if match is None:
        raise SystemExit(f"找不到数组 {name}")
    body = match.group(2)
    return [int(tok) for tok in re.findall(r"\d+", body)]


def c_string(data: bytes) -> str:
    parts = [f'"\\x{b:02x}"' for b in data]
    lines = []
    for i in range(0, len(parts), 16):
        lines.append("    " + " ".join(parts[i:i + 16]))
    return "\n".join(lines)


def c_array(values: list[int], width: int, suffix: str) -> str:
    lines = []
    per_line = 16 if width == 4 else 32
    for i in range(0, len(values), per_line):
        lines.append("    " + ", ".join(f"{v}{suffix}" for v in values[i:i + per_line]) + ",")
    return "\n".join(lines)


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description="pinyin_data.rs -> C")
    parser.add_argument("--source", type=Path, default=DEFAULT_SOURCE)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args(argv)

    src = args.source.read_text(encoding="utf-8")
    common = parse_str(src, "COMMON")
    prefixes = parse_str(src, "PREFIXES")
    candidates = parse_str(src, "CANDIDATES")
    prefix_off = parse_array(src, "PREFIX_OFF", "u16")
    cand_off = parse_array(src, "CANDIDATE_OFF", "u16")
    complete = parse_array(src, "COMPLETE", "u8")
    count = int(re.search(r"COUNT:\s*usize\s*=\s*(\d+)", src).group(1))

    if len(prefix_off) != count + 1 or len(cand_off) != count + 1 or len(complete) != count:
        raise SystemExit("数据长度与 COUNT 不一致，拒绝生成")
    if prefix_off[-1] != len(prefixes) or cand_off[-1] != len(candidates):
        raise SystemExit("偏移表末尾与 blob 长度不一致，拒绝生成")

    out = [
        "/* 由 toolchain/packaging/gen_pinyin_data.py 生成，请勿手改。",
        " * 数据来源：Chaos-Module supervisor/src/pinyin_data.rs（AGPL-3.0-only）。",
        f" * COUNT={count}  PREFIXES={len(prefixes)}B  CANDIDATES={len(candidates)}B */",
        '#include "pinyin_data.h"',
        "",
        f"const uint32_t TT_PINYIN_COUNT = {count}u;",
        "",
        "const char TT_PINYIN_COMMON[] =",
        c_string(common) + ";",
        "",
        "const char TT_PINYIN_PREFIXES[] =",
        c_string(prefixes) + ";",
        f"const uint32_t TT_PINYIN_PREFIX_BYTES = {len(prefixes)}u;",
        "",
        "const char TT_PINYIN_CANDIDATES[] =",
        c_string(candidates) + ";",
        f"const uint32_t TT_PINYIN_CANDIDATE_BYTES = {len(candidates)}u;",
        "",
        "const uint32_t TT_PINYIN_PREFIX_OFF[] = {",
        c_array(prefix_off, 4, "u"),
        "};",
        "",
        "const uint32_t TT_PINYIN_CANDIDATE_OFF[] = {",
        c_array(cand_off, 4, "u"),
        "};",
        "",
        "const uint8_t TT_PINYIN_COMPLETE[] = {",
        c_array(complete, 1, "u"),
        "};",
        "",
    ]
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text("\n".join(out), encoding="utf-8")
    print(f"pinyin data: {args.out} (COUNT={count}, "
          f"{len(prefixes)}B prefixes, {len(candidates)}B candidates)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
