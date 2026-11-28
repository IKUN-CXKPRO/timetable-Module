# q66 4.100.188 打开首页崩溃修正

真机日志 `crash28.txt`、`crash29.txt`、`crash30.txt` 都显示，在 `com.timetable.app`
首页 `on_ui_create` 后发生精确数据 Bus Fault：PC `0x0c385dbc`，BFAR `0x27`，
R5/R6 为 `0x27`，返回栈经过 `0x0c385e39`。

原因是对象创建绑定的函数签名不匹配：

- `0x0c385e39` 接受 `(parent, style_list)`，入口保存 r1，随后把它交给初始化函数。
- 初始化函数在 `0x0c385dbc` 执行 `ldrb r3, [r6]`；原调用只有 parent，
  未指定的 r1 残留 `0x27`，于是解引用该值。
- `0x0c385e59` 是固件提供的 `(parent)` 封装：明确设置 r1=0，再调用上述双参数函数。

`FW_LV_OBJ_CREATE` 已统一改到单参数封装，使共享 UI 容器和键盘的现有调用签名正确。
只修改 q66 目标绑定。原始 Research 符号记录未修改。

验证先构建，再运行：

```sh
python3 build.py --target q66-4.100.188
build/sync-test-venv/bin/python verification/probe_q66_ui_create.py "$AP"
python3 verification/check_artifacts.py q66-4.100.188
```

探针在 SHA256 与 profile 一致的原始 AP 上执行原生构造/初始化指令：旧入口可复现完全一致的
PC/BFAR；生产 `tt_ui_content_create` ARM 对象改用新入口后，多种 r1 残留值均被清零。
另验证空父对象和分配失败不会继续调用样式接口。
分配、类构造、dirty marking 与后续样式调用是明确的测试接缝，未声称完整 LVGL 或真机显示验证。

重新安装前先重启，让旧驻留模块退出；目前等待修复版本的真机打开复测。
