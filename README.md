# 环间课程表（Vela 原生模块）

面向 Xiaomi Vela / NuttX 穿戴设备的**独立**原生课程表模块。已提供以下独立固件目标：

| 设备 | 固件 | Target ID |
| --- | --- | --- |
| Xiaomi Smart Band 10 Pro（P67） | 3.101.043 | `p67-3.101.043` |
| Xiaomi Smart Band 11（Q66） | 4.100.188 / 4.100.179 | `q66-4.100.188` / `q66-4.100.179` |
| Xiaomi Smart Band 9（N66） | 3.1.35 | `n66-3.1.35` |
| Xiaomi Smart Band 9 Pro（N67） | 3.1.190 | `n67-3.1.190` |
| Xiaomi Smart Band 10（O66） | 3.1.28 / 3.1.33 | `o66-3.1.28` / `o66-3.1.33` |

1.0.2 移除课程表文件 8191 字节限制，课程表解析缓冲按文件大小动态增长；插件为 0.1.7。
完整选项能同步及写入日程 DB；原生多次提醒和闹钟/倒计时触发尚未接通。
格式及限制见 [提醒设置说明](documentation/sync/reminder-settings.md)。

## 快速开始

```bash
python3 build.py --list-targets                 # 列出已适配目标
python3 build.py --target p67-3.101.043       # 编译 + 打包
python3 build.py --target q66-4.100.179         # Band 11 / .179
python3 build.py --target n66-3.1.35            # Band 9 / 192×490
python3 build.py --target n67-3.1.190           # Band 9 Pro
python3 build.py --target o66-3.1.28            # Band 10 / .28
python3 build.py --target o66-3.1.33            # Band 10 / .33
python3 build.py --device q66 --universal       # Q66 两个固件合成一个安装包
python3 build.py --all
python3 build.py --all --universal              # 每个设备代号一个安装包
python3 build.py --target p67-3.101.043 --clean
python3 verification/check_artifacts.py         # 产物自检
```

依赖：`clang`、`ld.lld`、`llvm-nm`/`llvm-readelf`（macOS：`brew install llvm`）、`luac`（可选，Lua 语法门禁）。

## 产物

```text
dist/p67-3.101.043/
├── timetable-p67-3.101.043.elf # 模块（ELF32 / ET_REL / ARM，零未定义符号）
├── timetable-p67-3.101.043.ko  # 同上，modlib 习惯命名
├── timetable-installer.bin   # 表盘容器（5A A5 34 12），可直接安装
└── build-info.json           # 产物清单与 SHA-256，device_status=NOT_PROBED
```

容器内 3 个资源，统一在 `_lua/xiaomi-band-10-pro-3.101.043/` 下（= 运行期 `SCRIPT_PATH`）：`main.lua`、`timetable-p67-3.101.043.elf`（模块）、`timetable_icon.bin`。
其它目标输出到各自的 `dist/<target-id>/`。N67 安装包包含 6 个资源，额外携带 stage1、stage2 和精确固件加载配置。
O66 包含 5 个资源，复用 MC 分阶段安装器，UI 使用 Q66 的窄屏布局；支持插件同步、原生日程刷新和操作结果通知。详见 [O66 3.1.28 说明](firmwares/o66-3.1.28/README.md) 和 [3.1.33 说明](firmwares/o66-3.1.33/README.md)。

N66 3.1.35 使用独立的 192×490 布局、LVGL v8/RGB565 图标和精确 ABI，复用 staged Loader，包含 5 个资源。详见 [N66 说明](firmwares/n66-3.1.35/README.md)。

## 同机型多固件单安装包

```bash
python3 build.py --device q66 --universal
# 输出：dist/q66/timetable-q66-installer.bin
python3 verification/check_artifacts.py q66
```

该命令编译所选设备的全部已登记固件，分版本文件保留在 `build/`，交付目录只生成一个安装包。
Q66 包含 4.100.179 和 4.100.188 各自的 ELF/bootstrap；Lua 解析模块名中的机型与固件，
显示适配列表，读取运行版本后选择对应资源。版本未知或不支持时不执行注入，既有精确 Build 校验保留。
原 `--device q66` 仍分别生成每个固件的独立包。
`--all --universal` 会按设备代号分组，输出 `dist/n66/`、`dist/n67/`、`dist/o66/`、`dist/p67/`、`dist/q66/`，每个目录包含该设备全部已适配固件的 ELF 和一个通用安装包。
P67 使用 `--device p67`；O66 使用 `--device o66 --universal` 将 3.1.28 / 3.1.33 合成一个包，输出 `dist/o66/timetable-o66-installer.bin`。
N66 和 N67 当前各只有一个固件，单包模式也可使用。
新增多个固件时需要使用同一加载器系列；当前多固件路由支持 Q66 bootstrap、O66 staged 和 P67 insmod 系列。

所有设备模块统一命名为 `timetable-<model>-<firmware>.elf`，包括构建产物、容器资源和设备暂存路径。
例如 `timetable-p67-3.101.043.elf`、`timetable-q66-4.100.179.elf`、
`timetable-q66-4.100.188.elf`、`timetable-n67-3.1.190.elf`、`timetable-o66-3.1.33.elf`。
`.ko` 兼容副本使用相同的机型和版本前缀，设备控制节点和业务数据目录不受命名调整影响。

## 架构

完整框架、配置说明和新项目迁移步骤见 [Vela 原生模块项目框架与复用指南](docs/project-framework.md)。

```text
设备端                                主机构建
────────────────────────────          ─────────────────────────
module/timetable/    入口/设备/登记    build.py              统一入口
features/timetable/  业务与页面        toolchain/packaging/  容器 + 预览 + 图标
presentation/devices 机型 UI 布局      verification/         产物自检
platform/abi/        固件地址与结构体   loader/watchface/     表盘安装器（模板+钩子）
firmwares/<target>   目标身份与预算
devices/<device>     硬件属性
```

- 固件地址和结构体约定集中在 `firmwares/<target-id>/`，业务代码通过统一 ABI 包装访问；`platform/abi/firmware.h` 保留最初 10 Pro 的定义。
- 换固件 = 换 `firmware.h` + 新增 `firmwares/<id>/profile.toml`，业务与页面不动。
- `build/<target-id>/` 中间产物，`dist/<target-id>/` 交付产物，目标之间不混用。
