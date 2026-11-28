#!/usr/bin/env python3
"""读取小米手环 calendar.db（UnQLite KV + protobuf 值）。

键：c_data（固件字符串 "/data/app/calendar/calendar.db" 旁可见 "c_data"
    与 "calendar_count_key"、"%ld_data"）。
值：repeated { 1: item }，item 字段见 FIELDS。

已知字段（由真实样本 test 反推，待全参样本确认）：
    1 title     2 ?     3 ?     4 start(unix)    5 end(unix)
    6 ?         7 ?     9 ?

用法：
    python3 toolchain/re/calendar_db.py <calendar.db>
    python3 toolchain/re/calendar_db.py <calendar.db> --json
"""
from __future__ import annotations

import argparse
import datetime
import json
import shutil
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pb_lite  # noqa: E402

KEY = "c_data"

# 字段号 -> 语义（已证实部分标 PROVEN，其余待全参样本确认）
FIELDS = {
    1: ("title", "str", "PROVEN"),
    2: ("field2", "bytes", "unknown"),
    3: ("field3", "bytes", "unknown"),
    4: ("start", "u32", "PROVEN"),
    5: ("end", "u32", "PROVEN"),
    6: ("field6", "u32", "unknown"),
    7: ("field7", "u32", "unknown"),
    8: ("field8", "u32", "unknown"),
    9: ("field9", "bytes", "unknown"),
}


def parse_items(buf: bytes) -> list[dict]:
    items = []
    for no, wire, val in pb_lite.fields(buf):
        if no != 1 or wire != 2:
            continue
        item: dict = {}
        for n2, w2, v2 in pb_lite.fields(val):
            name, kind, status = FIELDS.get(n2, (f"field{n2}", "raw", "unknown"))
            if w2 == 2:
                if name == "title":
                    item[name] = v2.decode("utf-8", "replace")
                elif n2 == 9:
                    item[name] = v2.hex()
                elif pb_lite.looks_like_message(v2):
                    item[f"{name}_msg"] = v2.hex()
                else:
                    item[name] = v2.decode("utf-8", "replace") if v2 else ""
            else:
                item[name] = v2
            item.setdefault("_fields", {})[n2] = (status, w2, len(v2) if isinstance(v2, bytes) else v2)
        items.append(item)
    return items


def read_db(path: Path) -> list[dict]:
    try:
        import unqlite
    except ImportError:  # pragma: no cover
        raise SystemExit("缺少 unqlite 绑定：pip3 install unqlite")
    tmp = Path(tempfile.mkdtemp(prefix="caldb_"))
    copy = tmp / "copy.db"
    shutil.copyfile(path, copy)
    items: list[dict] = []
    db = unqlite.UnQLite(str(copy))
    try:
        for key, value in db:
            if key == KEY:
                items = parse_items(value)
    finally:
        db.close()
        shutil.rmtree(tmp, ignore_errors=True)
    return items


def fmt(ts) -> str:
    if not isinstance(ts, int) or ts <= 0:
        return "-"
    return datetime.datetime.fromtimestamp(ts).strftime("%Y-%m-%d %H:%M:%S")


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description="读取 calendar.db")
    ap.add_argument("db")
    ap.add_argument("--json", action="store_true")
    args = ap.parse_args(argv)

    path = Path(args.db)
    if not path.is_file():
        raise SystemExit(f"文件不存在：{path}")
    items = read_db(path)

    if args.json:
        print(json.dumps(items, ensure_ascii=False, indent=2, default=str))
        return 0

    print(f"{path}  ({path.stat().st_size} 字节)  {len(items)} 条")
    for it in items:
        print(f"\n  title={it.get('title')!r}")
        print(f"    start={it.get('start')} ({fmt(it.get('start'))})")
        print(f"    end  ={it.get('end')} ({fmt(it.get('end'))})")
        for no in sorted(it.get("_fields", {})):
            status, wire, v = it["_fields"][no]
            name = FIELDS.get(no, (f"field{no}",))[0]
            if no in (1, 4, 5):
                continue
            print(f"    field{no} ({name}, {status}, wire={wire}) = {v!r}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
