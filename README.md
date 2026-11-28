# 课程表（Vela 原生模块）

面向 Xiaomi Vela / NuttX 穿戴设备的原生课程表模块。当前首发目标：**Xiaomi Smart Band 10 Pro / 3.101.043**（`10pro-3.101.043`）。

当前阶段交付的是**最小原型**：模块可在设备上注册一个名为「课程表」的原生应用，打开后显示一张原生卡片与一个 `HelloWorld` 文本组件，可正常返回。课程表业务（导入、同步、日程、通知）尚未开始。

## 快速开始

```bash
python3 build.py --list-targets                 # 列出已适配目标
python3 build.py --target 10pro-3.101.043       # 完整构建
python3 build.py --all                          # 构建全部目标
python3 build.py --target 10pro-3.101.043 --clean
python3 verification/check_artifacts.py         # 产物自检
```

依赖：`clang`、`ld.lld`、`cargo`（Rust 工具链，用来构建零导入校验器）、`llvm-objcopy`（可选，精简用）。

## 产物

```text
dist/10pro-3.101.043/
├── timetable.elf               # 课程表模块（ELF32 / ET_REL / ARM，零导入）
├── timetable.ko                # 同上，按 modlib 习惯命名
├── canopus_supervisor.elf      # 运行环境 Supervisor（模块注册 / 原生应用注册）
├── timetable-installer.bin     # 表盘加载器安装包（5A A5 34 12 容器，可直接安装）
└── build-info.json             # 产物清单与 SHA-256，device_status=NOT_PROBED
```

`timetable-installer.bin` 是真正的表盘容器，不是 zip：主头 `0xA8` + 11 组 `(count, offset)` + 风格名 72B + 定义表 + 根属性 + 预览块 + 资源块，资源统一挂在 `_lua/xiaomi-band-10-pro-3.101.043/` 下，与 `main.lua` 同目录（即运行时的 `SCRIPT_PATH`）。预览块是 LVGL v8 图像描述 + 小米 RLE 压缩（magic `0x5AA521E0`，m=1，1024B 调色板 + w*h 索引）。

容器内资源：`main.lua`、`canopus_supervisor-<target>.bin`、`timetable-<canopus-target>.bin`（模块）、`timetable-<canopus-target>.cmi.bin`（CMI2 回执）、`timetable_icon.bin`、`manager_icon.bin`。

## 架构

```text
设备端                                  主机构建
─────────────────────────               ─────────────────────────
module/timetable      模块入口 / 生命周期   build.py            统一入口
features/timetable    业务与页面            toolchain/          编译、回执、图标、打包
presentation/devices  机型 UI 布局          toolchain/supervisor Supervisor 编译单元
firmwares/<target>    Symbol / ABI / 生成绑定 verification/      产物自检
devices/<device>      硬件属性
loader/watchface      表盘加载器（安装器）
third_party/canopus   复用的 SDK / 运行时 / 构建工具（只读）
```

- 设备端代码**不含固件地址**：所有固件调用都经 `firmwares/<target>/canopus/generated/canopus_veneer.h` 的封装，地址来自目标固件包。
- 目标 = 机型（`devices/`）+ 精确固件（`firmwares/`）。新增固件只需新增一个 `firmwares/<id>/` 目录（`profile.toml` + `canopus/` 目标包），无需改业务代码。
- `build/<target-id>/` 存放中间产物，`dist/<target-id>/` 存放交付产物，不同目标互不混用。

## 安装流程（安装器做的事）

1. 读 `/etc/build.prop` 判定精确固件，只接受包内匹配的固件。
2. 若 `/dev/canopus` 不存在，`insmod` 包内自带的 Supervisor。
3. 注册并发布「Canopus 管理器」入口（先保证有管理入口，再装业务模块）。
4. 把模块与 CMI2 回执写入 `/data/canopus/inbox/`，逐字节回读校验。
5. `CPC2 INSTALL` → `ENABLE` → `RESTORE_AFTER_BOOT` → `NATIVE_STAGE 1/2`，注册「课程表」应用与桌面入口。

## 已验证 / 未验证

已验证（macOS 主机）：

- 模块与 Supervisor 均编译通过，且通过 `canopus verify`：0 个未定义符号、无越界绝对地址、无禁用段。
- Supervisor 128392 / 133120 字节，与参考项目对同一目标的构建体积一致。
- CMI2 回执与 ELF 的长度、SHA-256、模块 ID、目标 ID、固件 SHA-256 全部匹配。
- 表盘容器可回读：魔数、版本字、表盘 ID、预览尺寸、6 个资源名与字节逐项一致。
- 安装器 Lua 通过 `luac -p` 语法检查。
- 预览块 RLE 通过编码→解码回环校验。

**未验证（无真机授权）**：安装、启动、页面渲染、触摸与返回行为全部未经真机确认。`build-info.json` 中 `device_status` 保持 `NOT_PROBED`。

## 许可证

主体以 AGPL-3.0-only 发布（复用了 AGPL 的 Canopus SDK / 运行时 / 构建工具）。第三方来源与许可证见 `third_party/SOURCES.md`。`Research/` 与 `REFERENCES.MD` 为本地研究资料，不纳入版本管理。
