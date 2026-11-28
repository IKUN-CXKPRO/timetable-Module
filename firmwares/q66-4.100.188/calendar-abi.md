# q66 4.100.188 日程写入后刷新

精确 AP SHA256 与 `profile.toml` 一致，入口、字节指纹及调用点记录在
`symbols/calendar.json`，目标地址集中在 `calendar_abi.h`。

q66 原先的 `FW_CALENDAR_RELOAD=0` 会跳过缓存更新。该版本的开机 DB 读取被内联在
整个应用初始化流程中，不能把初始化函数当作 `void(void)` 的刷新函数直接调用。
现使用独立 q66 backend 复用它的 PB 解码、列表和提醒接口，并按原生
`set_calendar_info_cb` 的顺序通知日程模型与页面。

流程：数据库提交并关闭 → 解码刚写入的 PB → 预先分配替换节点 → 注销旧提醒并清理旧列表
→ 发布新列表 → 注册新提醒 → 原生模型通知、`cal_calendar_data` 通知和当前日程页面刷新。
批量同步、手动新增、修改与删除都走这一入口；数据库提交失败不触发刷新。
PB 解码或节点分配失败会保留旧内存列表，并以 `cal_last_error=-31` 标识已保存但刷新失败。

原生 ABI：

- PB stream 为 16 字节；重复条目消息为 12 字节，count 为 uint16 +0、数组指针 +4；条目 36 字节。
- 列表 `0x20085330` 为 payload-offset、first、last 三个 word。沿用运行时 payload offset，
  节点 previous 在 payload+0、next 在 payload+4；alarm id 在节点 +40、enabled 在 +48。
- 原生清理函数释放前三个字符串和节点；这些字符串从 PB 转交给节点。字段 9 的副本及解码数组
  由原生 `pb_release` 释放，数据库仍保留字段 9。
- 原生提醒注册忽略已过去的提醒，与开机加载行为一致。通知复用 app context +28 的方法表 +0xbc，
  随后以 `(event=0x001b0001, payload=NULL, copy=1)` 调用原生事件分发，再调用 `0x0c535741` 页面刷新。

验证：先构建，再执行已有检查与 ARM 探针：

```sh
python3 build.py --target q66-4.100.188
python3 verification/check_q66_connect_abi.py "$AP"
build/sync-test-venv/bin/python verification/probe_q66_storage.py "$AP"
python3 verification/check_artifacts.py q66-4.100.188
```

探针执行真实 PB decoder/release、列表创建/清理和提醒模型指令，检查批量同步、追加、删除、
重复替换及空课表的即时缓存内容；检查旧提醒取消、新提醒注册和三种更新通知。
另外覆盖解码失败、节点分配失败及数据库写入失败，检查旧缓存和通知状态。
堆、文件、时钟、RTC 调度与 UI 通知接收端是测试接缝；日程实际显示和物理提醒仍需真机验证。
