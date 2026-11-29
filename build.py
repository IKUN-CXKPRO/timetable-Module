#!/usr/bin/env python3
"""环间课程表统一构建入口。

    python3 build.py --list-targets
    python3 build.py --target 10pro-3.101.043
    python3 build.py --device 10pro
    python3 build.py --all
    python3 build.py --target 10pro-3.101.043 --clean

一次构建完成：选目标 -> 编译模块 -> ELF 检查 -> 生成预览块 -> 打包表盘容器
-> 输出 dist/<target-id>/。

模块是**独立**的：自己注册 /dev/timetable，自己登记原生应用，由本项目的
表盘安装器 insmod，不依赖任何第三方 Supervisor。
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tomllib
import zlib
from dataclasses import dataclass, field
from pathlib import Path

ROOT = Path(__file__).resolve().parent
BUILD = ROOT / "build"
DIST = ROOT / "dist"

# 表盘容器打包器（取自 Chaos-Module tools/p67_pack.py）
sys.path.insert(0, str(ROOT / "toolchain" / "packaging"))
import watchface_container as container_module  # noqa: E402

ARM_FLAGS = [
    "--target=arm-none-eabi",
    "-mcpu=cortex-m33",
    "-mthumb",
    "-mfloat-abi=soft",
    "-ffreestanding",
    "-fno-common",
    "-fno-builtin",
    "-fno-stack-protector",
    "-fno-unwind-tables",
    "-fno-asynchronous-unwind-tables",
]

MODULE_FLAGS = [
    "-fdata-sections",
    "-ffunction-sections",
    "-Os",
    "-Wall",
    "-Wextra",
]

FORBIDDEN_SECTIONS = (".got", ".got.plt", ".tdata", ".tbss", ".eh_frame", ".eh_frame_hdr")


# --------------------------------------------------------------------------- 基础

def run(cmd: list[str], what: str, cwd: Path | None = None, env: dict | None = None) -> str:
    if os.environ.get("TT_VERBOSE"):
        print("  $ " + " ".join(str(c) for c in cmd))
    result = subprocess.run(cmd, cwd=str(cwd) if cwd else None, env=env,
                            capture_output=True, text=True)
    if result.returncode != 0:
        detail = (result.stdout + result.stderr).strip()
        raise SystemExit(f"失败：{what}（退出码 {result.returncode}）\n{detail}")
    return result.stdout + result.stderr


def find_tool(candidates: list[str]) -> str | None:
    for name in candidates:
        if os.path.isabs(name):
            if Path(name).is_file():
                return name
            continue
        found = shutil.which(name)
        if found:
            return found
    return None


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


# --------------------------------------------------------------------------- 目标

@dataclass
class Target:
    target_id: str
    device: str
    firmware_key: str
    directory: Path
    profile: dict
    module: dict = field(default_factory=dict)

    @property
    def out(self) -> Path:
        return BUILD / self.target_id

    @property
    def dist(self) -> Path:
        return DIST / self.target_id

    @property
    def display(self) -> dict:
        path = ROOT / "devices" / self.device / "display.toml"
        return tomllib.loads(path.read_text(encoding="utf-8")) if path.is_file() else {}


def load_module() -> dict:
    manifests = sorted((ROOT / "module").glob("*/module.toml"))
    if len(manifests) != 1:
        raise SystemExit(f"module/ 下应只有一个 module.toml，实际 {len(manifests)} 个")
    manifest = tomllib.loads(manifests[0].read_text(encoding="utf-8"))
    manifest["_dir"] = manifests[0].parent
    return manifest


def load_targets() -> list[Target]:
    module = load_module()
    targets: list[Target] = []
    for profile_path in sorted((ROOT / "firmwares").glob("*/profile.toml")):
        profile = tomllib.loads(profile_path.read_text(encoding="utf-8"))
        targets.append(Target(
            target_id=profile["target_id"],
            device=profile["device"],
            firmware_key=profile["firmware_key"],
            directory=profile_path.parent,
            profile=profile,
            module=module,
        ))
    if not targets:
        raise SystemExit("firmwares/ 下没有任何 profile.toml")
    return targets


def select(targets: list[Target], args) -> list[Target]:
    if args.all:
        return targets
    if args.device:
        picked = [t for t in targets if t.device == args.device]
        if not picked:
            raise SystemExit(f"device {args.device} 没有已适配固件")
        return picked
    if args.target:
        picked = [t for t in targets if t.target_id == args.target]
        if not picked:
            raise SystemExit(f"未登记目标 {args.target}；用 --list-targets 查看")
        return picked
    raise SystemExit("需要 --target / --device / --all 之一（或 --list-targets）")


# --------------------------------------------------------------------------- 模块编译

def check_elf(elf: Path) -> None:
    """ELF 结构检查：架构、可重定位、无未定义符号、有构造器、无禁用段。"""
    data = elf.read_bytes()
    if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
        raise SystemExit("模块不是 ELF32 little-endian")
    kind = int.from_bytes(data[16:18], "little")
    machine = int.from_bytes(data[18:20], "little")
    if (kind, machine) != (1, 40):
        raise SystemExit(f"模块不是 ET_REL / EM_ARM（type={kind} machine={machine}）")

    nm = find_tool(["llvm-nm", "/opt/homebrew/opt/llvm/bin/llvm-nm",
                    "/usr/local/opt/llvm/bin/llvm-nm", "arm-none-eabi-nm", "rust-nm"])
    readelf = find_tool(["llvm-readelf", "/opt/homebrew/opt/llvm/bin/llvm-readelf",
                         "/usr/local/opt/llvm/bin/llvm-readelf", "arm-none-eabi-readelf"])

    if nm:
        undefined = [line for line in run([nm, "-u", str(elf)], "读取未定义符号").splitlines()
                     if line.strip()]
        if undefined:
            raise SystemExit("模块存在未定义符号（modlib 不会替它解析）：\n" + "\n".join(undefined))
    else:
        print("  ! 未找到 llvm-nm：跳过未定义符号检查")

    if readelf:
        sections = run([readelf, "-S", str(elf)], "读取节表")
        if ".init_array" not in sections:
            raise SystemExit("模块缺少 .init_array：modlib 不会调用构造器")
        for banned in FORBIDDEN_SECTIONS:
            if banned in sections:
                raise SystemExit(f"模块包含加载器不支持的节：{banned}")
    else:
        print("  ! 未找到 llvm-readelf：跳过节表检查")


def build_module(target: Target) -> Path:
    module = target.module
    module_dir: Path = module["_dir"]
    out = target.out / "module"
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)

    clang = find_tool(["clang"])
    ld = find_tool(["ld.lld", "/opt/homebrew/bin/ld.lld"])
    if not clang or not ld:
        raise SystemExit("需要 clang 与 ld.lld（macOS: brew install llvm）")

    sources = [module_dir / s for s in module.get("sources", [])]
    sources += [ROOT / s for s in module.get("extra_sources", [])]
    sources += [ROOT / s for s in target.profile.get("extra_sources", [])]

    include_dirs: list[Path] = []
    fw_dir = target.directory
    include_dirs.append(fw_dir)
    presentation_device = target.profile.get("presentation_device", target.device)
    pres_dir = ROOT / "presentation" / "devices" / presentation_device
    if (pres_dir / "layout.h").is_file():
        include_dirs.append(pres_dir)
    for entry in module.get("include_dirs", []):
        if entry.startswith("presentation/devices/") and entry != f"presentation/devices/{presentation_device}":
            continue
        local = module_dir / entry
        include_dirs.append(local if local.is_dir() else ROOT / entry)

    device_meta_path = ROOT / "devices" / target.device / "device.toml"
    device_meta = tomllib.loads(device_meta_path.read_text(encoding="utf-8")) if device_meta_path.is_file() else {}
    mod_version = str(module.get("version", "0.0.0"))
    device_model = str(device_meta.get("device_model", target.device))

    flags = (
        list(ARM_FLAGS)
        + MODULE_FLAGS
        + [f"-DTT_SYNC_AVAILABLE={int(target.profile.get('phone_sync', False))}"]
        + [f"-D{d}" for d in module.get("defines", [])]
        + [
            f'-DTT_MODULE_VERSION="{mod_version}"',
            f'-DTT_DEVICE_MODEL="{device_model}"',
        ]
    )

    # 第三方源码（UnQLite）用 freestanding 的最小 libc 头，并关掉它自己的告警
    vendor_inc = ROOT / "platform" / "abi" / "mini_inc"
    vendor_names = set(module.get("vendor_sources", []))

    print(f"[2/5] 编译模块（{len(sources)} 个编译单元）")
    objects: list[Path] = []
    for index, source in enumerate(sources):
        if not source.is_file():
            raise SystemExit(f"源文件缺失：{source}")
        obj = out / f"{index}-{source.stem}.o"
        is_vendor = source.name in vendor_names
        extra = ["-w"] if is_vendor else []
        inc = [f"-I{d}" for d in include_dirs]
        if is_vendor:
            inc.append(f"-I{vendor_inc}")
        run([clang, *flags, *extra, *inc, "-c", str(source), "-o", str(obj)],
            f"编译 {source.name}")
        objects.append(obj)

    # UnQLite 是单文件 amalgamation，里面带着整套 Jx9 脚本引擎。模块只用 KV 接口，
    # 所以先在链接期按锚点把没被引用的函数裁掉（190KB -> 约 41KB）。
    anchors = module.get("link_anchors", [])
    trimmed: list[Path] = []
    for obj in objects:
        if obj.name.endswith("-unqlite.o") and anchors:
            keep = out / "unqlite.trimmed.o"
            args = [ld, "-r", "--gc-sections"]
            for a in anchors:
                args += ["-u", a]
            args += ["-o", str(keep), str(obj)]
            run(args, "裁剪 UnQLite（--gc-sections）")
            trimmed.append(keep)
        else:
            trimmed.append(obj)

    elf = target.out / f"{module['module_id']}.elf"
    ld_cmd = [ld, "-r"]
    if target.profile.get("loader", {}).get("loader_family") in ("band11-bootstrap", "n67-staged", "o66-staged"):
        ld_cmd += ["-T", str(ROOT / "loader" / "watchface" / "bootstrap" / "reloc_merge.ld")]
    ld_cmd += ["-o", str(elf), *[str(o) for o in trimmed]]
    run(ld_cmd, "链接模块")
    print(f"      module: {elf.stat().st_size} bytes")

    print("[3/5] ELF 检查（架构 / 未定义符号 / 构造器 / 禁用节）")
    check_elf(elf)
    print("      ok: ET_REL ARM，无未定义符号，.init_array 存在")
    return elf


# --------------------------------------------------------------------------- 打包

def build_band11_bootstrap(target: Target, module_elf: Path) -> bytes:
    clang = find_tool(["clang"])
    ld = find_tool(["ld.lld", "/opt/homebrew/bin/ld.lld"])
    objcopy = find_tool(["llvm-objcopy", "/opt/homebrew/opt/llvm/bin/llvm-objcopy",
                         "/usr/local/opt/llvm/bin/llvm-objcopy", "arm-none-eabi-objcopy"])
    if not clang or not ld or not objcopy:
        raise SystemExit("Band 11 bootstrap 需要 clang / ld.lld / llvm-objcopy")

    ldr = target.profile.get("loader", {})
    elf_bytes = module_elf.read_bytes()
    mod_crc = zlib.crc32(elf_bytes) & 0xFFFFFFFF
    stem = target.module["module_id"]
    out = target.out / "bootstrap"
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)

    defines = {
        "MODULE_SIZE": f"{len(elf_bytes)}u",
        "MODULE_CRC": f"0x{mod_crc:08x}u",
        "TT_ELF_PATH": f'"/data/{stem}/{stem}.elf"',
        "TT_DEV_PATH": f'"/dev/{stem}"',
        "FW_EXPECTED_VERSION": f'"{target.profile["firmware_version"]}"',
        "FW_EXPECTED_BUILD": f'"{target.profile["firmware_build"]}"',
        "FW_VERSION_ADDR": f'0x{int(ldr["fw_version_addr"]):08x}u',
        "FW_BUILD_ADDR": f'0x{int(ldr["fw_build_addr"]):08x}u',
        "FW_OPEN": f'0x{int(ldr["fw_open"]):08x}u',
        "FW_READ": f'0x{int(ldr["fw_read"]):08x}u',
        "FW_CLOSE": f'0x{int(ldr["fw_close"]):08x}u',
        "FW_MEMALIGN": f'0x{int(ldr["fw_memalign"]):08x}u',
        "FW_MALLINFO": f'0x{int(ldr["fw_mallinfo"]):08x}u',
        "FW_FREE": f'0x{int(ldr["fw_free"]):08x}u',
        "FW_UMEM_SLOT": f'0x{int(ldr["umem_slot"]):08x}u',
        "FW_MEMORY_CODE_ALIAS_DELTA": f'0x{int(ldr["mem_code_alias_delta"]):08x}u',
        "FW_CACHE_D_CLEAN": f'0x{int(ldr["cache_d_clean"]):08x}u',
        "FW_CACHE_BARRIER": f'0x{int(ldr["cache_barrier"]):08x}u',
        "FW_CACHE_I_INVALIDATE": f'0x{int(ldr["cache_i_invalidate"]):08x}u',
    }
    if ldr.get("loader_family") == "o66-staged":
        defines.update({
            "FW_O66_MPU": "1u",
            "FW_MPU_TYPE": f'0x{int(ldr["mpu_type_addr"]):08x}u',
            "FW_MAIR0": f'0x{int(ldr["mair0_addr"]):08x}u',
            "FW_MPU_RNR": f'0x{int(ldr["mpu_rnr"]):08x}u',
            "FW_MPU_RBAR": f'0x{int(ldr["mpu_rbar"]):08x}u',
            "FW_MPU_RLAR": f'0x{int(ldr["mpu_rlar"]):08x}u',
            "FW_MPU_REGION_COUNT": f'{int(ldr["mpu_region_count"])}u',
            "FW_MPU_ALLOCATE": f'0x{int(ldr["mpu_allocate"]):08x}u',
            "FW_MPU_CONFIGURE": f'0x{int(ldr["mpu_configure"]):08x}u',
            "FW_MPU_RELEASE": f'0x{int(ldr["mpu_release"]):08x}u',
            "FW_IMAGE_ACCESS_ATTR": f'{int(ldr["image_access_attr"])}u',
            "FW_EXEC_MEM_ATTR": f'{int(ldr["exec_mem_attr"])}u',
        })

    obj = out / "bootstrap.o"
    elf = out / "bootstrap.elf"
    bin_path = out / "bootstrap.bin"
    boot_src = ROOT / "loader" / "watchface" / "bootstrap" / "bootstrap.c"
    boot_ld = ROOT / "loader" / "watchface" / "bootstrap" / "bootstrap.ld"
    flags = list(ARM_FLAGS) + ["-fPIC", "-Os", "-ffunction-sections", "-fdata-sections", "-Wall", "-Wextra"]
    flags += [f"-D{k}={v}" for k, v in defines.items()]
    run([clang, *flags, "-c", str(boot_src), "-o", str(obj)], "编译 Band 11 bootstrap")
    run([ld, "--gc-sections", "-T", str(boot_ld), str(obj), "-o", str(elf)], "链接 Band 11 bootstrap")
    run([objcopy, "-O", "binary", str(elf), str(bin_path)], "提取 bootstrap.bin")
    return bin_path.read_bytes()


def build_o66_stage1(target: Target, stage2_bytes: bytes) -> bytes:
    clang = find_tool(["clang"])
    ld = find_tool(["ld.lld", "/opt/homebrew/bin/ld.lld"])
    objcopy = find_tool(["llvm-objcopy", "/opt/homebrew/opt/llvm/bin/llvm-objcopy",
                         "/usr/local/opt/llvm/bin/llvm-objcopy", "arm-none-eabi-objcopy"])
    if not clang or not ld or not objcopy:
        raise SystemExit("o66 stage1 需要 clang / ld.lld / llvm-objcopy")

    ldr = target.profile.get("loader", {})
    stage2_crc = zlib.crc32(stage2_bytes) & 0xFFFFFFFF
    stem = target.module["module_id"]
    out = target.out / "o66_stage1"
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)

    defines = {
        "TT_STAGE2_PATH": f'"/data/{stem}/bootstrap.bin"',
        "TT_STAGE2_SIZE": f"{len(stage2_bytes)}u",
        "TT_STAGE2_CRC": f"0x{stage2_crc:08x}u",
        "FW_EXPECTED_VERSION": f'"{target.profile["firmware_version"]}"',
        "FW_EXPECTED_BUILD": f'"{target.profile["firmware_build"]}"',
        "FW_VERSION_ADDR": f'0x{int(ldr["fw_version_addr"]):08x}u',
        "FW_BUILD_ADDR": f'0x{int(ldr["fw_build_addr"]):08x}u',
        "FW_MPU_TYPE": f'0x{int(ldr["mpu_type_addr"]):08x}u',
        "FW_MAIR0": f'0x{int(ldr["mair0_addr"]):08x}u',
        "FW_MAIR0_EXPECTED": f'0x{int(ldr["mair0_expected"]):08x}u',
        "FW_MPU_RNR": f'0x{int(ldr["mpu_rnr"]):08x}u',
        "FW_MPU_RBAR": f'0x{int(ldr["mpu_rbar"]):08x}u',
        "FW_MPU_RLAR": f'0x{int(ldr["mpu_rlar"]):08x}u',
        "FW_MPU_REGION_COUNT": f'{int(ldr["mpu_region_count"])}u',
        "FW_ICACHE_CONTROL": f'0x{int(ldr["icache_ctrl"]):08x}u',
        "FW_DCACHE_CONTROL": f'0x{int(ldr["dcache_ctrl"]):08x}u',
        "FW_KMEM_SLOT": f'0x{int(ldr["kmem_slot"]):08x}u',
        "FW_KMEM_BEGIN": f'0x{int(ldr["kmem_begin"]):08x}u',
        "FW_KMEM_END": f'0x{int(ldr["kmem_end"]):08x}u',
        "FW_KMEM_MALLOC": f'0x{int(ldr["kmem_malloc"]):08x}u',
        "FW_KMEM_FREE": f'0x{int(ldr["kmem_free"]):08x}u',
        "FW_MALLINFO": f'0x{int(ldr["fw_mallinfo"]):08x}u',
        "FW_OPEN": f'0x{int(ldr["fw_open"]):08x}u',
        "FW_READ": f'0x{int(ldr["fw_read"]):08x}u',
        "FW_CLOSE": f'0x{int(ldr["fw_close"]):08x}u',
        "FW_MPU_ALLOCATE": f'0x{int(ldr["mpu_allocate"]):08x}u',
        "FW_MPU_CONFIGURE": f'0x{int(ldr["mpu_configure"]):08x}u',
        "FW_MPU_RELEASE": f'0x{int(ldr["mpu_release"]):08x}u',
        "FW_EXEC_ACCESS_ATTR": f'{int(ldr["exec_access_attr"])}u',
        "FW_EXEC_MEM_ATTR": f'{int(ldr["exec_mem_attr"])}u',
        "FW_CACHE_D_CLEAN": f'0x{int(ldr["cache_d_clean"]):08x}u',
        "FW_CACHE_BARRIER": f'0x{int(ldr["cache_barrier"]):08x}u',
        "FW_CACHE_I_INVALIDATE": f'0x{int(ldr["cache_i_invalidate"]):08x}u',
    }

    obj = out / "o66_stage1.o"
    elf = out / "o66_stage1.elf"
    bin_path = out / "stage1.bin"
    s1_src = ROOT / "loader" / "watchface" / "o66" / "o66_stage1.c"
    s1_ld = ROOT / "loader" / "watchface" / "o66" / "o66_stage1.ld"
    flags = list(ARM_FLAGS) + ["-fPIC", "-Os", "-ffunction-sections", "-fdata-sections", "-Wall", "-Wextra"]
    flags += [f"-D{k}={v}" for k, v in defines.items()]
    run([clang, *flags, "-c", str(s1_src), "-o", str(obj)], "编译 o66 stage1")
    run([ld, "--gc-sections", "-T", str(s1_ld), str(obj), "-o", str(elf)], "链接 o66 stage1")
    run([objcopy, "-O", "binary", str(elf), str(bin_path)], "提取 stage1.bin")
    return bin_path.read_bytes()


def render_installer(target: Target, extra_profile: dict | None = None) -> bytes:
    module = target.module
    loader_family = target.profile.get("loader", {}).get("loader_family", "insmod")
    progress = (ROOT / "loader" / "watchface" / "lua" / "progress.lua").read_text(encoding="utf-8")
    ui = (ROOT / "loader" / "watchface" / "lua" / "installer_ui.lua").read_text(encoding="utf-8")
    device_meta = tomllib.loads(
        (ROOT / "devices" / target.device / "device.toml").read_text(encoding="utf-8"))

    stem = module["module_id"]
    if loader_family == "n67-staged":
        template = (ROOT / "loader/watchface/templates/installer_n67.lua").read_text(encoding="utf-8")
        config = {
            "module_file": f"{stem}-{target.firmware_key}.bin",
            "firmware_version": target.profile["firmware_version"],
            "version_address": target.profile["loader"]["version_address"],
            **(extra_profile or {}),
        }
        replacements = {
            "-- @CONFIG@": "local CONFIG = " + lua_value(config),
            "-- @UI@": "local installer_ui = (function()\n" + ui + "\nend)()",
            "-- @BACKEND@": (ROOT / "loader/watchface/n67/backend.lua").read_text(encoding="utf-8"),
        }
    elif loader_family == "band11-bootstrap":
        template = (ROOT / "loader" / "watchface" / "templates" / "installer_band11.lua").read_text(encoding="utf-8")
        ldr = target.profile["loader"]
        profile = {
            "target_id": target.target_id,
            "firmware_version": target.profile["firmware_version"],
            "firmware_build": target.profile["firmware_build"],
            "lua_version": ldr["lua_version"],
            "identity_path": ldr["identity_path"],
            "pmain": int(ldr["pmain"]),
            "pmain_error_handler": int(ldr["pmain_error_handler"]),
            "os_execute": int(ldr["os_execute"]),
            "io_open": int(ldr["io_open"]),
            "cache_d_clean": int(ldr["cache_d_clean"]),
            "cache_barrier": int(ldr["cache_barrier"]),
            "cache_i_invalidate": int(ldr["cache_i_invalidate"]),
            "mem_code_alias_delta": int(ldr["mem_code_alias_delta"]),
            "mailbox_offset": 8,
            **(extra_profile or {}),
        }
        config = {
            "token": stem,
            "title": f"{module['display_name']} 安装器",
            "device_name": device_meta.get("device_model", target.device),
            "data_dir": f"/data/{stem}",
            "device": f"/dev/{stem}",
            "icon_name": f"{stem}_icon.bin",
            "cmd_register": "R",
            "status_magic": 0x31305454,
            "profile": profile,
        }
        replacements = {
            "-- @CONFIG@": "local CONFIG = " + lua_value(config),
            "-- @UI@": "local installer_ui = (function()\n" + ui + "\nend)()",
            "-- @PROGRESS@": "local progress = (function()\n" + progress + "\nend)()",
        }
    elif loader_family == "o66-staged":
        template = (ROOT / "loader" / "watchface" / "templates" / "installer_o66.lua").read_text(encoding="utf-8")
        ldr = target.profile["loader"]
        profile = {
            "target_id": target.target_id,
            "firmware_version": target.profile["firmware_version"],
            "firmware_build": target.profile["firmware_build"],
            "lua_version": ldr["lua_version"],
            "identity_path": ldr["identity_path"],
            "stage0_storage": ldr["stage0_storage"],
            "stage0_size": int(ldr["stage0_size"]),
            "stage0_mailbox_offset": int(ldr["stage0_mailbox_offset"]),
            "stage0_exec_size": int(ldr["stage0_exec_size"]),
            "mpu_region_count": int(ldr["mpu_region_count"]),
            "mpu_bitmap": int(ldr["mpu_bitmap"]),
            "mpu_type_addr": int(ldr["mpu_type_addr"]),
            "mair0_addr": int(ldr["mair0_addr"]),
            "mair0_expected": int(ldr["mair0_expected"]),
            "mpu_rnr": int(ldr["mpu_rnr"]),
            "mpu_rbar": int(ldr["mpu_rbar"]),
            "mpu_rlar": int(ldr["mpu_rlar"]),
            "mpu_sync": int(ldr["mpu_sync"]),
            "rw_access_attr": int(ldr["rw_access_attr"]),
            "exec_access_attr": int(ldr["exec_access_attr"]),
            "exec_mem_attr": int(ldr["exec_mem_attr"]),
            "cache_d_clean": int(ldr["cache_d_clean"]),
            "cache_i_invalidate": int(ldr["cache_i_invalidate"]),
            "umem_slot": int(ldr["umem_slot"]),
            "umem_descriptor": int(ldr["umem_descriptor"]),
            "mem_data_begin": int(ldr["mem_data_begin"]),
            "mem_data_end": int(ldr["mem_data_end"]),
            "os_execute": int(ldr["os_execute"]),
            **(extra_profile or {}),
        }
        config = {
            "token": stem,
            "title": f"{module['display_name']} 安装器",
            "device_name": device_meta.get("device_model", target.device),
            "data_dir": f"/data/{stem}",
            "device": f"/dev/{stem}",
            "icon_name": f"{stem}_icon.bin",
            "cmd_register": "R",
            "status_magic": 0x31305454,
            "profile": profile,
        }
        replacements = {
            "-- @CONFIG@": "local CONFIG = " + lua_value(config),
            "-- @UI@": "local installer_ui = (function()\n" + ui + "\nend)()",
            "-- @PROGRESS@": "local progress = (function()\n" + progress + "\nend)()",
        }
    else:
        family = target.firmware_key.rsplit("-", 1)[0]
        device_hook = ROOT / "loader" / "watchface" / "lua" / f"device-{family}.lua"
        if not device_hook.is_file():
            raise SystemExit(f"缺少设备族钩子：device-{family}.lua")
        template = (ROOT / "loader" / "watchface" / "templates" / "installer.lua").read_text(encoding="utf-8")
        config = {
            "token": stem,
            "title": f"{module['display_name']} 安装器",
            "device_name": device_meta.get("device_model", target.device),
            "data_dir": f"/data/{stem}",
            "device": f"/dev/{stem}",
            "icon_name": f"{stem}_icon.bin",
            "cmd_register": "R",
            "status_magic": 0x31305454,
            "targets": {
                target.profile["firmware_version"]: {
                    "id": target.firmware_key,
                    "module": f"{stem}-{target.firmware_key}.bin",
                    "icon": f"{stem}_icon.bin",
                }
            },
        }
        replacements = {
            "-- @CONFIG@": "local CONFIG = " + lua_value(config),
            "-- @UI@": "local installer_ui = (function()\n" + ui + "\nend)()",
            "-- @PROGRESS@": "local progress = (function()\n" + progress + "\nend)()",
            "-- @DEVICE@": device_hook.read_text(encoding="utf-8").rstrip("\n"),
        }

    source = template
    for marker, replacement in replacements.items():
        if source.count(marker) != 1:
            raise SystemExit(f"安装器模板标记异常：{marker}")
        source = source.replace(marker, replacement)
    header = ("-- 由 build.py 生成，请勿手改。target="
              f"{target.target_id} module={stem} {module['version']}\n")
    return (header + source).encode("utf-8")


def lua_value(value) -> str:
    if value is None:
        return "nil"
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, str):
        return json.dumps(value, ensure_ascii=False)
    if isinstance(value, dict):
        return "{" + ",\n".join(f"[{lua_value(k)}]={lua_value(v)}" for k, v in value.items()) + "}"
    if isinstance(value, list):
        return "{" + ",".join(lua_value(v) for v in value) + "}"
    if isinstance(value, int):
        return f"{value}"
    return str(value)


def package_target(target: Target, module_elf: Path, icon: Path) -> None:
    module = target.module
    stem = module["module_id"]
    installer = target.out / "installer"
    if installer.exists():
        shutil.rmtree(installer)
    lua_dir = installer / "_lua" / target.firmware_key
    lua_dir.mkdir(parents=True)

    # 容器内资源与 main.lua 同目录：运行时的 SCRIPT_PATH 就是 _lua/<fw>/ 目录。
    mod_bytes = module_elf.read_bytes()
    icon_bytes = icon.read_bytes()
    mod_filename = f"{stem}-{target.firmware_key}.bin"
    loader_family = target.profile.get("loader", {}).get("loader_family", "insmod")
    if loader_family == "n67-staged":
        import n67_loader
        # LVGL v8 TRUE_COLOR_ALPHA: 4-byte header plus BGRA8888 pixels.
        width = int.from_bytes(icon_bytes[4:6], "little")
        height = int.from_bytes(icon_bytes[6:8], "little")
        stride = int.from_bytes(icon_bytes[8:10], "little")
        import struct
        pixels = b"".join(icon_bytes[12 + y*stride:12 + y*stride + width*4] for y in range(height))
        icon_bytes = struct.pack("<I",5 | width<<10 | height<<21) + pixels
        resources = n67_loader.resources(ROOT,target,module_elf,mod_filename,run,find_tool)
        resources.update({
            "main.lua": render_installer(target,{"module_size":len(mod_bytes),"icon_size":len(icon_bytes)}),
            mod_filename: mod_bytes,
            f"{stem}_icon.bin": icon_bytes,
        })
    elif loader_family == "band11-bootstrap":
        boot_bytes = build_band11_bootstrap(target, module_elf)
        extra_profile = {
            "module_file": mod_filename,
            "module_size": len(mod_bytes),
            "module_crc": zlib.crc32(mod_bytes) & 0xFFFFFFFF,
            "bootstrap_size": len(boot_bytes),
            "bootstrap_crc": zlib.crc32(boot_bytes) & 0xFFFFFFFF,
            "icon_size": len(icon_bytes),
            "icon_crc": zlib.crc32(icon_bytes) & 0xFFFFFFFF,
        }
        resources = {
            "main.lua": render_installer(target, extra_profile),
            "bootstrap.bin": boot_bytes,
            mod_filename: mod_bytes,
            f"{stem}_icon.bin": icon_bytes,
        }
    elif loader_family == "o66-staged":
        boot_bytes = build_band11_bootstrap(target, module_elf)
        stage1_bytes = build_o66_stage1(target, boot_bytes)
        extra_profile = {
            "module_file": mod_filename,
            "module_size": len(mod_bytes),
            "module_crc": zlib.crc32(mod_bytes) & 0xFFFFFFFF,
            "bootstrap_size": len(boot_bytes),
            "bootstrap_crc": zlib.crc32(boot_bytes) & 0xFFFFFFFF,
            "stage1_size": len(stage1_bytes),
            "stage1_crc": zlib.crc32(stage1_bytes) & 0xFFFFFFFF,
            "icon_size": len(icon_bytes),
            "icon_crc": zlib.crc32(icon_bytes) & 0xFFFFFFFF,
        }
        resources = {
            "main.lua": render_installer(target, extra_profile),
            "stage1.bin": stage1_bytes,
            "bootstrap.bin": boot_bytes,
            mod_filename: mod_bytes,
            f"{stem}_icon.bin": icon_bytes,
        }
    else:
        resources = {
            "main.lua": render_installer(target),
            mod_filename: mod_bytes,
            f"{stem}_icon.bin": icon_bytes,
        }
    for name, data in resources.items():
        (lua_dir / name).write_bytes(data)

    luac = find_tool(["luac", "/opt/homebrew/bin/luac"])
    if luac:
        run([luac, "-p", str(lua_dir / "main.lua")], "校验安装器 Lua 语法")
        print("      ok: 安装器 Lua 语法通过")
    else:
        print("  ! 未找到 luac：跳过安装器 Lua 语法检查")

    print("[4/5] 生成表盘预览块")
    preview = target.out / "preview.block"
    width = int(target.display.get("width", 336))
    height = int(target.display.get("height", 480))
    run([sys.executable, str(ROOT / "toolchain" / "packaging" / "make_preview.py"), str(preview),
         "--width", str(width), "--height", str(height)], "生成预览块")

    spec = {
        "id": module["watchface_id"],
        "name": module["watchface_name"],
        "style_name": module["display_name"],
        "version": module["version"],
        "preview": str(preview),
        "preview_size": (width, height),
        # N67 stages are added before main.lua. Resolve the executable resource
        # by name instead of treating the first payload as the Lua UI entry.
        "entry_index": list(resources).index("main.lua"),
        "files": [
            {"name": f"_lua/{target.firmware_key}/{name}", "path": str(lua_dir / name)}
            for name in resources
        ],
    }
    (target.out / "container-spec.json").write_text(
        json.dumps(spec, ensure_ascii=False, indent=2), encoding="utf-8")

    target.dist.mkdir(parents=True, exist_ok=True)
    for stale in target.dist.iterdir():
        if stale.is_file():
            stale.unlink()

    print("[5/5] 打包表盘容器")
    container = target.dist / f"{stem}-installer.bin"
    info = container_module.build(spec, container)
    problems = container_module.verify(container, spec)
    if problems:
        raise SystemExit("表盘容器回读校验失败：" + "；".join(problems))
    print(f"      {container.name} v{module['version']} id={module['watchface_id']} "
          f"({info['size']} bytes, {len(resources)} 个资源)")

    (target.dist / f"{stem}.elf").write_bytes(module_elf.read_bytes())
    (target.dist / f"{stem}.ko").write_bytes(module_elf.read_bytes())

    manifest = {
        "target_id": target.target_id,
        "device": target.device,
        "firmware_key": target.firmware_key,
        "firmware_version": target.profile["firmware_version"],
        "firmware_sha256": target.profile["firmware_sha256"],
        "module_id": stem,
        "module_version": module["version"],
        "watchface_id": module["watchface_id"],
        "container": {"file": container.name, "size": info["size"],
                      "version_word": container_module.version_word(module["version"])},
        "artifacts": {
            path.name: {"size": path.stat().st_size, "sha256": sha256_file(path)}
            for path in sorted(target.dist.iterdir()) if path.is_file()
        },
        "device_status": "NOT_PROBED",
    }
    (target.dist / "build-info.json").write_text(
        json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


# --------------------------------------------------------------------------- 主流程

def build_target(target: Target) -> None:
    print(f"\n=== {target.target_id}（{target.device} / {target.firmware_key}）===")
    target.out.mkdir(parents=True, exist_ok=True)
    stem = target.module["module_id"]
    icon = target.out / f"{stem}_icon.bin"
    icon_source = target.module.get("icon")
    if icon_source:
        source = ROOT / icon_source
        if not source.is_file():
            raise SystemExit(f"模块声明的图标不存在：{icon_source}")
        print(f"[1/5] 应用图标：沿用 {icon_source}（{source.stat().st_size} bytes）")
        shutil.copyfile(source, icon)
    else:
        print("[1/5] 生成应用图标")
        run([sys.executable, str(ROOT / "toolchain" / "packaging" / "make_icon.py"), str(icon)],
            "生成应用图标")
    module_elf = build_module(target)
    package_target(target, module_elf, icon)
    print(f"完成：{target.dist}")


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description="环间课程表统一构建入口")
    parser.add_argument("--target", help="精确固件目标 ID，如 10pro-3.101.043")
    parser.add_argument("--device", help="机型，如 10pro")
    parser.add_argument("--all", action="store_true", help="构建全部已适配目标")
    parser.add_argument("--list-targets", action="store_true", help="列出已登记目标")
    parser.add_argument("--clean", action="store_true", help="清理该目标的中间产物与产物")
    args = parser.parse_args(argv)

    targets = load_targets()
    if args.list_targets:
        widths = max(len(t.target_id) for t in targets)
        for t in targets:
            module = t.module
            print(f"{t.target_id.ljust(widths)}  device={t.device}  "
                  f"fw={t.profile['firmware_version']}  module={module['module_id']} {module['version']}")
        return 0

    selected = select(targets, args)
    if args.clean:
        for t in selected:
            for path in (t.out, t.dist):
                if path.exists():
                    shutil.rmtree(path)
                    print(f"清理 {path}")
        return 0

    for t in selected:
        build_target(t)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
