# O66 / 小米手环 10 / 3.1.33

精确 AP SHA-256：`f8d5e314c6297e43d24078c5dc1f3b7205612d9a49f8d29d2ec45a2f959b9df7`。
用户提供目录中的 AP 与本次 Mirage 使用的 AP 内容一致。UI 复用 Q66 的 212×520 布局。

## 打开首页崩溃的修正

Mirage 的 Previous Boot 日志记录最终 HardFault 锁死在 `0x0c541206`，位于异常处理器保存
浮点状态的指令，不能将它直接视为最初故障指令。对首页必经路径的精确固件检查发现：

- 旧 `FW_MKDIR=0x0c3959f5` 实际为 `statfs(path, buffer)`。首次读取不到课表时，模块创建
  目录并传入权限 `0755`，该函数会向地址 `0x1ed` 清零，导致非法访问。改为原生 mkdir `0x0c3953c1`。
- `0x0c260edd` 是双参数对象工厂，会将 r1 作为初始化配置指针使用。内容容器只传 parent，
  导致 r1 值不确定。改用固件自带 `0x0c23222f` 包装，它先将 r1 清零。
- 列表标题、说明分别位于 item +0x5c / +0x60。旧 +0x74 / +0x78 属于附属控件。
- 中文字体由 O66 的 `lvx_font_create` 管理，避免访问 P67 固定样式表。旧 style_apply 地址
  是另一页面的构造函数，改为本目标字体适配函数。
- 修正三参数 register_driver ABI，同时纠正 lseek、rename 的错误地址。

针对性指令和字段证据见 `symbols/launch.json`，原语及结构参考 MC 的精确 O66 目标。
原始固件与参考目录均只读。

## 运行固件显示

关于页优先读取系统属性；属性中没有版本时，从 ROM `0x0c64d8f9` 有界读取实际运行版本。
该值以换行结束，不能当作独立 C 字符串直接显示。当前精确固件显示 `3.1.33`。

## 页面、同步与通知

- 页面内容容器使用透明背景，关闭边框、圆角和滚动条。只允许上下滚动；卡片及内部文字、
  附属控件关闭独立滚动，保留点击、长按和页面导航。
- 启用 TimetableConnect 共用通信/事务引擎。原生 RX 是五参数，SAR MTU 位于连接对象 +0x52，
  app owner loop 为 `0x200a2a98`，BT loop 为 `0x2009cd74`。只有点击“接收课表”才挂接接收，
  “取消接收”立即关闭并丢弃未提交数据，支持再次开启。手机插件无需改协议。
- 文件查询使用 `stat=0x0c3959b9`，不能使用 `statfs=0x0c3959f5`。原生 stat mode +8、size +24；
  rename 与 stat 分别调用挂载操作表 +0x5c / +0x60。
- 日程提交后用本固件 nanopb 0.3 描述符解码，更新 48 字节原生链表，取消旧提醒、注册新提醒，
  发布 `0x1b0001` 并重建已打开的系统日程页。先解码并分配完整新缓存，失败时保留旧缓存，
  单独报告刷新失败；数据库写入不再被误当成已经完成刷新。
- 通知使用原生插入 `0x0c52f1b9`、88 字节消息和事件 31；成功、失败、取消经 UI 线程队列通知，
  同类突发合并。标题、正文由系统复制；独立上下文保留至重启，避免卸载后悬空引用。

地址及字段证据分别位于 `symbols/connect.json`、`symbols/calendar.json`、`symbols/notification.json`。

## 构建和验证

```bash
python3 build.py --target o66-3.1.33
python3 verification/check_artifacts.py o66-3.1.33
# 需要 Unicorn、pyelftools：
build/sync-test-venv/bin/python verification/probe_o66_launch.py /path/to/vela_ap.bin
build/sync-test-venv/bin/python verification/probe_phone_sync.py --target o66-3.1.33 /path/to/vela_ap.bin
build/sync-test-venv/bin/python verification/probe_q66_storage.py --target o66-3.1.33 /path/to/vela_ap.bin
build/sync-test-venv/bin/python verification/probe_notifications.py --target o66-3.1.33 /path/to/vela_ap.bin
```

探针执行生产 ARM 首页代码、原生对象包装和原生 mkdir/statfs。旧错误绑定会复现权限值作为
地址写入；修正后验证首次创建课表目录、初次打开、再次打开、标题/副标题事件和中文字体获取，
并执行原生设备节点注册。GUI 分配、布局、字体引擎和挂载文件系统为明确的测试接缝。
同步检查执行原生 MTU 读取、会话查询、CTR 包装和 timer 初始化，以及生产通信状态机。
存储检查执行原生 stat/rename、PB 解码、链表更新、提醒注册及生产 JSON/UnQLite 事务，
包含乱码 PB、内存分配失败和写入失败回归。通知检查执行原生插入、字符串深拷贝及操作结果队列。
堆、挂载存储、时钟、AES 原语、无线发送和 UI 展示为测试接缝。
已通过这些检查，不代表已经完成 Mirage 界面或真机验证。

安装包：`dist/o66-3.1.33/timetable-installer.bin`。更新驻留模块前需重启设备。
