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


def check(path: Path, modern_events: bool) -> None:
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
                return object(parent, properties)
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


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("container", nargs="?", type=Path,
                        default=ROOT / "dist/n67-3.1.190/timetable-installer.bin")
    args = parser.parse_args()
    for modern in (False, True):
        check(args.container, modern)
    print("PASS packaged entry -> Lua root/title/status/install button; both event APIs; no native action before click")
    print("LuaLVGL rendering is a seam; physical display remains untested.")
