# Vela 原生模块项目框架与复用指南

本文将「环间课程表」现有框架整理为一份可独立阅读的新项目参考。覆盖目录、配置、编译、表盘加载、原生应用、页面、存储、手机通信、系统日程、通知、多固件打包及迁移步骤。

基线：模块版本 `1.0.1`，设备标识统一使用 `p67`、`q66`、`n66`、`n67`、`o66`。以下描述以当前源码为准；配置示例中的新项目名和版本仅作示例。

## 1. 框架定位与实现边界

采用一套业务源码，按设备、精确固件和 UI 布局组合编译。设备端模块独立运行，由本项目表盘安装器加载，直接调用固件接口，不要求 Chaos、Canopus 或 Minecraft 常驻。

| 部分 | 当前实现 |
| --- | --- |
| 原生模块与页面 | C；通过固件原生 LVGL/LVX 接口实现 |
| 原生加载核心 | C，包含 ARM 重定位、内存与缓存处理 |
| 安装界面与固件路由 | Lua |
| 主机构建、打包和验证 | Python，编译器为 Clang，链接器为 LLD |
| ELF 格式 | ELF32、little-endian、ARM、`ET_REL` |
| 当前编译 ABI | Cortex-M33、Thumb、soft-float、freestanding |
| 数据库引擎 | 内嵌 UnQLite，配套精简 libc 与固件文件接口移植层 |

早期规划提到 Rust，但当前构建不使用 Cargo，也没有完整 Rust 运行时。`core/`、`platform/interfaces/`、`presentation/engine/` 等部分目录是预留目录，不能当作已经实现的通用框架依赖。

可直接复用的是构建、加载器、原生应用注册、UI 包装、通信事务和已适配固件后端。课程数据模型、系统日程写入策略和页面内容属于业务，需要按新项目取舍。

## 2. 总体关系

```mermaid
flowchart TD
    M["module/*/module.toml：模块身份与源码"] --> B[build.py]
    D["devices：设备与显示属性"] --> B
    F["firmwares：精确固件与加载配置"] --> B
    P["presentation/devices：布局"] --> B
    S["C 源码与目标后端"] --> B
    B --> E["ARM ET_REL 模块"]
    E --> W["Lua 安装器 + 资源 + 表盘容器"]
    W --> L["设备端加载模块，执行构造器"]
    L --> N["注册 /dev/timetable"]
    N --> R["Lua 在 UI 线程写 R"]
    R --> A["注册原生应用与页面，添加桌面图标"]
```

必须分开处理三个概念：

- **Device**：硬件、屏幕、输入及模块机型名称，例如 `p67`。
- **Firmware Target**：精确固件身份、函数地址、结构体和加载参数，例如 `p67-3.101.043`。
- **Presentation**：布局与组件尺寸，可由同屏幕设备共享，例如 N67 使用 P67 布局。

同分辨率可以共享布局；共享布局不表示可以共享固件地址或结构体偏移。

## 3. 实际目录与职责

```text
project/
├── AGENTS.MD                         开发、复用和提交规范
├── REFERENCES.MD                     本地研究资料索引，默认不入库
├── README.md                         用户构建入口与目标列表
├── LICENSE                          项目许可证；第三方源码保留各自声明
├── build.py                          统一构建与单包路由入口
├── module/timetable/
│   ├── module.toml                   模块清单
│   ├── include/timetable.h           名称、包名、数据路径、节点与控制协议
│   └── src/
│       ├── entry.c                   构造器、析构器、设备节点注册
│       ├── device.c                  fops、状态读取、命令分派
│       └── app.c                     应用、页面描述符与桌面入口
├── features/
│   ├── timetable/src/ui/             课程表页面与共享 UI 工具
│   │   ├── home/                     首页、课程详情
│   │   ├── settings/                 设置及提醒选项
│   │   ├── about/                    版本与固件信息
│   │   ├── keyboard/                 文本输入、拼音数据
│   │   └── test/                     日程列表、表单与子页，包含实际业务
│   ├── phone_sync/
│   │   ├── sync.c / sync.h           接收开关、状态与提交事件
│   │   ├── protocol/                 CCN1、protobuf 与文件事务
│   │   └── ui/                       同步页面
│   └── notification/                操作结果队列及原生通知构造
├── services/storage/
│   ├── course_table.*                JSON、教学周、课程及日程转换
│   ├── course_settings.h             提醒时间、闹钟、倒计时选项
│   ├── calendar_store.*              系统日程 UnQLite/PB 读写
│   └── schedule_store.*              本地日程文本与本地时间包装
├── platform/
│   ├── abi/
│   │   ├── firmware.h               当前 P67 基础地址与 ABI
│   │   ├── aeabi_mem.c / softfp.c    freestanding 运行支持
│   │   ├── unqlite_port.c            数据库文件、堆、时间等移植层
│   │   └── mini_inc/                第三方源码所需精简 libc 头
│   └── backends/
│       ├── chaos_connect/           原生蓝牙载波、owner 队列、VFS
│       ├── q66/                     Q66 日程缓存刷新
│       ├── n67/                     N67 UI ABI 和日程缓存刷新
│       └── o66/                     O66 UI ABI 和日程缓存刷新
├── devices/<model>/                  device.toml / display.toml
├── firmwares/<model>-<firmware>/     profile.toml、ABI 头、symbols 与说明
├── presentation/devices/
│   ├── p67/                         宽屏 profile.toml / layout.h
│   └── q66/                         窄屏 profile.toml / layout.h
├── loader/watchface/
│   ├── lua/                         通用安装 UI、进度、模块目录与设备钩子
│   ├── templates/                   各加载器系列的安装器模板
│   ├── bootstrap/                   Q66/O66 复用的 ELF bootstrap
│   ├── n67/                         N67 stage1/stage2 与 ELF 核心
│   └── o66/                         O66 stage1
├── toolchain/
│   ├── packaging/                   容器、预览、图标、N67 加载资源
│   └── re/                          固件/数据库研究辅助工具，非普通构建依赖
├── resources/icons/                 应用图标源资源
├── third_party/                     UnQLite 与组件来源说明
├── verification/                    产物、主机回归和精确固件 ARM 探针
├── docs/                            框架及系统日程说明
├── documentation/                   同步协议、迁移和研究记录
├── Research/                        原始参考项目与固件，默认只读、不入库
├── build/<target-id>/               隔离的编译与打包中间文件
└── dist/<target-id>/                单固件交付；设备单包放 dist/<model>/
```

新项目先保留实际使用的目录即可。当前没有独立的通用 dispatcher、自动 FFI 生成器或统一日志服务；业务代码仍通过头文件和固件包装直接协作。

## 4. 四类配置及其生效方式

### 4.1 模块清单 `module/<app>/module.toml`

`load_module()` 扫描 `module/*/module.toml`，目前要求只有一份清单。框架支持一个应用跨多个目标，不是同时编译多个应用的 workspace。

| 字段 | 用途 |
| --- | --- |
| `module_id`、`display_name` | 模块文件前缀、安装器身份与显示名称来源 |
| `version`、`version_code` | 清单版本；`version` 注入 C 宏与安装包版本，`version_code` 当前未参与构建判断 |
| `language` | 当前记为 `c`，不是自动切换编译器的开关 |
| `watchface_id`、`watchface_name` | 表盘容器身份，应用之间应使用独立 ID |
| `icon` | 图标源文件 |
| `sources` | 相对模块目录的源码路径 |
| `extra_sources`、`include_dirs` | 额外源码与头文件目录，通常相对仓库根目录 |
| `vendor_sources` | 以文件名匹配，加入精简 libc 头并关闭该第三方单元告警 |
| `defines` | 模块编译宏 |
| `link_anchors` | UnQLite 裁剪时保留的 KV 接口锚点 |

清单不是唯一身份来源。`TT_APP_NAME`、`TT_PKG_NAME`、通知来源、通信包名和部分 Lua 路径还在源码中，新项目必须同时替换。

### 4.2 设备 `devices/<model>/`

`device.toml` 记录 `device_id`、`module_model`、`device_model`、board、CPU 和 UI profile 等信息。`module_model` 决定 ELF 名中的机型，未配置时回退到目标的 `device`。

`display.toml` 记录屏幕尺寸及显示属性。打包器实际读取宽高生成表盘预览；不是所有描述字段都会自动生成代码。

当前设备组合：

| 设备 | 精确固件目标 | 屏幕 | 页面布局 | 加载器系列 |
| --- | --- | --- | --- | --- |
| P67 / 手环 10 Pro | `p67-3.101.043` | 336×480 | `p67` | `insmod`（默认） |
| Q66 / 手环 11 | `q66-4.100.179`、`q66-4.100.188` | 212×520 | `q66` | `band11-bootstrap` |
| N66 / 手环 9 | `n66-3.1.35` | 192×490 | `n66` | `o66-staged` |
| N67 / 手环 9 Pro | `n67-3.1.190` | 336×480 | `p67` | `n67-staged` |
| O66 / 手环 10 | `o66-3.1.28`、`o66-3.1.33` | 212×520 | `q66` | `o66-staged` |

### 4.3 固件 `firmwares/<target-id>/profile.toml`

目标由 `load_targets()` 自动扫描 `firmwares/*/profile.toml` 发现。常用字段：

```toml
schema = 1
target_id = "p67-3.101.043"
device = "p67"
firmware_key = "xiaomi-band-10-pro-3.101.043"
firmware_version = "3.101.043"
# 实际文件还记录精确 firmware_build 和 firmware_sha256。
phone_sync = true
# N67 使用 presentation_device = "p67"；省略时使用 device。

[loader]
elf_type = "ET_REL"
# 未指定 loader_family 时为 insmod；其他系列需配套完整加载参数。
```

`target_id` 应与目录名一致；`firmware_key` 是安装器资源目录/设备族钩子的标识，可以保留真实厂商系列名。它与板型 ID `p67` 是不同概念。

目标的 `extra_sources` 补充固件后端。`phone_sync` 转为 `TT_SYNC_AVAILABLE` 编译宏。源码中的 `firmware.h` 搜索顺序是：当前固件目录 → 所选 UI 布局目录 → 模块 include 目录。因此 Q66/N66/N67/O66 的目标头优先于公共目录中的 P67 头。

`firmware_sha256` 记录精确镜像身份，普通构建不读取原始 AP 自动验证该哈希；ABI 检查和固件探针另行验证。`symbols/*.json` 主要保存证据，不会自动生成全部 C 绑定。已有 `capabilities.toml` 也不是当前构建器的自动功能开关。

当前 `ARM_FLAGS` 在 `build.py` 中统一指定 Cortex-M33/Thumb/soft-float；设备 profile 中填写不同 CPU 不会自动改变这些参数。适配不同架构时要修改工具链实现。

### 4.4 布局 `presentation/devices/<profile>/`

`layout.h` 是页面编译时实际引用的尺寸常量；`profile.toml` 描述对应布局，但当前没有 TOML → C 自动生成流程。变更布局时需要保持两者一致。

公共 `ui.c` 封装行控件、字体、跳转与事件。N66/N67/O66 在后端转换 LVGL 代际、属性、字体、事件和资源路径，业务页面不直接混用不同固件的结构体。

## 5. 构建、命名与交付

主机要求 Python 3.11+（使用 `tomllib`）、Clang、`ld.lld`。安装 LLVM 可提供 `llvm-nm`、`llvm-readelf`、`llvm-objcopy`；后者为 bootstrap/分阶段加载器所需。建议安装 `luac` 做生成脚本语法检查。

```bash
python3 build.py --list-targets
python3 build.py --target p67-3.101.043
python3 build.py --device q66
python3 build.py --device q66 --universal
python3 build.py --all
python3 verification/check_artifacts.py p67-3.101.043
```

`--target`、`--device`、`--all` 三选一。`--device q66` 分别输出该机型各固件安装包；`--universal` 必须与 `--device` 配合，输出同机型单安装包。`--all` 编译全部独立固件目标，不额外生成合集压缩包或全部机型的 universal 包。

`--clean` **只清理并退出**，不会接着构建；需要清理后重建时分别执行两次命令。

```bash
python3 build.py --target p67-3.101.043 --clean
python3 build.py --target p67-3.101.043
```

每次构建执行：

1. 读取唯一模块清单、目标 profile、设备和显示属性。
2. 准备图标，选择目标头文件、布局和额外后端源码。
3. Clang 编译 freestanding ARM 对象，裁剪 UnQLite，`ld.lld -r` 链接模块。
4. 检查 ELF32/ARM/ET_REL、未定义符号、`.init_array` 与不支持的节。
5. 按加载器系列编译 bootstrap/stage，渲染 Lua 和资源配置。
6. 生成目标分辨率的预览块，打包并回读校验表盘容器。
7. 输出 ELF、KO 兼容副本、安装器和带哈希的 `build-info.json`。

命名规则：

```text
<module_id>-<model>-<firmware>.elf
timetable-p67-3.101.043.elf
timetable-q66-4.100.179.elf
```

当前校验要求机型匹配 `[a-z0-9_]+`，固件为三段数字版本。单固件输出：

```text
dist/p67-3.101.043/
├── timetable-p67-3.101.043.elf
├── timetable-p67-3.101.043.ko
├── timetable-installer.bin
└── build-info.json
```

单机型聚合输出为 `dist/q66/timetable-q66-installer.bin`，并保留各固件命名的 ELF 与清单；中间资源在 `build/universal/q66/`。单固件容器资源前缀为 `_lua/<firmware_key>/`，聚合容器为 `_lua/<module_id>-<model>/`。

Lua 从 ELF 文件名提取机型和固件，显示适配列表并选择匹配资源。它不是通过文件名生成 Symbol：每个 ELF 仍必须单独使用该固件的 ABI 编译。Q66 的每个 ELF 配对自己的 bootstrap；未知或缺失版本不注入。Q66 保留精确 Build 检查，N67 当前按 ROM 中的 `3.1.190` 版本判断。

当前多固件聚合路由支持 `insmod`、`band11-bootstrap` 和 `o66-staged`。O66 的每个固件独立携带 ELF、stage1 和 bootstrap；使用 `--device o66 --universal` 生成双固件安装包。N67 可生成当前单固件的设备包，将来登记第二个固件时还需扩展对应路由。不同 loader family、同版本多个 Build 均不能直接聚合。

## 6. 加载器与原生应用生命周期

| 系列 | 入口和核心 | 复用边界 |
| --- | --- | --- |
| P67 | `installer.lua` + `device-xiaomi-band-10-pro.lua`，原厂 `insmod` | 依赖固件 modlib 可用 |
| Q66 | `installer_band11.lua` + `bootstrap/bootstrap.c` | 按精确 profile 处理恢复、内存、缓存及 ELF |
| N67 | `installer_n67.lua` + `n67/backend.lua` + stage1/stage2 | Lua 持有工作区，Kmem/Umem、MPU 和重定位成套复用 |
| N66 | `installer_o66.lua` + `o66/o66_stage1.c` + bootstrap | 独立的 N66 堆、MPU、缓存与 VFS 配置 |
| O66 | `installer_o66.lua` + `o66/o66_stage1.c` + bootstrap | 保留该固件的内存、MPU 和缓存参数 |

加载后，`entry.c` 的构造器只注册字符设备；不会在加载线程创建 UI。Lua 在 UI 线程写设备节点，由 `device.c` 同线程分派到 `app.c`，再完成应用登记。

控制节点当前是 `/dev/timetable`：

| 写入首字节 | 意义 |
| --- | --- |
| `0x52` / `R` | 登记应用，重复调用只恢复/刷新桌面入口 |
| `0x01` | ping 状态 |
| `0x55` / `U` | 准备卸载，停止通知、页面计时器和同步 owner |

读取节点得到四个 32 位状态字：`magic`、有符号 `result`、`app_id`、`phase`。当前 magic 为 `0x31305454`。Lua 与 C 必须保持一致。

应用描述符和页面描述符是静态常驻内存；固件生命周期回调还会继续引用它们。`app.c` 按候选 ID 查找空位，安装后用 `app_lookup` 确认结果，再加入桌面。新项目应检查与其他模块的 ID 冲突。

构造器、重复登记和节点命令有幂等/重入处理。卸载前必须停掉定时器、恢复 Hook、等待 owner 退出，防止固件回调进入已释放代码。`U` 不是所有加载器均支持完整热卸载的承诺；自定义加载器已有驻留映像时，当前更新流程通常要求重启。

容器入口必须按名称定位 `main.lua`，不能固定资源索引 0：N67 的 stage 资源可能排在它前面。N67 的图标需转换成 LVGL v8/BGRA8888 格式；N66 则使用 v8/RGB565+alpha（三字节每像素），通过 profile 的 `image_format = "lvgl8-rgb565a8"` 选择。两者都不能直接套 P67 的 v9 头。

## 7. UI 与业务页面组织

每项业务有独立页面目录；共用工具在 `features/timetable/src/ui/ui.c`、`ui.h`。当前 `app.c` 的页面表与 `ui.h` 的 `TT_PAGE_*` 索引必须同步，现有页面数为 13。

新增页面时：

1. 在业务目录实现 `on_create`、`on_resume`、`on_pause`、`on_destroy`、`on_ui_destroy`、`on_signal` 所需回调。
2. 在 `ui.h` 加页面索引、回调声明，更新总数。
3. 在 `app.c` 加页面名称及回调表项。
4. 将源码加入模块 `extra_sources`，从已有入口跳转。
5. 清理页面定时器、失效对象和跨页草稿，避免重复进入后继续引用旧对象。

描述符大小、回调偏移、事件码、user data 与字体来源都从目标 ABI 读取。UI 线程处理原生控件；蓝牙回调只搬运数据，不直接修改页面。

长耗时或会销毁当前控件的动作应沿用已有延后执行方式。不要在 LVGL 当前对象事件栈内立刻删除整页。布局优先使用现有行卡片和日期/时间列表选择逻辑，再按屏幕 profile 调整尺寸。

## 8. 存储与系统功能

### 8.1 应用数据

| 当前路径/组件 | 职责 |
| --- | --- |
| `/data/timetable/courses.json` | 课表与课程设置；`course_table.c` 解析 |
| `/data/timetable/schedules.txt` | 本地日程存储；`schedule_store.c` 读写 |
| `/data/timetable/timetable_icon.bin` | 原生桌面与通知图标 |
| `/data/timetable/timetable-<model>-<firmware>.elf` | 安装器暂存的精确目标模块 |
| `platform/abi/unqlite_port.c` | 数据库的 VFS、内存与 libc 适配 |

上传及设置保存沿用临时文件 → 完整写入/校验 → `fsync` → `close` → `rename` 的发布方式。只有提交成功才增加课表 revision 和发成功通知；失败或取消清理临时事务，保留原课表。设置修改保留 JSON 中不属于设置的原有内容，读取失败不应拿默认值覆盖用户文件。

当前 JSON、课程数、节次数等都有业务缓冲区上限；移植时一起检查源码常量，不能把这些看作 Loader 文件大小限制。

### 8.2 系统日程

系统库为 `/data/app/calendar/calendar.db`，UnQLite 键 `c_data` 存放 protobuf 日程列表。`calendar_store.c` 使用内嵌 KV 引擎写入，不是 SQLite，也不调用普通桌面数据库接口。

处理顺序为：序列化 → KV 写入 → commit → close → 刷新系统缓存、提醒与页面 → 通知结果。Q66/N66/N67/O66 使用专用 `calendar_reload.c` 处理各自 nanopb、链表及事件 ABI；P67 使用固件 reload 入口。

**现有批量同步 `cal_sync_batch` 覆盖 `c_data`，最多写 20 条；追加/修改路径才先读取旧项。** 新项目若要保留全部原生日程，必须实现明确的归属和合并策略，不能把当前批量接口当成安全追加接口。不要复制早期头注释中的保留承诺而忽略真实实现。

写库成功而刷新失败是独立状态：内部错误 `-31` 表示持久数据已保存、原生模型刷新失败，应提示刷新失败，不能再次当作未保存盲目追加。原生链表字符串、提醒 ID 和 PB 对象的分配/释放也必须与固件一致。

目前提醒时间多选、闹钟、倒计时能在 JSON 和 DB 扩展字段 100 中保存；原生多次提醒及闹钟/倒计时触发尚未接通。配置可保存不等于系统已经执行这些动作。

### 8.3 原生通知

`features/notification/` 提供插件同步、日程写入的成功、失败、取消及刷新失败通知。工作 owner 只增加队列计数，UI 的 250ms LVGL 定时器合并并投递同类结果。

原生消息大小、上下文偏移、reminder 标志和插入入口来自目标 `notification_abi.h`。系统复制字符串但借用 context，当前在固件堆保留独立上下文直到重启；新项目不能把 context 改成栈变量或卸载后释放的模块内存。

## 9. 手机通信框架

手机插件是另一个工程。本仓库提供设备端 `TimetableConnect`，由 ChaosConnect 的 CCN1、WearPacket、文件事务和双 owner 桥接改编。

```text
手机插件
  → 宿主已认证小米会话 transport
  → WearPacket / ThirdpartyApp，包名 TimetableConnect
  → 原生 L2 接收 Hook
  → RX 队列 → 文件服务 owner → CCN1 解码与文件事务
  → TX 队列 → BT owner → 原生 L2 发送
```

先由设备同步页面点击“接收课表”开启；安装、登记及进入页面都不自动开放。取消立即关传输入口，再由 owner 清理未提交事务；重开需要新 HELLO。

协议要点：CCN1 帧包含版本、flags、opcode、request_id、payload 长度与 CRC32；WearPacket 还携带包名与会话前缀。HELLO 协商能力/块大小，PING 保持租约，文件经 BEGIN/分块/COMMIT 提交。手机端无须自行 AES 加密；使用现有认证载波。

同步提交 `/data/timetable/courses.json` 后调用 `tt_sync_file_committed`，更新 revision、首页读取及操作通知。上传课表与写入系统日程是两个动作，当前系统日程同步仍由用户在设置中触发。

迁移通信层应成套保留 `protocol/`、`sync.c`、`bridge.c`、`chaos_io.c` 和精确 `sync_abi.h`。不能只复制握手函数；五/六参数 RX、数据偏移、SAR MTU、libuv timer 大小、loop 地址、VFS stat/lseek/rename 都影响运行。

当前应用开放读写等权限，排除部分特殊系统路径，并非仅允许应用数据目录的沙箱。新项目需要重新定义权限、路径范围与手机端一致的独立通信包名。完整帧定义以仓库 `documentation/sync/plugin-protocol.md` 和生产编码器为准；该旧说明的目标列表不是完整支持矩阵。

## 10. 在新项目中复用的实施步骤

### 10.1 先确定身份

假设新应用模块名为 `myapp`，保留同一个 P67 固件。目标仍为 `p67-3.101.043`，ELF 应变为 `myapp-p67-3.101.043.elf`，不要为了应用名称改动固件身份。

| 替换项 | 当前值 | 新项目示例/处理 |
| --- | --- | --- |
| 模块目录、清单 ID | `module/timetable`、`timetable` | `module/myapp`、`myapp` |
| 显示名 | 环间课程表 | 新应用名称；同时改 C、Lua/通知文案 |
| 包名 | `com.timetable.app` | `com.example.myapp` |
| 控制节点、数据目录 | `/dev/timetable`、`/data/timetable` | `/dev/myapp`、`/data/myapp` |
| 图标名与源路径 | `timetable_icon.bin` | `myapp_icon.bin` 及对应资源 |
| 表盘 ID | `979820261128` | 分配独立的 12 位十进制 ID；不占官方 `1209` 前缀 |
| 状态魔数与节点命令 | `0x31305454`、R/U/ping | 可沿用命令；独立 magic 时 Lua/C 一起修改 |
| 通信包名 | `TimetableConnect` | 独立名称，手机端同步改，检查长度/常量 |
| 原生通知 ID、来源 | `0x54424c00` 等、环间课程表 | 为新应用分配独立标识 |
| 业务页、数据模型 | 课程、教学周、日程表单 | 替换为新功能，移除不用的页面表和源码 |
| 固件 profile、ABI | 精确目标版本 | 同设备同固件可复用；不同固件重新适配 |

这些名称还分布在 `module_catalog.lua`、stage2 路径、Lua backend、C 常量、通知、测试和文档。当前 `module_catalog.lua` 的 `timetable-…` 解析也需要随新模块前缀修改。推荐先列出匹配位置，分组件替换，避免把来源记录和真实固件路径一起改坏。

```bash
rg -n 'timetable|TimetableConnect|TT_|环间课程表' \
  build.py module features services platform loader toolchain verification resources
```

### 10.2 成套迁移组件

1. 复制构建入口、实际使用的 `toolchain/packaging/`、Loader 全依赖、许可证和来源记录。
2. 复制需要的设备、精确固件目录及其平台后端、布局、运行支持；不要只复制 Symbol JSON。
3. 复制模块的节点与应用注册框架，改成新项目身份，只保留所需页面和源码清单。
4. 按业务选择存储、通信、通知；不用系统日程时去掉对应源码及调用，避免写入系统库。
5. 执行命名搜索，核对设备端路径、手机包名、原生 app ID、状态协议和模板资源。
6. 先在一个已支持固件上完成最小原型，再恢复更多机型组合。

最小原型顺序：生成 ELF → 安装器显示 → 加载/节点出现 → 写 R 登记 → 桌面图标 → 单页 HelloWorld → 正常返回。随后再添加数据、通信与系统集成。

### 10.3 新增设备或固件

新增机型时建立 `devices/<model>/device.toml`、`display.toml`；已有合适屏幕可复用 presentation，否则新增 `profile.toml` 与 `layout.h`。

新增固件建立 `firmwares/<model>-<version>/profile.toml`，填写精确版本、Build 和镜像哈希，导入同版本 ABI。按使用功能补齐 native UI、Connect、文件系统、日程和通知绑定，再在 `extra_sources` 选择所需后端。加载器使用相同系列时复用既有实现，只换有证据的配置。

常规目标会自动发现，但全新加载器系列仍需在 `build.py` 的编译/渲染/打包流程增加分支；测试脚本也可能有显式目标列表。不要将“自动发现 profile”理解成“不用实现新 ABI”。

## 11. 验证、排障与版本管理

最低交付检查：目标发现正确；模块编译成功；ELF 架构、构造器、未定义符号及节检查通过；容器入口为 `main.lua`；内部 ELF 与交付文件一致；资源、布局和 bootstrap 没有跨目标混用。

```bash
python3 build.py --all
python3 verification/check_artifacts.py
python3 verification/test_phone_sync.py
python3 verification/test_calendar_sync.py
# 如使用 Q66 双固件单包：
python3 build.py --device q66 --universal
python3 verification/check_artifacts.py q66
```

主机回归和固件探针依赖不同。`probe_*.py` 常需要 Unicorn、pyelftools；Lua 入口回归需要 lupa，部分 ABI 脚本需要精确 AP。例如：

```bash
python3 verification/probe_phone_sync.py --target p67-3.101.043 /path/to/vela_ap.bin
python3 verification/probe_notifications.py --target p67-3.101.043 /path/to/vela_ap.bin
python3 verification/test_universal_installer.py
```

探针能够执行生产 ARM 代码和部分原生固件指令，但堆、GUI、无线、挂载存储等仍有明确测试接缝。编译、容器回读、ARM 探针都不能替代设备验证；默认清单保持 `device_status=NOT_PROBED`。

| 现象 | 优先检查 |
| --- | --- |
| 表盘无安装页面 | 容器执行入口、Lua 语法、资源索引、版本读取前所需数据目录 |
| 注入成功、点图标崩溃 | 页面/应用描述符偏移、对象工厂参数、字体、mkdir/stat 错绑 |
| 可连接但传输“不支持” | SAR MTU 偏移、RX 参数、协商块大小、目标 `sync_abi.h` |
| DB 写入崩溃 | VFS stat 结构、lseek 调用约定、文件操作表、堆与 nanopb ABI |
| 写入成功但日程没变化 | commit/close 后是否刷新原生缓存、提醒、事件和已打开页面 |
| 通知不弹或崩溃 | 消息大小、context 偏移/寿命、原生事件与 UI 线程 |
| 版本显示未知 | 系统属性名称、ROM 回退读取边界、换行/结束符 |

Git 以功能、页面、ABI、构建变更分别提交，提交前查看状态和对应检查，不自动 push。保留 Research、REFERENCES、build、dist、逆向数据库、Python 缓存和系统临时文件的忽略规则；不要把原始固件提交到新仓库。

## 12. 来源、许可及交付约定

框架复用 Chaos 的原生接口、Connect 和打包经验，Canopus 的加载/通知实现，Minecraft 的安装器与特定设备加载集成，UnQLite 的数据库引擎。正式迁移须同时保留组件版权、许可证及 `third_party/SOURCES.md`，不能因换名而删除来源。

当前项目采用 AGPL-3.0-only；UnQLite 等组件保留各自许可证。对外分发派生模块或安装包时提供适用许可证要求的对应源码。`Research/` 用于研究而非最终运行依赖；正式构建应仅依赖已移植进仓库的组件和工具链。

建议每个新项目交付：源码、模块清单、精确 Firmware Profile/ABI、单固件或同机型单安装包、构建命令、验证结果及实际设备状态。此文档提供组织和复用方法，不包含能跨未知固件通用的地址表。
