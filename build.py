#!/usr/bin/env python3
"""环间课程表统一构建入口。

    python3 build.py --list-targets
    python3 build.py --target p67-3.101.043
    python3 build.py --device p67
    python3 build.py --device q66 --universal
    python3 build.py --all
    python3 build.py --all --universal
    python3 build.py --target p67-3.101.043 --clean

一次构建完成：选目标 -> 编译模块 -> ELF 检查 -> 生成预览块 -> 打包表盘容器
-> 输出 dist/<target-id>/，或在 --universal 下输出 dist/<device>/。

模块是**独立**的：自己注册 /dev/timetable，自己登记原生应用，由本项目的
表盘安装器 insmod，不依赖任何第三方 Supervisor。
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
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
    def model(self) -> str:
        path = ROOT / "devices" / self.device / "device.toml"
        meta = tomllib.loads(path.read_text(encoding="utf-8"))
        return meta.get("module_model", self.device)

    @property
    def module_filename(self) -> str:
        model, version = self.model, self.profile["firmware_version"]
        if not re.fullmatch(r"[a-z0-9_]+", model) or not re.fullmatch(r"[0-9]+(?:\.[0-9]+){2}", version):
            raise SystemExit(f"无效模块机型/固件名称：{model} / {version}")
        return f"{self.module['module_id']}-{model}-{version}.elf"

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
        picked = [t for t in targets if t.device == args.device or t.model == args.device]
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

    legacy = target.out / f"{module['module_id']}.elf"
    if legacy.is_file(): legacy.unlink()
    elf = target.out / target.module_filename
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
        "TT_ELF_PATH": f'"/data/{stem}/{target.module_filename}"',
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
    if not ldr.get("cooperative_load"):
        defines["MODULE_SIZE"] = f"{len(elf_bytes)}u"
        defines["MODULE_CRC"] = f"0x{mod_crc:08x}u"
    if ldr.get("cooperative_load"):
        defines["FW_COOPERATIVE_LOAD"] = "1u"
        defines["FW_LSEEK"] = f'0x{int(ldr["fw_lseek"]):08x}u'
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
    if ldr.get("cooperative_load"): flags.append("-mrestrict-it")
    flags += [f"-D{k}={v}" for k, v in defines.items()]
    run([clang, *flags, "-c", str(boot_src), "-o", str(obj)], "编译 Band 11 bootstrap")
    objects = [obj]
    if ldr.get("loader_family") == "o66-staged":
        reloc = out / "arm_reloc.o"
        run([clang, *flags, "-c", str(ROOT / "loader/watchface/n67/canopus_arm_reloc.c"),
             "-o", str(reloc)], "编译 O66 Thumb 重定位组件")
        objects.append(reloc)
    run([ld, "--gc-sections", "-T", str(boot_ld), *map(str, objects), "-o", str(elf)], "链接 Band 11 bootstrap")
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

    if ldr.get("cooperative_load"):
        defines["FW_COOPERATIVE_LOAD"] = "1u"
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


def band11_profile(target: Target, extra: dict | None = None) -> dict:
    ldr = target.profile["loader"]
    profile = {"target_id": target.target_id,
               "firmware_version": target.profile["firmware_version"],
               "firmware_build": target.profile["firmware_build"],
               "lua_version": ldr["lua_version"], "identity_path": ldr["identity_path"],
               "mailbox_offset": 8}
    for key in ("pmain", "pmain_error_handler", "os_execute", "io_open", "cache_d_clean",
                "cache_barrier", "cache_i_invalidate", "mem_code_alias_delta"):
        profile[key] = int(ldr[key])
    profile.update(extra or {})
    return profile


def o66_profile(target: Target, extra: dict | None = None) -> dict:
    return {
        **target.profile["loader"],
        "target_id": target.target_id,
        "firmware_version": target.profile["firmware_version"],
        "firmware_build": target.profile["firmware_build"],
        **(extra or {}),
    }


def render_installer(target: Target, extra_profile: dict | None = None,
                     profiles: dict | None = None, targets: dict | None = None) -> bytes:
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
            "module_file": target.module_filename,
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
        profile = band11_profile(target, extra_profile)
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
        profile = o66_profile(target, extra_profile)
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
                    "module": target.module_filename,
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

    if profiles:
        config["profiles"] = profiles
    if targets:
        config["targets"] = targets
    names = ([p["module_file"] for p in profiles.values()] if profiles else
             [p["module"] for p in targets.values()] if targets else [target.module_filename])
    config["module_names"] = names
    catalogue = (ROOT / "loader/watchface/lua/module_catalog.lua").read_text(encoding="utf-8")
    replacements["-- @CONFIG@"] = (
        "local CONFIG = " + lua_value(config) + "\nlocal module_catalog = (function()\n" + catalogue
        + "\nend)()\nCONFIG.device_name, CONFIG.supported_versions = module_catalog.describe(CONFIG.module_names)"
    )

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


def package_target(target: Target, module_elf: Path, icon: Path, emit_dist: bool = True) -> None:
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
    mod_filename = target.module_filename
    loader_family = target.profile.get("loader", {}).get("loader_family", "insmod")
    if target.profile.get("image_format") == "lvgl8-rgb565a8":
        # N66 LVGL v8 TRUE_COLOR_ALPHA: RGB565 little-endian + alpha per pixel.
        import struct
        width = int.from_bytes(icon_bytes[4:6], "little")
        height = int.from_bytes(icon_bytes[6:8], "little")
        stride = int.from_bytes(icon_bytes[8:10], "little")
        pixels = bytearray()
        for y in range(height):
            for x in range(width):
                b, g, r, a = icon_bytes[12+y*stride+x*4:16+y*stride+x*4]
                pixels += struct.pack("<HB", (r>>3)<<11 | (g>>2)<<5 | b>>3, a)
        icon_bytes = struct.pack("<I", 5 | width<<10 | height<<21) + pixels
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

    if not emit_dist:
        print("[5/5] 资源已准备，交由设备单安装包打包")
        return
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

    (target.dist / target.module_filename).write_bytes(module_elf.read_bytes())
    (target.dist / Path(target.module_filename).with_suffix(".ko")).write_bytes(module_elf.read_bytes())

    manifest = {
        "target_id": target.target_id,
        "device": target.device,
        "firmware_key": target.firmware_key,
        "firmware_version": target.profile["firmware_version"],
        "firmware_sha256": target.profile["firmware_sha256"],
        "module_id": stem,
        "module_model": target.model,
        "module_file": target.module_filename,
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

def build_target(target: Target, emit_dist: bool = True) -> None:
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
    package_target(target, module_elf, icon, emit_dist)
    print(f"完成：{target.dist if emit_dist else target.out}")


def package_universal(targets: list[Target]) -> Path:
    """One device, exact per-firmware ELF/bootstrap pairs, one watchface entry."""
    first = targets[0]
    if len({t.device for t in targets}) != 1 or len({t.model for t in targets}) != 1:
        raise SystemExit("单安装包必须属于同一设备")
    versions = [t.profile["firmware_version"] for t in targets]
    if len(set(versions)) != len(versions):
        raise SystemExit("同一固件版本有多个构建，不能仅按版本号选择，请拆分目标")
    families = {t.profile.get("loader", {}).get("loader_family", "insmod") for t in targets}
    if len(families) != 1:
        raise SystemExit("同一单安装包不能混用不同加载器系列")
    family = next(iter(families))
    if len(targets) > 1 and family not in ("band11-bootstrap", "o66-staged", "insmod"):
        raise SystemExit(f"{family} 尚未提供多固件路由；当前该设备可打包单固件")
    targets = sorted(targets, key=lambda t: tuple(map(int, t.profile["firmware_version"].split("."))))
    for target in targets:
        build_target(target, emit_dist=False)
    first = targets[0]
    stem = first.module["module_id"]
    resources: dict[str, bytes] = {}
    profiles, routes = {}, {}
    for target in targets:
        folder = target.out / "installer" / "_lua" / target.firmware_key
        current = {path.name: path.read_bytes() for path in folder.iterdir() if path.is_file()}
        if len(targets) == 1:
            resources = current
            break
        icon_name = f"{stem}_icon.bin"
        if icon_name in resources and resources[icon_name] != current[icon_name]:
            raise SystemExit("同机型各固件图标格式不一致，不能共用安装包图标")
        resources[icon_name] = current[icon_name]
        filename = target.module_filename
        resources[filename] = current[filename]
        if family in ("band11-bootstrap", "o66-staged"):
            bootstrap = f"bootstrap-{target.model}-{target.profile['firmware_version']}.bin"
            resources[bootstrap] = current["bootstrap.bin"]
            extra = {
                "module_file": filename, "module_size": len(current[filename]),
                "module_crc": zlib.crc32(current[filename]) & 0xffffffff,
                "bootstrap_file": bootstrap, "bootstrap_size": len(current["bootstrap.bin"]),
                "bootstrap_crc": zlib.crc32(current["bootstrap.bin"]) & 0xffffffff,
                "icon_size": len(current[icon_name]), "icon_crc": zlib.crc32(current[icon_name]) & 0xffffffff,
            }
            if family == "o66-staged":
                stage1 = f"stage1-{target.model}-{target.profile['firmware_version']}.bin"
                resources[stage1] = current["stage1.bin"]
                extra.update(stage1_file=stage1, stage1_size=len(current["stage1.bin"]),
                             stage1_crc=zlib.crc32(current["stage1.bin"]) & 0xffffffff)
            profiles[target.profile["firmware_version"]] = (
                o66_profile(target, extra) if family == "o66-staged" else band11_profile(target, extra))
        else:
            routes[target.profile["firmware_version"]] = {
                "id": target.firmware_key, "module": filename, "icon": icon_name,
            }
    if len(targets) > 1:
        resources["main.lua"] = render_installer(
            first, profiles.get(first.profile["firmware_version"]), profiles or None, routes or None)
    root = BUILD / "universal" / first.device
    root.mkdir(parents=True, exist_ok=True)
    for name, data in resources.items():
        (root / name).write_bytes(data)
    luac = find_tool(["luac", "/opt/homebrew/bin/luac"])
    if luac:
        run([luac, "-p", str(root / "main.lua")], "校验单安装包 Lua")
    prefix = f"_lua/{stem}-{first.model}/"
    spec = {
        "id": first.module["watchface_id"], "name": first.module["watchface_name"],
        "style_name": first.module["display_name"], "version": first.module["version"],
        "preview": str(first.out / "preview.block"),
        "preview_size": (int(first.display["width"]), int(first.display["height"])),
        "entry_index": list(resources).index("main.lua"),
        "files": [{"name": prefix+name, "path": str(root/name)} for name in resources],
    }
    out = DIST / first.device
    out.mkdir(parents=True, exist_ok=True)
    for path in out.iterdir():
        if path.is_file(): path.unlink()
    container = out / f"{stem}-{first.model}-installer.bin"
    info = container_module.build(spec, container)
    problems = container_module.verify(container, spec)
    if problems:
        raise SystemExit("单安装包回读校验失败：" + "；".join(problems))
    members = []
    for target in targets:
        filename = target.module_filename
        (out / filename).write_bytes(resources[filename])
        members.append({"target_id": target.target_id, "firmware_version": target.profile["firmware_version"],
                        "firmware_build": target.profile["firmware_build"],
                        "firmware_sha256": target.profile["firmware_sha256"], "module_file": filename,
                        "module_sha256": sha256_file(out / filename)})
    manifest = {
        "kind": "device-universal", "device": first.device, "module_model": first.model,
        "module_version": first.module["version"], "resource_prefix": prefix,
        "loader_family": family, "targets": members,
        "container": {"file": container.name, "size": info["size"]},
        "artifacts": {p.name: {"size": p.stat().st_size, "sha256": sha256_file(p)}
                      for p in sorted(out.iterdir()) if p.is_file()},
        "device_status": "NOT_PROBED",
    }
    (out / "build-info.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2)+"\n", encoding="utf-8")
    (root / "container-spec.json").write_text(json.dumps(spec, ensure_ascii=False, indent=2)+"\n", encoding="utf-8")
    print(f"\n单安装包：{container}（{', '.join(t.profile['firmware_version'] for t in targets)}）")
    return container


def clean_universal_outputs(targets: list[Target], clear_dist_root: bool = False) -> None:
    """Remove stale per-firmware outputs before creating device-level packages."""
    devices = {target.device for target in targets}
    for target in targets:
        for path in (target.out, target.dist):
            if path.exists():
                shutil.rmtree(path)
    for device in devices:
        for path in (BUILD / "universal" / device, DIST / device):
            if path.exists():
                shutil.rmtree(path)
    if clear_dist_root and DIST.is_dir():
        for path in DIST.iterdir():
            if path.name == ".gitkeep" or path.name in devices:
                continue
            if path.is_dir():
                shutil.rmtree(path)
            else:
                path.unlink()


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description="环间课程表统一构建入口")
    choice = parser.add_mutually_exclusive_group()
    choice.add_argument("--target", help="精确固件目标 ID，如 p67-3.101.043")
    choice.add_argument("--device", help="机型，如 p67")
    choice.add_argument("--all", action="store_true", help="构建全部已适配目标")
    parser.add_argument("--universal", action="store_true",
                        help="配合 --device 或 --all，按设备代号合并已适配固件")
    parser.add_argument("--list-targets", action="store_true", help="列出已登记目标")
    parser.add_argument("--clean", action="store_true", help="清理该目标的中间产物与产物")
    args = parser.parse_args(argv)

    if args.universal and not args.device and not args.all:
        parser.error("--universal 必须与 --device 或 --all 一起使用")
    targets = load_targets()
    if args.list_targets:
        widths = max(len(t.target_id) for t in targets)
        for t in targets:
            module = t.module
            print(f"{t.target_id.ljust(widths)}  device={t.device}  "
                  f"fw={t.profile['firmware_version']}  module={module['module_id']} {module['version']}  elf={t.module_filename}")
        return 0

    selected = select(targets, args)
    if args.clean:
        for t in selected:
            for path in (t.out, t.dist):
                if path.exists():
                    shutil.rmtree(path)
                    print(f"清理 {path}")
        if args.universal:
            for device in {target.device for target in selected}:
                for path in (BUILD/"universal"/device, DIST/device):
                    if path.exists():shutil.rmtree(path);print(f"清理 {path}")
        return 0

    if args.universal:
        clean_universal_outputs(selected, clear_dist_root=args.all)
        if args.all:
            for device in sorted({target.device for target in selected}):
                package_universal([target for target in selected if target.device == device])
        else:
            package_universal(selected)
        return 0
    for t in selected:
        build_target(t)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
