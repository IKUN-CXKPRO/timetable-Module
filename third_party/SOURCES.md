# 第三方组件来源

本项目**不依赖**任何第三方运行时或 Supervisor：设备端模块由本项目源码编译，直接调用固件函数。
这里记录的是「数据、ABI 结论与工具」的来源，按组件登记，不逐个函数登记。

## Chaos-Module（AGPL-3.0-only）

来源：`Research/Chaos-Module`（本地副本）。

| 用途 | 复用的内容 | 本项目落点 |
|---|---|---|
| 固件地址表 | `symbol/10p-3.101.043/firmware.h`（已审计符号包，含 app_install / app_launcher_add / app_lookup / register_driver / lvx_* 等） | `platform/abi/firmware.h` |
| 应用登记 ABI | `supervisor/src/ipc.rs` 的 `build_structures()` / `cmd_install()`：页面描述符 116B 的字段偏移、应用描述符 64B 的 +0x08/+0x0C/+0x10/+0x1C、`app_id` 探空与 `init_buffer` 顺序 | `module/timetable/src/app.c` |
| 设备节点做法 | `supervisor/src/lib.rs` 构造器：fops 四件套 + `register_driver(path, fops, 0x1B6, 0)` | `module/timetable/src/entry.c` |
| 表盘容器格式 | `tools/p67_pack.py` → `toolchain/packaging/watchface_container.py`（派生：版本显式传入、新增 `verify()` 回读） | 打包 |
| 预览块格式 | `tools/gen_preview.py` 的还原结论 → `toolchain/packaging/make_preview.py`（重写：不依赖 PIL、不画文字、编解码回环校验） | 打包 |
| 应用图标 | `chaos_icon.bin`（从官方安装包中取出，96×96 ARGB8888） | `resources/icons/timetable_icon.bin`（**临时**，后续替换） |

未复制：Chaos 的 supervisor 二进制、Rust UI、安装器 Lua、任何业务代码。

## Minecraft（AGPL-3.0-only）

来源：`Research/Minecraft`（本地副本）。

| 用途 | 复用的内容 | 本项目落点 |
|---|---|---|
| 安装器界面规范 | `WatchFace/scripts/lua/installer_ui.lua` 的版式、字号与交互（居中标题 / 状态区 / 单按钮 / `set_action` / `on_click`） | `loader/watchface/lua/installer_ui.lua`（几何照搬，配色与文案改为课程表） |

未复制：MC 的游戏负载、native loader、CPC2 管理面板与业务逻辑。

## Canopus（AGPL-3.0-only）

通知组件直接参考并改编 Canopus `manager/target/canopus_manager_target.c`（commit `1c95d3c06b6bee38077a7de908e65da7334a1c9a`），落点为 `features/notification/`，沿用 AGPL-3.0-only。复用通知字段、字符串深拷贝及持久上下文的做法，增加工作线程队列与 UI 定时器投递；q66 4.100.188 的入口和 24 字节上下文按精确固件重新核验。证据放在各固件 `symbols/notification.json`。

其余 UI 接口作为**地址交叉核对**来源使用。

核对方式：`targets/xiaomi-band-10-pro-3.101.043/generated/canopus_veneer.h` 与 Chaos 符号包逐条比对，
两者对 `lvx_page_title_create` / `lvx_page_content_create` / `lvx_list_row_create` / `lvx_label_create` /
`lvx_object_align` / `page_goto` 等给出完全相同的地址。两套独立参考实现一致，故本项目直接采用。

`file_operations` 的 48B 布局取自 Canopus 目标包的 `types/file_operations.json`（逐槽取证）。

## 许可义务

Chaos 与 Canopus 均为 AGPL-3.0-only。本项目沿用 AGPL-3.0-only（见根目录 `LICENSE`），
对外分发时必须提供完整对应源码。

## UnQLite 1.2.1（BSD-2-Clause，已内嵌）

- 源码：`third_party/unqlite/unqlite.c`、`unqlite.h`（官方 amalgamation，含 Jx9 引擎）
- 来源：https://github.com/symisc/unqlite
- 用途：系统日历库 `/data/app/calendar/calendar.db` 是 UnQLite 数据库，模块直接内嵌引擎读写，
  不依赖固件里地址未知的 `db_calendars_write`
- 裁剪：只保留 KV 接口，链接期 `--gc-sections` 丢掉 Jx9，`text` 190 KB → 43 KB
- 移植层：`platform/abi/unqlite_port.c`（文件 IO 走固件 NuttX，堆走 heap_malloc，stat 自己实现）

## GCC 软浮点（参考实现思路，未直接引用代码）

- `platform/abi/softfp.c` 为自写的精简实现（就近偶数舍入，denormal 置零），
  覆盖 `__aeabi_d*` 与 `__aeabi_*divmod`；主机对拍 465 万次 0 失败。
- 参考了 GCC libgcc 的 ARM `ieee754-df.S` 与 ARM RTABI 的调用约定，未复制其代码。

## 字体说明（无法用第三方库解决）

固件默认字体是 `MONTSERRAT_14`（纯 ASCII），中文字体由 freetype 在开机时按字号建好、挂在
`lv_style_t` 上（`/resource/font/MiSans-*.ttf`），没有静态 `lv_font_t` 可直接引用，
也不导出 `lv_freetype_font_create`。因此模块在运行期用 `style_get_text_font`
（`0x0C4BF87C`，Chaos 在 043 真机验证过）从系统样式表里按行高挑一个中文字体，
再用 `lv_obj_set_style_text_font`（`0x0C588E79`）套到自己的标签上。

## TimetableConnect（从 ChaosConnect 提取）

- 来源：Chaos-Module（commit `6135c49a1a9cc84da4ccb2e6e69d73d962163971`）`supervisor/bridge/{chaos_connect.*,chaos_files.c,chaos_io.*,bridge.c}`，AGPL-3.0-only。
- 位置：`features/phone_sync/protocol/`、`platform/backends/chaos_connect/`、`firmwares/<target>/sync_abi.h`。
- 复用 CCN1 帧/CRC、WearPacket 封装、文件事务、心跳租约、认证小米载波与双 owner 队列。
- 改动：独立 TimetableConnect namespace；手动开启接收后开放插件连接与权限；剔除 Android SPP、NSH、Chaos 设置与资源包安装；课程表提交通知；按目标编译及卸载清理。
- 原始研究资料保持不变，许可证见 `LICENSES/AGPL-3.0-only.txt`。

- 同步验证复用了 Chaos `chaos_connect_host.c`、`chaos_connect_arm.c`、`test_chaos_connect.py` 与 ARM probe 的相关代码，存放于 `verification/phone_sync/` 及 `verification/*phone_sync.py`，沿用 AGPL-3.0-only。

- q66 / 4.100.188 适配沿用同一桥接/文件引擎；Canopus `.179` L2 证据用于定位线索，Minecraft `.188` 符号用于现有 VFS/LVGL 核对，全部新增地址及六参数 RX ABI 来自精确 `.188` AP 反汇编。证据位于 `firmwares/q66-4.100.188/symbols/connect.json`。

- q66 / 4.100.179：复用 Canopus `targets/xiaomi-band-11-4.100.179` 的精确固件基础绑定、
  `loader/lua-recovery.toml`、内存/缓存配置与 L2 证据。落点为 `firmwares/q66-4.100.179/`，
  共用现有 bootstrap、Connect、日程和通知源码。原生 `unregister_driver`、对象工厂、三参数
  `register_driver`、文件重命名、日程刷新和 16 字节通知上下文以精确 AP 针对性复核，
  不复制未解析的 Minecraft .179 符号。Canopus 许可证保留为 AGPL-3.0-only。

## N67 / 3.1.190 分阶段加载器

- 复用 Minecraft 的 N67 加载集成与其固定的 Canopus `f196b200823f47780c73ae48c4c62da8fe5311df` ELF 核心，AGPL-3.0-only。
- 来源：`ELF/platforms/n67/canopus-loader/`、`build_n67_stages.py`、`prepare_n67_installer.py` 及对应生成源码。
- 落点：`loader/watchface/n67/`、`toolchain/packaging/n67_loader.py`。保留 ARM 重定位、构造器执行、Umem/Kmem 配对、MPU 清理、缓存发布和 Lua 持有工作区；数据路径和控制节点改为环间课程表。
- 沿用 MC 的 `R_ARM_REL32=3` 修正；不使用固定 SRAM 空隙执行安装器。

- N67 UI 与 ABI：Canopus `targets/xiaomi-band-9-pro-3.1.190`、`manager/target/lvgl_v8/` 提供基础绑定、字体继承与通知/L2 证据；MC `targets/symbols/n67-3.1.190.json` 与 `ELF/platforms/n67/` 提供更正的原语、页面/桌面、属性/颜色映射。落点为 `firmwares/n67-3.1.190/`、`platform/backends/n67/`，沿用 AGPL-3.0-only。时间页 zoom picker、文件状态及日程缓存偏移按精确 AP 针对性核对，证据及验证范围见目标 README。

## O66 / 3.1.33

- MC 精确 O66 目标提供既有分阶段安装器、原生应用与 UI 绑定；正式目录为
  `loader/watchface/o66/`、`firmwares/o66-3.1.33/`、`platform/backends/o66/`，保留原许可证。
- Connect 沿用上述 ChaosConnect 组件，日程缓存更新沿用本项目 N67 实现，通知沿用
  Canopus 消息构造方式。O66 的 L2、VFS、旧 nanopb、日程和通知绑定按用户提供的精确
  3.1.33 AP 针对性提取，未混用 Canopus 3.1.28 的函数地址；研究目录保持只读。

## O66 / 3.1.28

- 复用既有 O66 3.1.33 UI、日程刷新、Connect 和通知实现，独立配置精确 3.1.28 ABI。
- MC `ELF/scripts/match_o66.py` 及对应 `body-matches.json` 提供两版完整函数对应证据；
  Canopus 精确 3.1.28 的通知、L2、应用和加载资料用于核对。旧 Canopus UI 包有错名与
  代际冲突，实际使用精确 AP 原语及现有 O66 v9 ABI。保留 AGPL-3.0-only。
- 固件 SHA-256 为 `fb726472416e99ba11d1c20ce8f0d4f0831a6e9a673d63bb5918e2c3921d8845`。
  来源与验证范围见 `firmwares/o66-3.1.28/README.md`，未作真机验证。
- O66 bootstrap 的 Thumb 分支重定位复用已内嵌的 `loader/watchface/n67/canopus_arm_reloc.*`，
  延续上述 Canopus 固定版本及 AGPL-3.0-only 来源；保留 O66 的可执行节与 Thumb 目标校验。

## N66 / 3.1.35

- 参考 Canopus `targets/xiaomi-band-9-3.1.32/` 的原生应用、LVGL v8、Connect、通知与 Loader ABI 资料；从用户提供的精确 3.1.35 AP 重新确定入口与结构差异，不混用 .32 地址。
- 复用本项目 N67/Canopus v8 字体继承、卡片构造与 MC 属性映射，新增 `platform/backends/n66/` 的 RGB565 及 192×490 适配；日程复用 O66/N67 的 item28/list48 刷新流程；Loader 复用现有 O66 staged 与内嵌 Canopus 重定位核心。沿用 AGPL-3.0-only。
- 精确目标资料放在 `firmwares/n66-3.1.35/`，未提交原始固件，未进行真机验证。
