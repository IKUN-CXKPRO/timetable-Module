# TimetableConnect / q66 4.100.188

精确 AP SHA256：`d8c517e3e9a7414876492e940e3e9d5b19de35619ceace1c079e3e097499e325`。
复用 Chaos 的协议和双 owner 桥接；Canopus Band 11 .179 资料仅作为定位线索，未沿用其地址。
最终绑定位于 `sync_abi.h`，指令及入口证据位于 `symbols/connect.json`。

| ABI | .188 取值及依据 |
| --- | --- |
| RX | `void(handle:u16, channel:u8, opcode:u8, buffer:ptr, offset:u16, length:u16)`；`0x0c9978b2` 传入两个栈参数，`0x0c99874c/750` 分别读取。 |
| Buffer | 数据从对象 `+17` 开始，容量 `uint16 +12`。探测私有消息时使用 data+offset；其他消息携带原对象、原偏移、原长度原样转交旧回调。 |
| SAR | 连接链表 `0x200a5238`，节点 +12 指向连接；连接 handle +6、回调 +12、MTU +108。会话另用 `0x0c999635` 查找，不能混用两个链表。 |
| Crypto | `0x0c995c71` → `0x0c7f85c4` → CTR；wrapper 把 16 字节 IV 复制到栈上。协议探测不会推进系统会话 IV。 |
| Timers | libuv timer 88 字节：flags +44、cb +48、timeout +64、repeat +72、id +80；不可使用 p67 的 136 字节布局。 |
| Loops | miwear_main loop slot `0x200c3920`；Bluetooth timer loop slot `0x200da578`，分别由原生定时器调用点确认。 |
| VFS | stat 104 字节，mode +8，int64 size +32；dirent 为 type +0、name +1。原固件 opendir/readdir/closedir 的调用和字段访问已核对。 |
| Rename | `0x0c33d7dd`，调用 mount operations +0x64；旧地址 `0x0c33dce1` 实为 symlink，访问挂载点会返回 ENOSYS。两份固件头文件已统一修正。 |

收发协议仍为 `TimetableConnect` + CCN1 + authenticated WearPacket。
默认关闭，模块同步页点击“接收课表”才开放；取消时封锁新请求、撤销 hook 并清理事务。
UI 仍显示实际 HELLO 状态，业务不新增固件版本判断。

验证命令（`AP` 替换为精确固件路径）：

```sh
python3 verification/check_q66_connect_abi.py "$AP"
build/sync-test-venv/bin/python verification/probe_phone_sync.py --target q66-4.100.188 "$AP"
python3 verification/test_phone_sync.py
python3 build.py --target q66-4.100.188
build/sync-test-venv/bin/python verification/probe_q66_storage.py "$AP"
python3 verification/check_artifacts.py q66-4.100.188
```

ARM 探针运行生产桥接/编解码与原固件加密 wrapper；AES 原语、定时器调度、文件分发和无线发送为显式测试接缝。
主机 POSIX 测试另行执行生产文件引擎。此结果不代表真实 AstroBox 蓝牙联调或物理设备验证。

## 上传与数据库故障修正

插件“同步到手环”的 COMMIT 会把临时文件重命名为目标文件。旧绑定误调用 symlink，
返回 errno 38，文件协议映射为状态 12“暂不支持”。现保留原提交流程，使用真正的 rename。

数据库崩溃来自 `platform/abi/unqlite_port.c` 的同目录 `"firmware.h"`，它覆盖了构建参数
选定的 q66 头文件，使内存分配和 VFS 仍调用 p67 地址。改为 `<firmware.h>` 后使用目标地址表。
本次已复现并修正的是模块绑定错误，没有发现需要修改固件数据库引擎的证据。

`probe_q66_storage.py` 使用当前构建的生产 ARM 对象，执行完整 HELLO → OPEN_WRITE → WRITE → COMMIT，
确认提交前保留旧内容、提交后 JSON 字节一致，并执行 UnQLite 建库、批量写入、追加、重新打开和读回。
原固件 rename 指令实际运行；旧 symlink 入口也执行并复现 ENOSYS。
堆、时钟、fd I/O、inode 查找及挂载点操作使用内存接缝；该探针不验证物理闪存或系统日历界面。
此次路径的峰值栈占用为 1624 字节。

写入后的日程缓存、提醒和界面刷新现已接入，见 [日程刷新 ABI](calendar-abi.md)。
