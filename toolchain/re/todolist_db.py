#!/usr/bin/env python3
"""读取小米手环 todolist.db（UnQLite KV + protobuf 值）。

用法：
    python3 toolchain/re/todolist_db.py <todolist.db>            # 打印条目
    python3 toolchain/re/todolist_db.py <todolist.db> --json     # 输出 JSON
    python3 toolchain/re/todolist_db.py <todolist.db> --keys     # 只列键

依赖：unqlite 的 Python 绑定（pip install unqlite）。
注意：会先把源文件复制到临时目录再打开，绝不写原文件。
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

# 键语义已由固件字符串证实：
#   d_data -> done（已完成），u_data -> undone（未完成）
# 固件日志 "[%s] %s: i = %d, id = %d, status = %d, update_time = %d, clock_mode = %d, label = %s."
KEYS = {"d_data": "done", "u_data": "undone"}


def parse_items(buf: bytes) -> list[dict]:
    """value = repeated { 1: id, 2: body }"""
    items = []
    for no, wire, val in pb_lite.fields(buf):
        if no != 1 or wire != 2:
            continue
        item = {
            "id": None,
            "label": None,
            "status": None,
            "clock_mode": None,
            "update_time": None,
            "alarm_flag": None,
            "subtasks": [],
        }
        body = None
        for n2, w2, v2 in pb_lite.fields(val):
            if n2 == 1 and w2 == 0:
                item["id"] = v2
            elif n2 == 2 and w2 == 2:
                body = v2
        if body is None:
            items.append(item)
            continue
        for n3, w3, v3 in pb_lite.fields(body):
            if n3 == 1 and w3 == 2:
                item["_time1"] = [(a, c) for a, _, c in pb_lite.fields(v3)]
            elif n3 == 2 and w3 == 2:
                item["_time2"] = [(a, c) for a, _, c in pb_lite.fields(v3)]
            elif n3 == 3 and w3 == 0:
                item["list_id"] = v3
            elif n3 == 5 and w3 == 2:
                item["label"] = v3.decode("utf-8", "replace")
            elif n3 == 6 and w3 == 0:
                item["alarm_flag"] = v3
            elif n3 == 7 and w3 == 0:
                item["status"] = v3
            elif n3 == 8 and w3 == 0:
                item["clock_mode"] = v3
            elif n3 == 9 and w3 == 0:
                item["update_time"] = v3
            elif n3 == 10 and w3 == 2:
                sub = {"index": None, "type": None, "text": None}
                for n4, w4, v4 in pb_lite.fields(v3):
                    if n4 == 1 and w4 == 0:
                        sub["index"] = v4
                    elif n4 == 2 and w4 == 0:
                        sub["type"] = v4
                    elif n4 == 3 and w4 == 2:
                        sub["text"] = v4.decode("utf-8", "replace")
                    elif n4 == 4 and w4 == 0:
                        sub["flag"] = v4
                item["subtasks"].append(sub)
        items.append(item)
    return items


def read_db(path: Path) -> dict[str, list[dict]]:
    try:
        import unqlite
    except ImportError:  # pragma: no cover
        raise SystemExit("缺少 unqlite 绑定：pip3 install unqlite")

    tmp = Path(tempfile.mkdtemp(prefix="todolist_"))
    copy = tmp / "copy.db"
    shutil.copyfile(path, copy)
    out: dict[str, list[dict]] = {}
    db = unqlite.UnQLite(str(copy))
    try:
        for key, value in db:
            name = key if isinstance(key, str) else key[0]
            out[KEYS.get(name, name)] = parse_items(value)
    finally:
        db.close()
        shutil.rmtree(tmp, ignore_errors=True)
    return out


def fmt_time(ts) -> str:
    if not ts:
        return "-"
    return datetime.datetime.fromtimestamp(ts).strftime("%Y-%m-%d %H:%M:%S")


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description="读取 todolist.db")
    ap.add_argument("db")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--keys", action="store_true")
    args = ap.parse_args(argv)

    path = Path(args.db)
    if not path.is_file():
        raise SystemExit(f"文件不存在：{path}")

    data = read_db(path)
    if args.json:
        print(json.dumps(data, ensure_ascii=False, indent=2))
        return 0
    if args.keys:
        for name, items in data.items():
            print(f"{name}: {len(items)} 条")
        return 0

    print(f"{path}  ({path.stat().st_size} 字节)")
    for name, items in data.items():
        print(f"\n=== {name}: {len(items)} 条 ===")
        for it in items:
            print(f"  id={it['id']} status={it['status']} clock_mode={it['clock_mode']} "
                  f"update={fmt_time(it['update_time'])} alarm={it['alarm_flag']} "
                  f"label={it['label']!r}")
            for sub in it["subtasks"]:
                print(f"       sub[{sub['index']}] type={sub['type']} {sub['text']!r}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
