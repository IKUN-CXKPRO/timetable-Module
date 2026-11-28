#!/usr/bin/env python3
"""课程表统一构建入口。

    python3 build.py --list-targets
    python3 build.py --target 10pro-3.101.043
    python3 build.py --device 10pro
    python3 build.py --all
    python3 build.py --target 10pro-3.101.043 --clean
    python3 build.py --target 10pro-3.101.043 --skip-supervisor   # 只改模块时省时间

一次构建完成：选择目标 -> 编译 Supervisor -> 编译课程表模块 -> 零导入校验 ->
生成 CMI2 回执 -> 生成应用图标 -> 渲染安装表盘 -> 打包 -> 输出 dist/<target-id>/。

设备端代码与主机构建工具分离；构建过程只读 third_party/canopus，所有中间产物落在
build/<target-id>/ 下。
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
import tomllib
import zipfile
from dataclasses import dataclass, field
from pathlib import Path

ROOT = Path(__file__).resolve().parent
VENDOR = ROOT / "third_party" / "canopus"
BUILD = ROOT / "build"
DIST = ROOT / "dist"
CARGO_TARGET = BUILD / "tools" / "cargo"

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

SUPERVISOR_EXTRA = [
    "-fno-jump-tables",
    "-fdata-sections",
    "-fno-function-sections",
    "-Os",
    "-Wall",
    "-Wextra",
    "-Werror",
]

MODULE_EXTRA = [
    "-fdata-sections",
    "-ffunction-sections",
    "-Os",
    "-Wall",
    "-Wextra",
]


# --------------------------------------------------------------------------- 基础

def run(cmd: list[str], what: str, cwd: Path | None = None, env: dict | None = None) -> None:
    printable = " ".join(str(c) for c in cmd)
    print(f"  $ {printable}")
    result = subprocess.run(cmd, cwd=str(cwd) if cwd else None, env=env)
    if result.returncode != 0:
        raise SystemExit(f"失败：{what}（退出码 {result.returncode}）")


def find_tool(names: list[str]) -> str | None:
    for name in names:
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
    canopus_id: str
    directory: Path
    profile: dict
    module: dict = field(default_factory=dict)

    @property
    def pack(self) -> Path:
        return self.directory / "canopus"

    @property
    def out(self) -> Path:
        return BUILD / self.target_id

    @property
    def dist(self) -> Path:
        return DIST / self.target_id

    @property
    def supervisor(self) -> dict:
        return self.profile.get("supervisor", {})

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
        directory = profile_path.parent
        pack = directory / "canopus" / "target.toml"
        if not pack.is_file():
            raise SystemExit(f"{directory.name}: 缺少 canopus/target.toml")
        targets.append(Target(
            target_id=profile["target_id"],
            device=profile["device"],
            canopus_id=profile["canopus_target_id"],
            directory=directory,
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


# --------------------------------------------------------------------------- 工具链

def canopus_cli() -> Path:
    exe = CARGO_TARGET / "debug" / "canopus"
    manifest = VENDOR / "Cargo.toml"
    newest = max(p.stat().st_mtime for p in (VENDOR / "cli").rglob("*.rs"))
    for crate in ("canopus-core", "elf-verifier", "package-builder", "re-orchestrator"):
        newest = max(newest, max(p.stat().st_mtime for p in (VENDOR / "tools" / crate).rglob("*.rs")))
    if exe.is_file() and exe.stat().st_mtime >= newest:
        return exe
    cargo = find_tool(["cargo"])
    if not cargo:
        raise SystemExit("找不到 cargo：需要 Rust 工具链来构建 canopus 校验器（rustup 安装）")
    print("[tools] 构建 canopus CLI（零导入/地址策略校验器）")
    env = dict(os.environ)
    env["CARGO_TARGET_DIR"] = str(CARGO_TARGET)
    run([cargo, "build", "-p", "canopus-cli", "--offline", "--manifest-path", str(manifest)],
        "构建 canopus CLI", env=env)
    exe = CARGO_TARGET / "debug" / "canopus"
    if not exe.is_file():
        raise SystemExit("canopus CLI 未生成")
    return exe


def stage_canopus_root() -> Path:
    """把复用源码与目标固件包组装成 canopus 工具识别的根目录（只读源，产物在 build/）。"""
    root = BUILD / "canopus-root"
    if root.exists():
        shutil.rmtree(root)
    root.mkdir(parents=True)
    for name in ("sdk", "runtime", "manager", "third_party"):
        (root / name).symlink_to(VENDOR / name)
    shutil.copytree(VENDOR / "scripts", root / "scripts")
    (root / "targets").mkdir()
    return root


# --------------------------------------------------------------------------- Supervisor

def build_supervisor(target: Target, canopus_root: Path, cli: Path) -> Path:
    supervisor = target.supervisor
    out = target.out / "supervisor"
    generated = out / "generated"
    objects = out / "obj"
    for path in (generated, objects):
        if path.exists():
            shutil.rmtree(path)
        path.mkdir(parents=True)

    print("[1/6] 生成目标配置头")
    run([sys.executable, str(canopus_root / "scripts" / "generate_l2_probe_config.py"),
         target.canopus_id, str(generated / "canopus_l2_probe_config.h")], "生成 L2 配置")
    run([sys.executable, str(canopus_root / "scripts" / "generate_boot_config.py"),
         target.canopus_id, str(generated / "canopus_boot_config.h")], "生成 boot 配置")

    sources: list[tuple[str, list[str]]] = []
    for line in (ROOT / supervisor.get("sources", "toolchain/supervisor/sources.txt")).read_text().splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        relative, _, extra = line.partition("|")
        sources.append((relative.strip(), extra.split()))
    if not sources:
        raise SystemExit("supervisor sources 清单为空")

    clang = find_tool(["clang"])
    if not clang:
        raise SystemExit("找不到 clang")

    include_dirs = [
        generated,
        canopus_root / "sdk" / "c",
        canopus_root / "runtime" / "lifecycle",
        canopus_root / "runtime" / "resources",
        canopus_root / "runtime" / "diagnostics",
        canopus_root / "runtime" / "control",
        canopus_root / "runtime" / "module",
        canopus_root / "runtime" / "loader",
        canopus_root / "manager" / "service",
        canopus_root / "manager" / "protocol",
        canopus_root / "manager" / "client",
        canopus_root / "manager" / "ui",
        canopus_root / "manager" / "package",
        canopus_root / "manager" / "target",
        canopus_root / "manager" / "native-app",
        canopus_root / "third_party" / "sha256",
        target.pack / "generated",
    ]
    flags = list(ARM_FLAGS) + SUPERVISOR_EXTRA + list(supervisor.get("defines", []))
    flags.append("-DCANOPUS_SUP_UI_HOST_POLL")

    print(f"[2/6] 编译 Supervisor（{len(sources)} 个编译单元）")
    objs: list[Path] = []
    for relative, extra in sources:
        source = VENDOR / relative
        if not source.is_file():
            raise SystemExit(f"supervisor 源文件缺失：{relative}")
        obj = objects / (Path(relative).stem + ".o")
        run([clang, *flags, *extra, *[f"-I{d}" for d in include_dirs], "-c", str(source), "-o", str(obj)],
            f"编译 {relative}")
        objs.append(obj)

    print("[3/6] 重定位链接 + 精简")
    ld = find_tool(["ld.lld"])
    if not ld:
        raise SystemExit("找不到 ld.lld")
    elf = out / "canopus_supervisor.elf"
    run([ld, "-r", "-T", str(canopus_root / "scripts" / "canopus_supervisor_sections.ld"),
         "-o", str(elf), *[str(o) for o in objs]], "链接 Supervisor")

    objcopy = find_tool([
        "llvm-objcopy",
        "/opt/homebrew/opt/llvm/bin/llvm-objcopy",
        "/usr/local/opt/llvm/bin/llvm-objcopy",
        "arm-none-eabi-objcopy",
        "rust-objcopy",
    ])
    if objcopy:
        stripped = out / "canopus_supervisor.stripped.elf"
        env = dict(os.environ)
        sysroot = subprocess.run(["rustc", "--print", "sysroot"], capture_output=True, text=True)
        if sysroot.returncode == 0:
            lib = str(Path(sysroot.stdout.strip()) / "lib")
            env["DYLD_FALLBACK_LIBRARY_PATH"] = lib
            env["LD_LIBRARY_PATH"] = lib
        run([objcopy, "--strip-debug", "--strip-unneeded",
             "--remove-section=.ARM.exidx", "--remove-section=.rel.ARM.exidx",
             str(elf), str(stripped)], "精简 Supervisor", env=env)
        stripped.replace(elf)
    else:
        print("  ! 未找到 objcopy：跳过精简，可能超出体积预算")

    size = elf.stat().st_size
    budget = int(supervisor.get("max_size", 0) or 0)
    resident = supervisor.get("max_resident")
    print(f"      supervisor: {size} / {budget or '?'} bytes")
    if budget and size > budget:
        raise SystemExit(f"Supervisor 超出体积预算：{size} > {budget}")

    print("[4/6] 零导入 / 地址策略校验（Supervisor）")
    verify = [str(cli), "verify", str(elf), "--target", target.canopus_id,
              "--targets-dir", str(canopus_root / "targets")]
    if resident:
        verify += ["--max-resident", str(resident)]
    run(verify, "校验 Supervisor ELF")
    return elf


# --------------------------------------------------------------------------- 模块

def build_module(target: Target, canopus_root: Path, cli: Path) -> Path:
    module = target.module
    module_dir: Path = module["_dir"]
    out = target.out / "module"
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)

    clang = find_tool(["clang"])
    if not clang:
        raise SystemExit("找不到 clang")
    ld = find_tool(["ld.lld"])
    if not ld:
        raise SystemExit("找不到 ld.lld")

    sources = [module_dir / s for s in module.get("sources", [])]
    sources += [ROOT / s for s in module.get("extra_sources", [])]
    include_dirs = [canopus_root / "sdk" / "c", target.pack / "generated"]
    for entry in module.get("include_dirs", []):
        local = module_dir / entry
        include_dirs.append(local if local.is_dir() else ROOT / entry)

    flags = list(ARM_FLAGS) + MODULE_EXTRA + [f"-D{d}" for d in module.get("defines", [])]
    flags.append("-DCANOPUS_TARGET=1")

    print(f"[5/6] 编译课程表模块（{len(sources)} 个编译单元）")
    objects: list[Path] = []
    for index, source in enumerate([*sources, canopus_root / "sdk" / "c" / "canopus_aeabi_mem.c"]):
        if not source.is_file():
            raise SystemExit(f"模块源文件缺失：{source}")
        obj = out / f"{index}-{source.stem}.o"
        run([clang, *flags, *[f"-I{d}" for d in include_dirs], "-c", str(source), "-o", str(obj)],
            f"编译 {source.name}")
        objects.append(obj)

    elf = target.out / f"{module['module_id']}.elf"
    run([ld, "-r", "-o", str(elf), *[str(o) for o in objects]], "链接课程表模块")
    print(f"      module: {elf.stat().st_size} bytes")

    print("[6/6] 零导入 / 地址策略校验（课程表模块）")
    run([str(cli), "verify", str(elf), "--target", target.canopus_id,
         "--targets-dir", str(canopus_root / "targets")], "校验课程表模块 ELF")
    return elf


# --------------------------------------------------------------------------- 打包

def build_receipt(target: Target, module_elf: Path) -> bytes:
    """CMI2 无签名安装回执（176 字节），布局与 Supervisor 的校验一致。"""
    module = target.module
    lifecycle_codes = {
        "removable": 0,
        "resident-after-activation": 1,
        "always-resident": 2,
        "patch-reboot-required": 3,
    }
    lifecycle = lifecycle_codes[module.get("lifecycle", "removable")]
    artifact = module_elf.read_bytes()
    firmware = bytes.fromhex(target.profile["firmware_sha256"])
    if len(firmware) != 32:
        raise SystemExit("profile.toml 的 firmware_sha256 不是 64 位十六进制")

    def fixed(value: str, size: int) -> bytes:
        raw = value.encode()
        if not 0 < len(raw) < size:
            raise SystemExit(f"字段过长：{value}")
        return raw + b"\0" * (size - len(raw))

    out = bytearray()
    for word in (0x32494D43, 2, 176, 0, lifecycle, int(module["version_code"]), len(artifact), 0):
        out += struct.pack("<I", word)
    out += fixed(module["module_id"], 32)
    out += fixed(target.canopus_id, 48)
    out += firmware
    out += hashlib.sha256(artifact).digest()
    assert len(out) == 176, len(out)
    return bytes(out)


def render_installer(target: Target, icon_path: Path, supervisor: Path) -> bytes:
    module = target.module
    device_hook = ROOT / "loader" / "watchface" / "lua" / f"device-{target.canopus_id.rsplit('-', 1)[0]}.lua"
    if not device_hook.is_file():
        raise SystemExit(f"缺少设备族钩子：{device_hook.name}")
    template = (ROOT / "loader" / "watchface" / "templates" / "installer.lua").read_text(encoding="utf-8")
    progress = (ROOT / "loader" / "watchface" / "lua" / "progress.lua").read_text(encoding="utf-8")

    config = {
        "token": module["module_id"],
        "title": f"{module['display_name']} 安装器",
        "stem": module["module_id"],
        "max_size": int(target.profile.get("loader", {}).get("max_module_size", 262144)),
        "manager_icon": "manager_icon.bin",
        "targets": {
            target.profile["firmware_version"]: {
                "id": target.canopus_id,
                "firmware": target.profile["firmware_sha256"],
                "build": target.profile.get("firmware_build"),
                "supervisor": f"canopus_supervisor-{target.target_id}.bin",
                "icon": f"{module['module_id']}_icon.bin",
            }
        },
    }
    source = template
    replacements = {
        "-- @CONFIG@": "local CONFIG = " + lua_value(config),
        "-- @PROGRESS@": "local progress = (function()\n" + progress + "\nend)()",
        "-- @DEVICE@": device_hook.read_text(encoding="utf-8").rstrip("\n"),
    }
    for marker, replacement in replacements.items():
        if source.count(marker) != 1:
            raise SystemExit(f"安装器模板标记异常：{marker}")
        source = source.replace(marker, replacement)
    header = ("-- 由 build.py 生成，请勿手改。target="
              f"{target.target_id} module={module['module_id']} {module['version']}\n")
    del icon_path, supervisor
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
    return str(value)


def package_target(target: Target, module_elf: Path, supervisor: Path, icon: Path, receipt: bytes) -> None:
    module = target.module
    stem = module["module_id"]
    installer = target.out / "installer"
    if installer.exists():
        shutil.rmtree(installer)
    lua_dir = installer / "_lua" / target.canopus_id
    lua_dir.mkdir(parents=True)

    # 容器内资源与 main.lua 同目录：运行时的 SCRIPT_PATH 就是这个 _lua/<target>/ 目录。
    resources = {
        "main.lua": render_installer(target, icon, supervisor),
        f"canopus_supervisor-{target.target_id}.bin": supervisor.read_bytes(),
        f"{stem}-{target.canopus_id}.bin": module_elf.read_bytes(),
        f"{stem}-{target.canopus_id}.cmi.bin": receipt,
        f"{stem}_icon.bin": icon.read_bytes(),
        "manager_icon.bin": (ROOT / "loader" / "watchface" / "assets" / "manager_icon.bin").read_bytes(),
    }
    for name, data in resources.items():
        (lua_dir / name).write_bytes(data)

    # 生成物先过 Lua 语法检查，避免容器打好了才在设备上文本解析失败。
    luac = find_tool(["luac", "/opt/homebrew/bin/luac"])
    if luac:
        run([luac, "-p", str(lua_dir / "main.lua")], "校验安装器 Lua 语法")
    else:
        print("  ! 未找到 luac：跳过安装器 Lua 语法检查")

    print("      生成表盘预览块")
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
        "entry_index": 0,
        "files": [
            {"name": f"_lua/{target.canopus_id}/{name}", "path": str(lua_dir / name)}
            for name in resources
        ],
    }
    spec_path = target.out / "container-spec.json"
    spec_path.write_text(json.dumps(spec, ensure_ascii=False, indent=2), encoding="utf-8")

    target.dist.mkdir(parents=True, exist_ok=True)
    for stale in target.dist.iterdir():
        if stale.is_file():
            stale.unlink()
    container = target.dist / f"{stem}-installer.bin"
    info = container_module.build(spec, container)
    problems = container_module.verify(container, spec)
    if problems:
        raise SystemExit("表盘容器回读校验失败：" + "；".join(problems))
    print(f"      容器：{container.name} v{module['version']} id={module['watchface_id']} "
          f"({info['size']} bytes, {len(resources)} 个资源)")

    (target.dist / f"{stem}.elf").write_bytes(module_elf.read_bytes())
    (target.dist / f"{stem}.ko").write_bytes(module_elf.read_bytes())
    (target.dist / "canopus_supervisor.elf").write_bytes(supervisor.read_bytes())

    manifest = {
        "target_id": target.target_id,
        "device": target.device,
        "canopus_target": target.canopus_id,
        "firmware_version": target.profile["firmware_version"],
        "firmware_sha256": target.profile["firmware_sha256"],
        "module_id": stem,
        "module_version": module["version"],
        "version_code": module["version_code"],
        "watchface_id": module["watchface_id"],
        "container": {"file": container.name, "size": info["size"],
                      "version_word": container_module.version_word(module["version"])},
        "artifacts": {
            path.name: {"size": path.stat().st_size, "sha256": sha256_file(path)}
            for path in sorted(target.dist.iterdir()) if path.is_file()
        },
        "installer_resources": {
            f"_lua/{target.canopus_id}/{name}": {
                "size": len(data), "sha256": hashlib.sha256(data).hexdigest()}
            for name, data in resources.items()
        },
        "device_status": "NOT_PROBED",
    }
    (target.dist / "build-info.json").write_text(
        json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


# --------------------------------------------------------------------------- 主流程

def build_target(target: Target, cli: Path, canopus_root: Path, skip_supervisor: bool) -> None:
    print(f"\n=== {target.target_id}（{target.device} / {target.canopus_id}）===")
    target.out.mkdir(parents=True, exist_ok=True)

    supervisor_path = target.out / "supervisor" / "canopus_supervisor.elf"
    if skip_supervisor and supervisor_path.is_file():
        print("[1-4/6] 复用已有 Supervisor")
        supervisor = supervisor_path
    else:
        supervisor = build_supervisor(target, canopus_root, cli)

    module_elf = build_module(target, canopus_root, cli)
    receipt = build_receipt(target, module_elf)
    (target.out / "receipt.bin").write_bytes(receipt)

    icon = target.out / f"{target.module['module_id']}_icon.bin"
    run([sys.executable, str(ROOT / "toolchain" / "packaging" / "make_icon.py"), str(icon)],
        "生成应用图标")

    package_target(target, module_elf, supervisor, icon, receipt)
    print(f"完成：{target.dist}")


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description="课程表统一构建入口")
    parser.add_argument("--target", help="精确固件目标 ID，如 10pro-3.101.043")
    parser.add_argument("--device", help="机型，如 10pro")
    parser.add_argument("--all", action="store_true", help="构建全部已适配目标")
    parser.add_argument("--list-targets", action="store_true", help="列出已登记目标")
    parser.add_argument("--clean", action="store_true", help="清理该目标的中间产物与产物")
    parser.add_argument("--skip-supervisor", action="store_true", help="复用已构建的 Supervisor")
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

    cli = canopus_cli()
    canopus_root = stage_canopus_root()
    for t in selected:
        # canopus 只把真实目录当作目标包，所以按目标 ID 建目录、逐个挂载内容。
        pack_link = canopus_root / "targets" / t.canopus_id
        pack_link.mkdir()
        for child in t.pack.iterdir():
            (pack_link / child.name).symlink_to(child)
        build_target(t, cli, canopus_root, args.skip_supervisor)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
