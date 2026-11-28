# 新增机型 / 固件

目标 = 机型（`devices/<device>/`）+ 精确固件（`firmwares/<target-id>/`）。业务与页面代码不因新增目标而修改。

## 1. 地址表（换固件的唯一实质工作）

`platform/abi/firmware.h` 是**唯一**的固件地址与结构体偏移来源。新固件需要：

1. 从参考项目取该精确固件的已审计符号（本项目用的是 Chaos 的 `symbol/<fw>/firmware.h`）。
2. 至少两条独立来源交叉核对同一地址（另一条可用其他参考项目的生成绑定）。
3. 复制 `firmware.h` 为对应版本（如 `platform/abi/firmware_<fw>.h`），在 `build.py` 里按目标选择。

必须有的最小集合：

- 应用登记：`app_install` / `app_lookup` / `app_launcher_add`（+ 可选 `app_launcher_del`）
- 设备节点：`register_driver` / `unregister_driver`
- 页面组件：`lvx_page_title_create` / `lvx_page_content_create` / `lvx_list_row_create` /
  `lvx_label_create` / `lvx_label_set_text` / `lvx_object_set_size` / `lvx_object_align` /
  `lv_obj_align_to`

若该固件的页面描述符或应用描述符布局不同（不同 LVGL 代际），必须重新取证并在
`platform/abi/` 下新建结构体定义——**不得**用相邻版本的偏移凑合。

## 2. 新增机型

```text
devices/<device>/
├── device.toml          # device_id / 型号 / board / CPU / 输入方式
├── display.toml         # 分辨率、形状、圆角、字体

presentation/devices/<device>/
├── profile.toml         # 页面尺寸、间距、对齐枚举
└── layout.h             # 与 profile.toml 对应的 C 常量（页面只引用这里）
```

不同屏幕尺寸必须独立一套 `layout.h`；公共组件继续共享。

## 3. 新增固件

```text
firmwares/<target-id>/
├── profile.toml         # target_id / device / firmware_key / 固件哈希 / 模块体积上限
└── capabilities.toml    # 该固件实际支持的能力（拿不到证据的写 false）
```

`firmware_key` 决定安装器资源目录 `_lua/<firmware_key>/` 与 dist 内文件名。
`firmware_sha256` 必须与设备实际固件一致，`build.py` 不校验它，但升级对照时要靠它。

## 4. 构建与确认

```bash
python3 build.py --list-targets
python3 build.py --target <target-id>
python3 verification/check_artifacts.py <target-id>
```

`build.py` 会自动发现新目录。ELF 检查（`ET_REL/EM_ARM`、零未定义符号、`.init_array`、禁用节）
不过就说明目标配置或工具链有问题，不要放宽检查来过构建。

## 5. 设备族差异

安装器钩子在 `loader/watchface/lua/device-<family>.lua`（family = `firmware_key` 去掉末段版本号），
负责：固件属性名（`ro.build.customer_version` 等）、`getprop` 回退、`os.execute` 可用性。
新设备族需要补一个钩子文件。
