#!/usr/bin/env python3
"""产物自检：只做当前阶段真正有用的检查，不做形式化验证体系。

    python3 verification/check_artifacts.py                 # 检查全部已构建目标
    python3 verification/check_artifacts.py 10pro-3.101.043

检查项：
  1. 模块 ELF 是 ELF32 little-endian ARM 可重定位对象（ET_REL / EM_ARM）
  2. Supervisor ELF 同格式，且不超过该目标的体积预算
  3. CMI2 回执与 ELF 长度、SHA-256、模块 ID、目标 ID、固件 SHA-256 全部匹配
  4. 安装包资源齐全，且内嵌的 ELF 与 dist/ 中的一致（防止旧产物混入）
  5. 安装器 main.lua 引用的目标固件与 profile 一致
"""
from __future__ import annotations

import hashlib
import json
import struct
import sys
import tomllib
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DIST = ROOT / "dist"

failures: list[str] = []
checks = 0


def check(ok: bool, label: str, detail: str = "") -> None:
    global checks
    checks += 1
    if ok:
        print(f"  [ok]   {label}")
    else:
        print(f"  [FAIL] {label}" + (f" — {detail}" if detail else ""))
        failures.append(label)


def elf_header(data: bytes) -> tuple[int, int]:
    if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
        return 0, 0
    return struct.unpack_from("<HH", data, 16)


def load_profile(target_id: str) -> dict:
    path = ROOT / "firmwares" / target_id / "profile.toml"
    return tomllib.loads(path.read_text(encoding="utf-8"))


def check_target(target_id: str) -> None:
    print(f"\n== {target_id} ==")
    profile = load_profile(target_id)
    out = DIST / target_id
    if not out.is_dir():
        check(False, f"{target_id} dist 目录存在")
        return
    module_manifest = tomllib.loads(
        next((ROOT / "module").glob("*/module.toml")).read_text(encoding="utf-8"))
    stem = module_manifest["module_id"]

    module_elf = (out / f"{stem}.elf").read_bytes()
    kind, machine = elf_header(module_elf)
    check((kind, machine) == (1, 40), "模块 ELF 为 ELF32 ET_REL / EM_ARM",
          f"type={kind} machine={machine}")

    supervisor = (out / "canopus_supervisor.elf").read_bytes()
    kind, machine = elf_header(supervisor)
    check((kind, machine) == (1, 40), "Supervisor ELF 为 ELF32 ET_REL / EM_ARM",
          f"type={kind} machine={machine}")
    budget = int(profile.get("supervisor", {}).get("max_size", 0) or 0)
    check(not budget or len(supervisor) <= budget, "Supervisor 未超体积预算",
          f"{len(supervisor)} > {budget}")

    archive = out / f"{stem}-installer.zip"
    with zipfile.ZipFile(archive) as bundle:
        names = set(bundle.namelist())
        expected = {
            "main.lua",
            f"canopus_supervisor-{target_id}.bin",
            f"{stem}-{profile['canopus_target_id']}.bin",
            f"{stem}-{profile['canopus_target_id']}.cmi.bin",
            f"{stem}_icon.bin",
            "manager_icon.bin",
        }
        check(expected <= names, "安装包资源齐全", str(sorted(expected - names)))
        packed_elf = bundle.read(f"{stem}-{profile['canopus_target_id']}.bin")
        check(packed_elf == module_elf, "安装包内嵌 ELF 与 dist 一致")
        receipt = bundle.read(f"{stem}-{profile['canopus_target_id']}.cmi.bin")
        main_lua = bundle.read("main.lua").decode("utf-8", "replace")
    check(hashlib.sha256(packed_elf).digest() == receipt[144:176], "回执 SHA-256 与 ELF 匹配")
    check(struct.unpack_from("<I", receipt, 24)[0] == len(packed_elf), "回执记录长度与 ELF 匹配")
    check(receipt[32:64].split(b"\0")[0].decode() == stem, "回执模块 ID 正确")
    check(receipt[64:112].split(b"\0")[0].decode() == profile["canopus_target_id"],
          "回执目标 ID 正确")
    check(receipt[112:144].hex() == profile["firmware_sha256"], "回执固件 SHA-256 与 profile 一致")
    check(profile["firmware_version"] in main_lua and profile["firmware_sha256"] in main_lua,
          "安装器内置当前固件版本与哈希")

    info = json.loads((out / "build-info.json").read_text(encoding="utf-8"))
    for name, record in info["artifacts"].items():
        path = out / name
        check(path.is_file() and hashlib.sha256(path.read_bytes()).hexdigest() == record["sha256"],
              f"build-info 记录的 {name} 未变化")
    check(info["device_status"] == "NOT_PROBED", "真机状态如实标记为未验证")


def main(argv: list[str]) -> int:
    if argv:
        targets = argv
    else:
        targets = sorted(p.name for p in DIST.iterdir() if p.is_dir()) if DIST.is_dir() else []
    if not targets:
        print("dist/ 下没有可检查的产物，先运行 python3 build.py --all")
        return 1
    for target_id in targets:
        check_target(target_id)
    print(f"\n{checks} 项检查，{len(failures)} 项失败")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
