# O66 / 小米手环 10 / 3.1.33

精确 AP SHA-256：`f8d5e314c6297e43d24078c5dc1f3b7205612d9a49f8d29d2ec45a2f959b9df7`。
用户提供目录中的 AP 与本次 Mirage 使用的 AP 内容一致。UI 复用 Q66 的 212×520 布局。

## 打开首页崩溃的修正

Mirage 的 Previous Boot 日志记录最终 HardFault 锁死在 `0x0c541206`，位于异常处理器保存
浮点状态的指令，不能将它直接视为最初故障指令。对首页必经路径的精确固件检查发现：

- 旧 `FW_MKDIR=0x0c3959f5` 实际为 `stat(path, buffer)`。首次读取不到课表时，模块创建
  目录并传入权限 `0755`，该函数会向地址 `0x1ed` 清零，导致非法访问。改为原生 mkdir `0x0c3953c1`。
- `0x0c260edd` 是双参数对象工厂，会将 r1 作为初始化配置指针使用。内容容器只传 parent，
  导致 r1 值不确定。改用固件自带 `0x0c23222f` 包装，它先将 r1 清零。
- 列表标题、说明分别位于 item +0x5c / +0x60。旧 +0x74 / +0x78 属于附属控件。
- 中文字体由 O66 的 `lvx_font_create` 管理，避免访问 P67 固定样式表。旧 style_apply 地址
  是另一页面的构造函数，改为本目标字体适配函数。
- 修正三参数 register_driver ABI，同时纠正 lseek、rename 的错误地址。

针对性指令和字段证据见 `symbols/launch.json`，原语及结构参考 MC 的精确 O66 目标。
原始固件与参考目录均只读。

## 构建和验证

```bash
python3 build.py --target o66-3.1.33
python3 verification/check_artifacts.py o66-3.1.33
# 需要 Unicorn、pyelftools：
python3 verification/probe_o66_launch.py /path/to/vela_ap.bin
```

探针执行生产 ARM 首页代码、原生对象包装和原生 mkdir/stat。旧错误绑定会复现权限值作为
地址写入；修正后验证首次创建课表目录、初次打开、再次打开、标题/副标题事件和中文字体获取，
并执行原生设备节点注册。GUI 分配、布局、字体引擎和挂载文件系统为明确的测试接缝。
已通过这些检查，不代表已经完成 Mirage 界面或真机验证。

安装包：`dist/o66-3.1.33/timetable-installer.bin`。更新驻留模块前需重启设备。
