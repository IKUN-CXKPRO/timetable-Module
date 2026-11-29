#!/usr/bin/env python3
"""Execute the packaged watchface entry, with only LuaLVGL display seams.

Requires lupa. No native loading or installation is performed: the initial
screen must create its controls before the user clicks the install button.
"""
from pathlib import Path
import argparse
import sys

from lupa.lua54 import LuaRuntime

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "toolchain/packaging"))
import watchface_container as container


def check(path: Path, modern_events: bool) -> LuaRuntime:
    info = container.inspect(path)
    entry = next(item for item in info["files"] if item["index"] == info["entry_index"])
    source = container.read_block(path.read_bytes(), entry["offset"])["data"]
    vm = LuaRuntime(unpack_returned_tuples=True)
    vm.globals().MODERN_EVENTS = modern_events
    vm.execute('''
        SCRIPT_PATH = "/res/"
        LABELS = {}
        ROOTS = 0
        local function object(parent, properties)
            local value = {properties = properties}
            if parent == nil then ROOTS = ROOTS + 1 end
            function value:clear_flag() end
            function value:add_flag() end
            function value:set(changes)
                for key, item in pairs(changes) do self.properties[key] = item end
            end
            if MODERN_EVENTS then
                function value:onevent(event, callback) INSTALL_CLICK = callback end
            else
                function value:onClicked(callback) INSTALL_CLICK = callback end
            end
            return value
        end
        package.preload.lvgl = function() return {
            Object = object,
            Label = function(parent, properties)
                table.insert(LABELS, properties.text)
                local value = object(parent, properties)
                if properties.height == 140 then STATUS = value end
                return value
            end,
            HOR_RES = function() return 336 end,
            VER_RES = function() return 480 end,
            Font = function() return 1 end,
            OPA = function(value) return value end,
            FLAG = {SCROLLABLE=1, CLICKABLE=2},
            ALIGN = {CENTER=1}, EVENT = {CLICKED=1}
        } end
        os.execute = function() error("native command before install click") end
        io.open = function() error("file access before install click") end
    ''')
    # Do not load main.lua by filename: reproduce the firmware's resource lookup.
    vm.execute(source.decode("utf-8"))
    labels = list(vm.globals().LABELS.values())
    assert entry["type"] == container.TYPE_LUA and entry["name"].endswith("/main.lua"), entry
    assert vm.globals().ROOTS == 1, "watchface did not create its root"
    assert "环间课程表" in labels and "安装环间课程表" in labels, labels
    assert any("准备安装" in text and "3.1.190" in text for text in labels), labels
    assert vm.eval('type(INSTALL_CLICK)') == "function", "install button is not bound"
    return vm


def check_version(path: Path, version: str | None) -> None:
    vm = check(path, True)
    vm.globals().VERSION_DATA = (version or "").ljust(12, "\0")
    vm.globals().UNREADABLE = version is None
    vm.execute('''
        local files = {}
        local directory = false
        VERSION_READS = 0
        os.execute = function(command)
            if command == "mkdir /data/timetable" then directory = true; return 0 end
            local address, path = command:match("^mw (%x+) 4 > (.+)$")
            assert(address, "unexpected native command: " .. command)
            address = tonumber(address, 16)
            assert(address == 0x0c080810 or address == 0x0c080814,
                "must only read the firmware version")
            assert(directory, "version readback directory missing on clean install")
            VERSION_READS = VERSION_READS + 1
            if UNREADABLE then return 1 end
            local value = string.unpack("<I4", VERSION_DATA, address - 0x0c080810 + 1)
            files[path] = string.format("-> 0x%08x", value)
            return 0
        end
        io.open = function(path, mode)
            -- Stop after the version gate: native loading stays unmodeled here.
            if path == SCRIPT_PATH .. "loader_profile.bin" then
                REACHED_RESOURCES = true
                return nil
            end
            assert(mode == "r" and files[path], "unexpected file access: " .. path)
            return {read=function() return files[path] end, close=function() return true end}
        end
        INSTALL_CLICK()
    ''')
    # set_status mutates the label object, so collect its latest text below.
    status = vm.globals().STATUS.properties.text
    assert vm.globals().VERSION_READS == (1 if version is None else 2)
    if version == "3.1.190":
        assert vm.globals().REACHED_RESOURCES and "安装资源缺失" in status, status
    else:
        assert not vm.globals().REACHED_RESOURCES, status
        assert ("无法读取固件版本" if version is None else "固件版本不匹配") in status, status


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("container", nargs="?", type=Path,
                        default=ROOT / "dist/n67-3.1.190/timetable-installer.bin")
    args = parser.parse_args()
    for modern in (False, True):
        check(args.container, modern)
    for version in ("3.1.190", "3.1.191", "3.1.190X", None):
        check_version(args.container, version)
    print("PASS packaged entry -> Lua root/title/status/install button; both event APIs; no native action before click")
    print("PASS version-only gate: 3.1.190 accepted; other/longer versions and unreadable ROM rejected; clean-install directory exists")
    print("LuaLVGL rendering is a seam; physical display remains untested.")
