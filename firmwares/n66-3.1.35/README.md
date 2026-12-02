# Xiaomi Smart Band 9 · N66 · 3.1.35

屏幕 192×490；模块 1.0.1。此目标仅接受 3.1.35，独立维护固件地址与 ABI。

固件来源为用户提供的 `9/3.1.35/out/full_unpack/bin/vela_ap.bin`，SHA256：
`03e838857f68a98688173053c19990571c44a561cbb90d92a7fa798c85a32522`。
ROM 基址 `0x0c100000`，只读别名 `0x2c100000`，build `5e6aab1:nx_bestbsp_ap`。

复用 Canopus Band 9 3.1.32 ABI 资料、现有 O66 staged Loader 和 N67 v8 界面适配方式；全部入口从本版 AP 对照恢复。N66 使用 LVGL v8 / RGB565，与 O66 的 v9 ABI 不同。应用描述符为 44 B，显示名回调 +0x14；页面 112 B；register_driver 三参数，inode private +0x1c。通知消息 88 B，提醒 +76、上下文 +80。

`symbols/native.json` 保存本版入口指纹，`abi/structures.json` 记录关键结构差异。连接、日程和通知分别使用独立 ABI 头。日程复用 item28/list48 的成熟刷新实现。UI 单独配置窄屏卡片、16/18/20/24 px 字体、纵向滚动和列表日期选择器；图标按 RGB565+alpha 转换。

```sh
python3 build.py --target n66-3.1.35
```

产物：`dist/n66-3.1.35/timetable-n66-3.1.35.elf` 和 `timetable-installer.bin`。

未进行真机注入验证；主机 ARM 探针的硬件、堆、文件系统及定时器边界使用显式模拟，不能代替设备结果。

验证命令（ARM 探针需 Unicorn / pyelftools / Capstone；Lua 入口需 lupa）：

```sh
python3 verification/check_artifacts.py n66-3.1.35
python3 verification/probe_o66_loader.py --target n66-3.1.35 /path/to/vela_ap.bin
python3 verification/probe_n66_ui.py /path/to/vela_ap.bin
python3 verification/probe_phone_sync.py --target n66-3.1.35 /path/to/vela_ap.bin
python3 verification/probe_q66_storage.py --target n66-3.1.35 /path/to/vela_ap.bin
python3 verification/probe_notifications.py --target n66-3.1.35 /path/to/vela_ap.bin
python3 verification/test_universal_installer.py dist/n66-3.1.35/timetable-installer.bin
```

已通过以上检查：完整 staged 加载链、构造器与 native driver 登记、原生应用登记与桌面元数据、首次/重复首页、字体继承和 RGB565 属性转换、列表时间确认、Connect 接收门控/取消/重连/异步卸载、真实 UnQLite 写入与回读、native nanopb/list/reminder 刷新、通知深拷贝及上下文生命周期。数据库峰值探针栈用量 1624 B。固件不匹配或缺失版本时，Lua 入口不写文件、不执行原生命令。

上述探针运行生产 ARM 代码与对应固件指令，但 GUI 排版、字库引擎、VFS/堆、MPU/缓存、AES 与无线传输等边界按各脚本说明模拟。原生多次提醒、闹钟和倒计时触发仍保持主 README 中的既有限制。

## 注入时界面看门狗修复

用户提供的 `device/data 2` 日志显示，UI 线程等待同步 `os.execute`，注入任务持续执行并最终触发 `miwear_init.c:821` 的界面看门狗。旧的单次完整 ELF 加载探针没有覆盖 UI 长时间等待这一时序。

N66 开启 `loader.cooperative_load`，读取/清零/复制每批最多 4096 B，重定位每批最多 128 项；每批返回 Lua 定时器，界面显示具体阶段和进度。stage1 保留带所有权的 Kmem/MPU 状态，完成或退出时回收；文件描述符在同一批内打开、定位和关闭，不跨 NSH 任务持有。退出安装页会先停止定时器，再取消并清理原生加载状态。

分批加载引入时已通过主机 ARM 完整加载和四阶段取消清理回归。后续按用户要求去掉 N66 的整文件 CRC 扫描及比较，界面显示“读取课表模块”，保留 Lua 与原生入口的系统版本检查。此次仅重新编译打包并检查产物，未继续运行模拟器；新包待用户安装验证。

N66 安装兼容性判断仅使用系统版本。模块按 VFS 返回的实际长度分批读取，不再比对编译时文件长度；移除固定 1 MiB 上限、堆余量预检查、2048 批次上限及安装状态魔数校验。文件名仍用于选择对应固件模块。读写失败、实际内存分配失败、ELF 解析边界、MPU 资源管理、取消清理及应用注册结果处理继续保留。这轮仅编译和检查安装包，未运行模拟器或真机验证。

## 页面滚动

N66 卡片和文字保持自身不可滚动，同时保留 v8 的纵向滚动链（`0x200`），将从卡片开始的纵向拖动交给内容视口；不能在锁定卡片时一起清掉所有滚动链。公共内容视口显式开启可点击、可滚动，并限定纵向，因而首页、设置、同步及各选择页共用此修复。参考 MC 的 `ore-r15-gesture-feedback.md` 已有的交互行处理。此次仅编译打包和产物检查，滚动触感待真机确认。
