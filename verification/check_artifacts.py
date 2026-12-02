#!/usr/bin/env python3
"""产物自检：只做当前阶段真正有用的检查。

    python3 verification/check_artifacts.py                 # 检查全部已构建目标
    python3 verification/check_artifacts.py p67-3.101.043

检查项：
  1. 模块 ELF 是 ELF32 little-endian ARM 可重定位对象（ET_REL / EM_ARM）
  2. 无未定义符号（modlib 不会替模块解析导入）；存在 .init_array（构造器入口）
  3. 无加载器不支持的节（.got / .tdata / .eh_frame 等）
  4. 表盘容器魔数、版本字、12 位表盘 ID、预览尺寸
  5. 容器资源齐全，全部位于 _lua/<firmware_key>/ 下，内嵌 ELF 与 dist 一致
  6. 安装器 main.lua 引用的固件版本与 profile 一致
"""
from __future__ import annotations

import hashlib
import json
import struct
import sys
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DIST = ROOT / "dist"

sys.path.insert(0, str(ROOT / "toolchain" / "packaging"))
import watchface_container as container_module  # noqa: E402

FORBIDDEN_SECTIONS = (b".got\0", b".got.plt\0", b".tdata\0", b".tbss\0",
                      b".eh_frame\0", b".eh_frame_hdr\0")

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


def check_universal(out: Path, metadata: dict) -> None:
    raw = (out / metadata["container"]["file"]).read_bytes()
    info = container_module.inspect(out / metadata["container"]["file"])
    prefix = metadata["resource_prefix"]
    packed = {item["name"]: item for item in info["files"]}
    entry = next((item for item in info["files"] if item["index"] == info["entry_index"]), None)
    check(entry is not None and entry["name"] == prefix + "main.lua", "单安装包入口为 main.lua")
    check(info["version"] == container_module.version_word(metadata["module_version"]), "单安装包版本与模块一致")
    check(all(name.startswith(prefix) for name in packed), "单安装包资源使用统一机型目录")
    single_target = len(metadata["targets"]) == 1
    versions = set()
    for target in metadata["targets"]:
        version, name = target["firmware_version"], target["module_file"]
        check(version not in versions, f"固件 {version} 路由唯一"); versions.add(version)
        check(name == f"timetable-{metadata['module_model']}-{version}.elf", f"{version} 模块命名正确")
        item = packed[prefix + name]
        payload = container_module.read_block(raw, item["offset"])["data"]
        check(payload == (out/name).read_bytes() and hashlib.sha256(payload).hexdigest() == target["module_sha256"], f"{version} 内嵌 ELF 与交付一致")
        check(elf_header(payload) == (1,40), f"{version} ELF 架构正确")
        if metadata["loader_family"] in ("band11-bootstrap", "o66-staged"):
            bootstrap = "bootstrap.bin" if single_target else f"bootstrap-{metadata['module_model']}-{version}.bin"
            binary = container_module.read_block(raw, packed[prefix+bootstrap]["offset"])["data"]
            check((b"/data/timetable/"+name.encode()+b"\0") in binary, f"{version} bootstrap 读取对应 ELF")
            check(binary == (ROOT/'build'/target['target_id']/'bootstrap/bootstrap.bin').read_bytes(), f"{version} bootstrap 与本次构建一致")
            if metadata["loader_family"] == "o66-staged":
                stage = "stage1.bin" if single_target else f"stage1-{metadata['module_model']}-{version}.bin"
                data = container_module.read_block(raw, packed[prefix+stage]["offset"])["data"]
                check(data == (ROOT/'build'/target['target_id']/'o66_stage1/stage1.bin').read_bytes(), f"{version} stage1 与本次构建一致")
        elif metadata["loader_family"] == "n67-staged":
            for stage, source in (("stage1.bin", "stages/stage1.bin"),
                                  ("stage2.bin", "stages/stage2.bin"),
                                  ("loader_profile.bin", f"firmwares/{target['target_id']}/loader_profile.lua")):
                item = packed[prefix + stage]
                data = container_module.read_block(raw, item["offset"])["data"]
                if stage == "stage1.bin":
                    # N67 wraps the raw stage1 machine code in a Lua word table.
                    check(data.startswith(b"return {size="), f"{version} {stage} 为 Lua stage1 表")
                else:
                    expected = ((ROOT / "build" / target["target_id"] / source).read_bytes()
                                if source.startswith("stages/") else
                                (ROOT / source).read_bytes())
                    check(data == expected, f"{version} {stage} 与本次构建一致")
    for name, record in metadata["artifacts"].items():
        check(hashlib.sha256((out/name).read_bytes()).hexdigest() == record["sha256"], f"{name} 哈希一致")
    check(metadata["device_status"] == "NOT_PROBED", "单安装包如实标记未真机验证")


def check_target(target_id: str) -> None:
    out = DIST / target_id
    info_path = out / "build-info.json"
    if info_path.is_file():
        metadata = json.loads(info_path.read_text(encoding="utf-8"))
        if metadata.get("kind") == "device-universal":
            print(f"\n== {target_id} 单安装包 ==")
            check_universal(out, metadata)
            return

    print(f"\n== {target_id} ==")
    profile = tomllib.loads((ROOT / "firmwares" / target_id / "profile.toml").read_text(encoding="utf-8"))
    module_manifest = tomllib.loads(
        next((ROOT / "module").glob("*/module.toml")).read_text(encoding="utf-8"))
    stem = module_manifest["module_id"]
    firmware_key = profile["firmware_key"]

    out = DIST / target_id
    if not out.is_dir():
        check(False, f"{target_id} dist 目录存在")
        return

    metadata = json.loads((out / "build-info.json").read_text(encoding="utf-8"))
    filename = metadata["module_file"]
    check(filename == f"{stem}-{metadata['module_model']}-{profile['firmware_version']}.elf", "模块文件名包含机型与固件")
    module_elf = (out / filename).read_bytes()
    kind, machine = elf_header(module_elf)
    check((kind, machine) == (1, 40), "模块 ELF 为 ELF32 ET_REL / EM_ARM",
          f"type={kind} machine={machine}")
    check((out / Path(filename).with_suffix(".ko")).read_bytes() == module_elf, ".ko 与 .elf 内容一致")
    check(b".init_array\0" in module_elf, "模块含 .init_array（modlib 构造器入口）")
    check(not any(name in module_elf for name in FORBIDDEN_SECTIONS),
          "无加载器不支持的节（.got/.tdata/.eh_frame）")

    container = out / f"{stem}-installer.bin"
    raw = container.read_bytes()
    info = container_module.inspect(container)
    check(raw[:4] == b"\x5a\xa5\x34\x12", "表盘容器魔数为 5A A5 34 12")
    check(info["magic"] == container_module.MAGIC, "容器主头魔数正确")
    check(info["version"] == container_module.version_word(module_manifest["version"]),
          "容器版本号与模块版本一致", f"{info['version']:#x}")
    check(info["id"] == module_manifest["watchface_id"] and len(info["id"]) == 12
          and info["id"].isdigit() and not info["id"].startswith("1209"),
          "表盘 ID 为 12 位自建 ID", info["id"])
    display = tomllib.loads(
        (ROOT / "devices" / profile["device"] / "display.toml").read_text(encoding="utf-8"))
    check(tuple(info["preview"]) == (display["width"], display["height"]),
          "预览块尺寸与机型一致", str(info["preview"]))

    prefix = f"_lua/{firmware_key}/"
    packed = {item["name"]: item for item in info["files"]}
    entry = next((item for item in info["files"] if item["index"] == info["entry_index"]), None)
    check(entry is not None and entry["type"] == container_module.TYPE_LUA
          and entry["name"] == prefix + "main.lua", "表盘启动入口指向 main.lua")
    expected = {prefix + "main.lua", prefix + filename,
                prefix + f"{stem}_icon.bin"}
    check(expected <= set(packed), "容器资源齐全", str(sorted(expected - set(packed))))
    check(all(name.startswith(prefix) for name in packed), "全部资源位于 _lua/<fw>/ 目录")

    payload = {name: container_module.read_block(raw, packed[name]["offset"])["data"]
               for name in expected if name in packed}
    check(payload[prefix + filename] == module_elf, "容器内嵌 ELF 与 dist 一致")
    loader_family = profile.get("loader", {}).get("loader_family", "insmod")
    if loader_family in ("band11-bootstrap", "o66-staged", "n67-staged"):
        stage = "stage2.bin" if loader_family == "n67-staged" else "bootstrap.bin"
        binary = container_module.read_block(raw, packed[prefix+stage]["offset"])["data"]
        check(b"/data/timetable/" + filename.encode() + b"\0" in binary,
              "原生加载器读取对应机型与固件的 ELF")
    icon = payload[prefix + f"{stem}_icon.bin"]
    if profile.get("lvgl_version", 9) == 8:
        header = struct.unpack_from("<I", icon)[0]
        width, height = (header >> 10) & 0x7ff, (header >> 21) & 0x7ff
        check(header & 0x3ff == 5 and len(icon) == 4 + width * height * (3 if profile.get("color_depth") == 16 else 4),
              "应用图标为 LVGL v8 TRUE_COLOR_ALPHA")
    if loader_family == "n67-staged":
        prefix_payload = {name:container_module.read_block(raw, item["offset"])["data"]
                          for name,item in packed.items()}
        for name in ["stage1.bin", "stage2.bin", "loader_profile.bin"]:
            check(prefix+name in prefix_payload, f"N67 加载资源 {name} 存在")
        check(prefix_payload.get(prefix+"stage2.bin") == (ROOT/"build"/target_id/"stages/stage2.bin").read_bytes(),
              "N67 包内 stage2 与当前构建一致")
        check(prefix_payload.get(prefix+"loader_profile.bin") == (ROOT/"firmwares"/target_id/"loader_profile.lua").read_bytes(),
              "N67 包内加载配置与固件目标一致")
    elif profile.get("lvgl_version", 9) != 8:
        check(icon[:1] == b"\x19" and len(icon) == 12 + struct.unpack_from("<H", icon, 6)[0]
              * struct.unpack_from("<H", icon, 8)[0], "应用图标为合法 LVGL 图片 bin")

    main_lua = payload[prefix + "main.lua"].decode("utf-8", "replace")
    check(profile["firmware_version"] in main_lua, "安装器内置当前固件版本")
    check(f"/dev/{stem}" in main_lua and f"/data/{stem}" in main_lua,
          "安装器使用本模块自己的设备节点与数据目录")

    recorded = json.loads((out / "build-info.json").read_text(encoding="utf-8"))
    for name, record in recorded["artifacts"].items():
        path = out / name
        check(path.is_file() and hashlib.sha256(path.read_bytes()).hexdigest() == record["sha256"],
              f"build-info 记录的 {name} 未变化")
    check(recorded["device_status"] == "NOT_PROBED", "真机状态如实标记为未验证")


def main(argv: list[str]) -> int:
    if argv:
        targets = argv
    else:
        targets = sorted(p.name for p in DIST.iterdir() if p.is_dir() and (p/"build-info.json").is_file()) if DIST.is_dir() else []
    if not targets:
        print("dist/ 下没有可检查的产物，先运行 python3 build.py --all")
        return 1
    for target_id in targets:
        check_target(target_id)
    print(f"\n{checks} 项检查，{len(failures)} 项失败")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
