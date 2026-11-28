# 第三方组件来源

本项目的设备端框架、原生 UI 封装、固件 Symbol / ABI 数据与打包工具，均直接复用
`REFERENCES.MD` 登记的参考项目。此处按组件记录来源，不逐个函数登记。

## Canopus（`third_party/canopus/`）

- 来源：AstralSightStudios/Canopus（本地副本 `Research/Canopus`）
- 许可证：AGPL-3.0-only（`third_party/canopus/LICENSE`），原文见 `LICENSES/`。
- 复用的部分：
  - `sdk/c`、`sdk/rust/c_shim` — 模块 ABI 头文件、入口宏、零导入所需 mem 辅助
  - `runtime/`、`manager/`、`third_party/sha256` — Supervisor 控制面、服务表、模块注册、原生应用注册、UI 分发
  - `cli/`、`tools/`（canopus-core / elf-verifier / package-builder / re-orchestrator / fw-match）— `canopus` 校验器与打包工具链
  - `scripts/` — 目标配置头生成、Supervisor 段布局与构建脚本
  - `templates/` — 模块工程模板（当前未使用，保留以便新增模块）
- 复用的数据（已拷入 `firmwares/10pro-3.101.043/canopus/`）：
  - `target.toml`、`generated/canopus_veneer.h`、`generated/canopus_target_config.h`
  - `symbols/`（441 个已审计符号）、`types/`（结构体布局）
  - `evidence/l2-sram-probe.json`、`evidence/boot-persistence.json` — Supervisor 构建所需的精确地址证据
- 改动：无。`third_party/canopus` 保持原样，构建过程只读；目标包以只读挂载方式进入
  `build/canopus-root/`。

## Chaos-Module（`toolchain/packaging/` 内的 Python 派生实现）

- 来源：Chaos-Module（本地副本 `Research/Chaos-Module`）
- 许可证：AGPL-3.0-only
- 复用的部分（**源码级派生，已按本项目调整**）：
  - `tools/p67_pack.py` → `toolchain/packaging/watchface_container.py`
    （表盘容器打包/解析；改动：版本号改为显式传入、新增 `verify()` 回读校验、
    去掉对 supervisor/Cargo.toml 的依赖）
  - `tools/gen_preview.py` 的格式还原结论 → `toolchain/packaging/make_preview.py`
    （预览块 + 小米 RLE 压缩；重写：不依赖 PIL、不绘制文字，纯像素生成并做编解码回环校验）
- 未复制：Chaos 的安装器 Lua、supervisor、Rust UI 与业务代码。

## 参考项目中未直接纳入本仓库的资料

- `Research/Firmware/10p-p67/3.101.043/` — 固件镜像，仅用于核对 `firmware_sha256`，不提交。

## 许可义务提醒

`Runtime/Manager` 与 SDK 属 AGPL 组件。把它们放进 `third_party/` 并不免除 AGPL 义务：
对外分发本项目的二进制或安装包时，必须同时满足 AGPL-3.0 的源码提供要求。
