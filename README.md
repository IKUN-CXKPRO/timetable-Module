# 环间课程表（Vela 原生模块）

面向 Xiaomi Vela / NuttX 穿戴设备的**独立**原生课程表模块。已提供以下独立固件目标：

| 设备 | 固件 | Target ID |
| --- | --- | --- |
| Xiaomi Smart Band 10 Pro（P67） | 3.101.043 | `10pro-3.101.043` |
| Xiaomi Smart Band 11（Q66） | 4.100.188 / 4.100.179 | `q66-4.100.188` / `q66-4.100.179` |
| Xiaomi Smart Band 9 Pro（N67） | 3.1.190 | `n67-3.1.190` |

「独立」= 不依赖任何第三方 Supervisor / 模块框架：模块自己注册 `/dev/timetable`、自己登记原生应用，由本项目自己的表盘安装器加载。N67 使用从 MC 提取的两阶段 ELF 加载器。

最初 10 Pro 原型的功能（其安装与显示曾经真机验证；不代表新增目标已验证）：

- 桌面「环间课程表」应用 → 首页原生卡片 + HelloWorld + 「测试入口」
- 测试页 → 「新增日程」→ 表单页（名称 / 地点 / 开始 / 结束 / 提醒 / 重复 / 闹钟提醒 / 保存）
- 默认预设：名称 `test`，开始 = 现在 +1 分钟，结束 = 开始 +1 分钟，提醒 = 开始时，闹钟 = 关
- 文本输入：自带拉丁/数字键盘（4×10 键，空格/删除/完成）
- 保存时先写**系统日历库** `/data/app/calendar/calendar.db`（模块内嵌 UnQLite，读-改-写，不碰已有日程），
  同时在本模块 `/data/timetable/schedules.txt` 留一份副本

**未接系统日程库**：系统日程是 todolist 子系统（`/data/app/todolist/todolist.db`，私有二进制），
`db_todolist_write` 的结构体布局尚未取证，取证过程与阻塞点见
`documentation/research/schedule-abi-3.101.043.md`。

## 插件同步（2026-11-29）

主页新增“同步”，显示插件真实握手/心跳状态和课表接收提示。默认未开启接收，
点击“接收课表”后才开放连接，卡片变成“取消接收”；点击取消会停止接收并清理未提交上传。
复用 ChaosConnect，使用独立 `TimetableConnect` 包名，接收期间开放插件权限与开发者模式。
上传 `/data/timetable/courses.json` 并成功提交后刷新课程列表。插件开发详见
[协议、字段与接入流程](documentation/sync/plugin-protocol.md)，附课表示例和固定互通向量。

当前同步适配上表四个固件目标，共用 TimetableConnect 协议及同一手机插件。
q66 的六参数缓冲 RX、88 字节 libuv 定时器与独立地址见 [固件适配说明](firmwares/q66-4.100.188/connect-abi.md)。
.179 独立迁移 ABI、Symbol 和加载器，复用现有 q66 UI；其五参数 RX 和 16 字节通知上下文见
[.179 适配与验证](firmwares/q66-4.100.179/README.md)。
N67 复用 10 Pro 的 336×480 布局、业务页面和时间/日期滚轮，迁移独立的 LVGL v8、Connect、日程与通知 ABI；
加载器参考 MC，详见 [9 Pro / 3.1.190 适配与验证](firmwares/n67-3.1.190/README.md)。
同步功能已通过主机协议测试、ARM传输探针和构建/安装包校验，尚未真机联调。
编译与安装器不再用人为的模块文件大小上限拒绝产物，保留 ELF 与包内资源检查。
10 Pro 升级时安装器先等待旧同步服务退出，再卸载旧模块。
Band 11 和 9 Pro 使用各自的加载器，已有驻留模块时需先重启设备，再安装新版。

## 快速开始

```bash
python3 build.py --list-targets                 # 列出已适配目标
python3 build.py --target 10pro-3.101.043       # 编译 + 打包
python3 build.py --target q66-4.100.179         # Band 11 / .179
python3 build.py --target n67-3.1.190           # Band 9 Pro
python3 build.py --all
python3 build.py --target 10pro-3.101.043 --clean
python3 verification/check_artifacts.py         # 产物自检
```

依赖：`clang`、`ld.lld`、`llvm-nm`/`llvm-readelf`（macOS：`brew install llvm`）、`luac`（可选，Lua 语法门禁）。

## 产物

```text
dist/10pro-3.101.043/
├── timetable.elf             # 模块（ELF32 / ET_REL / ARM，零未定义符号）
├── timetable.ko              # 同上，modlib 习惯命名
├── timetable-installer.bin   # 表盘容器（5A A5 34 12），可直接安装
└── build-info.json           # 产物清单与 SHA-256，device_status=NOT_PROBED
```

容器内 3 个资源，统一在 `_lua/xiaomi-band-10-pro-3.101.043/` 下（= 运行期 `SCRIPT_PATH`）：`main.lua`、`timetable-<fw>.bin`（模块）、`timetable_icon.bin`。
其它目标输出到各自的 `dist/<target-id>/`。N67 安装包包含 6 个资源，额外携带 stage1、stage2 和精确固件加载配置。

## 模块怎么工作

```text
安装表盘（点击「安装环间课程表」按钮）
   │  mkdir /data/timetable → 写 .ko 与图标（逐字节回读）
   │  insmod /data/timetable/timetable.ko timetable
   │  写 "R" 到 /dev/timetable
   ▼
模块 write 回调（同一 UI 线程）
   │  app_lookup 探空 → 选 app_id（0xC9 起）
   │  填页面描述符 116B / 应用描述符 64B
   │  app_install(meta, pages, 1) → app_lookup 验证 → app_launcher_add
   ▼
桌面出现「环间课程表」；点击 → 固件调本模块的 on_create → 建原生卡片
```

安装器界面遵循 Minecraft 安装器规范（居中标题 / 状态区 / 单个主按钮 + 进度协程），
版式与字号照搬，仅换配色（深蓝底 `0x1B2130` + 蓝按钮 `0x2F6BFF`）。
`loader/watchface/lua/installer_ui.lua` 是视图，`templates/installer.lua` 是流程，构建时内联。

关键点：`app_install` 与页面对象创建**必须在 UI 线程**。insmod 在 shell 上下文，所以构造器只做 `register_driver`，真正的登记推迟到 Lua 写设备节点时 —— 这是 Chaos 的同款做法。

## 架构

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

## 已验证 / 未验证

已验证（macOS 主机）：

- 四个目标均可编译、打包：ELF32 ET_REL / EM_ARM，**0 个未定义符号**，`.init_array` 齐全，无 `.got/.tdata/.eh_frame`；实际大小见各目标 `build-info.json`。
- 表盘容器可回读：魔数 `5A A5 34 12`、12 位表盘 ID、预览与机型尺寸相符，包内模块与当前构建逐字节一致。
- 安装器 Lua 通过 `luac -p`；预览块通过 RLE 编解码回环校验。

**本次未做真机验证**：新增 N67 的加载、显示、触摸和无线互通仍需实机确认。精确固件 ARM 探针通过不代表真机测试；`build-info.json` 的 `device_status` 保持 `NOT_PROBED`。

## 已知限制

- **重启后消失**：登记只存在于 RAM，重启需重新运行安装器。自启（写启动脚本）尚未做。
- 图标暂时沿用 Chaos 的 `96x96` 图标（`resources/icons/timetable_icon.bin`）。
- 卸载路径只摘桌面图标；固件没有同步注销接口，注册表记录会留到重启。

## 许可证

AGPL-3.0-only。第三方来源见 `third_party/SOURCES.md`。`Research/` 与 `REFERENCES.MD` 为本地研究资料，不纳入版本管理。

## 模块操作结果通知

上表所有目标均由模块发送原生通知：插件课表完成提交后提示“插件同步成功”，
日程数据写入并刷新后提示“日程数据写入成功”。失败和主动取消也会发送对应通知；已写入但刷新失败会单独说明。
通知复用 Canopus 的原生消息实现，带环间课程表图标并请求系统提醒；详见 [通知组件](features/notification/README.md)。
