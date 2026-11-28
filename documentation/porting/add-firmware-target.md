# 新增机型 / 固件

目标 = 机型（`devices/<device>/`）+ 精确固件（`firmwares/<target-id>/`）。业务代码与构建脚本不因新增目标而修改。

## 1. 新增机型

```text
devices/<device>/
├── device.toml          # device_id / 型号 / board / CPU / 输入方式
├── display.toml         # 分辨率、形状、圆角、字体

presentation/devices/<device>/
├── profile.toml         # 页面尺寸、间距、对齐枚举
└── layout.h             # 与 profile.toml 对应的 C 常量（页面只引用这里）
```

`layout.h` 是手写常量而非代码生成：C 侧只需要语义名字，坐标变更一处即可。

## 2. 新增固件

```text
firmwares/<target-id>/
├── profile.toml         # target_id / device / canopus_target_id / 固件哈希 / Supervisor 预算 / 构建清单
├── capabilities.toml    # 该固件实际支持的能力
├── canopus/             # 目标包，原样取自参考项目，不手改
│   ├── target.toml
│   ├── generated/       # canopus_veneer.h（固件封装）、canopus_target_config.h
│   ├── symbols/         # 已审计符号（地址白名单来源）
│   ├── types/           # 结构体布局
│   └── evidence/        # Supervisor 构建所需的精确地址证据
└── linker/module.ld     # 模块链接脚本
```

要求：

- `firmware_sha256` 必须与设备实际固件一致，它会同时写入 CMI2 回执并被安装器校验。
- Symbol 与生成绑定必须来自**同一精确固件**，禁止用相邻版本的地址凑合。
- Supervisor 若为新家族（如 LVGL v8），需要另配 `toolchain/supervisor/sources.txt` 与
  `profile.toml` 的 `supervisor.defines`，并使用该家族的后端源文件。

## 3. 构建与确认

```bash
python3 build.py --list-targets
python3 build.py --target <target-id>
python3 verification/check_artifacts.py <target-id>
```

`build.py` 会自动发现新目录，把目标包挂到 `build/canopus-root/targets/` 下，并用
`canopus verify` 做零导入与地址策略校验。校验失败必须视为目标数据有问题，不要放宽校验来通过。

## 4. 设备族差异

安装器按设备族取钩子：`loader/watchface/lua/device-<family>.lua`（family 为
`canopus_target_id` 去掉末段版本号）。钩子负责：控制端点、回复长度、固件属性名、
`getprop` 回退、inbox 准备、失败诊断。新增设备族需要补一个钩子文件。
