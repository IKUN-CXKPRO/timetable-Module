# 环间课程表插件同步协议（TimetableConnect v1）

设备端从 ChaosConnect 提取，使用独立包名 `TimetableConnect`，CCN1 帧保持兼容。
当前载波适配 **Xiaomi Smart Band 10 Pro / 3.101.043** 与 **Xiaomi Smart Band 11（q66）/ 4.100.188**。模块独立加载，不依赖 Chaos 或 Canopus 的运行实例。
两目标共用帧格式、权限、文件事务及手机插件；底层地址与接收 ABI 分别由各自 `sync_abi.h` 选择。
q66 使用原固件六参数缓冲回调、+17 数据区、+108 SAR MTU 和 88 字节 libuv 定时器，详见 [q66 ABI 证据](../../firmwares/q66-4.100.188/connect-abi.md)。

本次提供设备端和协议资料，手机插件由调用方制作。尚未进行实体手机插件与手环的无线联调。

## 设备端行为

- 安装、注册及进入同步页均不自动接收。先在主页 → **同步** 点击 **接收课表**，模块才开放插件连接和传输；卡片变为 **取消接收**。
- 点击 **取消接收** 立即关闭传输入口，通知已连接插件并由文件服务线程清理连接及未提交事务。重新接收需要新的 HELLO；原课表不因取消而被删除。
- 空 HELLO 成功后成为“插件已连接”。插件每 3 秒 PING；设备 15 秒无有效请求、载波丢失或收到 DISCONNECT 后清理文件事务并显示未连接。
- 接收开启期间允许插件连接，权限掩码 `0x1f`，无额外确认弹窗；开发者模式在每次 HELLO 时自动开启。
- 读、写、删除、重命名、复制权限均开放，沿用文件引擎对 `/dev`、`/proc`、`/sys` 的排除规则。设备控制位为预留位，此移植不包含 Chaos 设置、Android SPP、NSH 和资源包安装。
- 成功 COMMIT `/data/timetable/courses.json` 后触发课表刷新。同步页显示“课表已接收”，回主页即读取新课表；主页前台时也自动刷新。
- 系统日历写入仍由“设置 → 日程同步”主动触发，手机上传仅更新课程表。

## AstroBox 载波接入

按所复用 Chaos 插件文档的 v4 接入方式：设备选择 + `transport.send`，接收通过
`register_transport_recv` / `transport-packet`。所需插件权限为 `device`、`request`、`register_transport_recv`；
事件数据按该宿主接口解码标准 Base64，再解析 WearPacket。请采用你实际宿主版本配套的 WIT 定义。
`canopusconnect.send/listen` 使用另一套 CPC2 协议，不能用来发本协议。

发送**完整的标准 WearPacket protobuf**，在宿主已有认证小米会话上走 PB L2 channel=1、opcode=2。
插件不负责 AES 加密，不创建独立 L2CAP PSM，也不加 SPP 长度前缀。

| protobuf 字段 | 值 |
| --- | --- |
| WearPacket.type，field 1 / varint | `OTHER = 0`（必须是合法枚举） |
| WearPacket.id，field 2 / varint | `session_prefix << 16 \| request_id` |
| WearPacket.thirdparty_app，field 22 / bytes | ThirdpartyApp |
| ThirdpartyApp.message_content，field 9 / bytes | MessageContent |
| MessageContent.basic_info，field 1 / bytes | BasicInfo |
| BasicInfo.package_name，field 1 / bytes | UTF-8 `TimetableConnect`（16 字节） |
| BasicInfo.fingerprint，field 2 / bytes | 空字节串，显式保留该字段 |
| MessageContent.content，field 2 / bytes | 下述 CCN1 帧 |

每次连接选择新的 16 位 session_prefix；请求 ID 为 16 位递增值，避免在途重复。
设备应答保持完整 packet_id；事件使用同一 prefix、request_id=0。
宿主的 type=0 订阅可能是通配，插件仍必须检查 type、包名、prefix、帧 CRC 和 req。
旧 Chaos 插件使用 `ChaosConnect` 包名，需改为 `TimetableConnect` 才能连接环间课程表。

## CCN1 帧

所有多字节整数均为 **little-endian**。CRC 使用标准 CRC32/IEEE（与 Python zlib.crc32 相同）。

| 偏移 | 长度 | 字段 |
| --- | --- | --- |
| 0 | 4 | ASCII `CCN1` |
| 4 | 1 | version = 1 |
| 5 | 1 | flags：0 请求、1 应答、2 事件 |
| 6 | 1 | opcode |
| 7 | 1 | status；请求必须为 0 |
| 8 | 2 | request_id，必须与 packet_id 低 16 位相同 |
| 10 | 2 | payload 字节数 |
| 12 | 4 | CRC32(header[0:12] + payload) |
| 16 | N | payload |

最大 payload 2304 字节；实际文件数据块不超过 HELLO 协商的 chunk。
固定互通向量见 [timetable-connect-v1.hex](timetable-connect-v1.hex)：第一行为空 HELLO（req=0x1234），第二行为其完整 protobuf（packet_id=0x12341234）。
生产编码器见 `features/phone_sync/protocol/chaos_connect.c`；主机测试有独立 Python 封装编码示例。

## 最小连接与同步流程

1. 在模块同步页点击 **接收课表**，插件注册接收事件，再发送空 payload 的 `HELLO=0x01`，等成功应答。
2. 读取 HELLO 应答中的 chunk 和 window，发送 `GET_ACCESS=0x42` 可确认自动授权与掩码。
3. 保持 3 秒一次 `PING=0x30`；传输期间请求也会续租。手机持续无响应时应断开并重新 HELLO。
4. 将 UTF-8 课表 JSON 上传到 `/data/timetable/courses.json`：OPEN_WRITE → WRITE → COMMIT。
5. 成功 COMMIT 后才显示同步成功。需要内容验证时用 OPEN_READ / READ 回读并核对。
6. 取消用 ABORT，退出插件用 DISCONNECT；重连要重新 HELLO，不能直接续传旧事务。

HELLO 应答固定 11 字节：`version:u8, chunk:u16, capabilities:u8, developer:u8, max_path:u16, window:u32`。
当前 capabilities=`0x07`（开发者模式、RMDIR、状态查询），developer=1，max_path=255，window=8。
chunk=`min(2048, SAR_capacity - 128)`，**不要硬编码 2048**。

GET_ACCESS 应答固定 16 字节：schema=1@0，client=0（插件）@1，policy=0（允许）@2，
authorization=2（允许）@3，mask:u32=31@4，token:u32=0@8，granted=1@12，其余为 0。
PING 应答固定 8 字节：`connected:u8, developer:u8, policy:u8, authorization:u8, token:u32`；
默认 `[1,1,0,0,0,0,0,0]`。这里的 authorization/token 是开发者模式状态，与 GET_ACCESS 的连接授权分开。

## 文件命令

`path` = `UTF-8 字节数:u16 + UTF-8 绝对路径`，不带末尾 NUL。
每次会话各支持一个读事务和一个写事务；WRITE 必须按文件偏移递增、按序发送。
可最多 window 条在途，每条都必须等到匹配的成功 ACK；不要用并行任务打乱实际发送次序。

| opcode | 请求 payload | 成功应答 |
| --- | --- | --- |
| 0x01 HELLO | 空 | 上述 11 字节协商数据 |
| 0x02 LIST | path + offset:u32 + limit:u8（最多16） | total:u16 + offset:u16 + count:u16 + entries |
| 0x03 STAT | path | is_dir:u8 + size:u32 + mtime:u32 |
| 0x04 MKDIR | path | 空 |
| 0x05 REMOVE | path | 空 |
| 0x06 RMDIR | path（空目录） | 空 |
| 0x07 RENAME | source:path + destination:path | 空 |
| 0x08 COPY | source:path + destination:path + overwrite:u8 | 空 |
| 0x10 OPEN_READ | path | size:u32 |
| 0x11 READ | offset:u32 + wanted:u16 | 实际数据，可少于 wanted |
| 0x12 CLOSE_READ | 空 | 空 |
| 0x20 OPEN_WRITE | path + total_bytes:u32 + overwrite:u8 | 空 |
| 0x21 WRITE | offset:u32 + data（不超过 chunk） | next_offset:u32 + running_crc32:u32 |
| 0x22 COMMIT | 整个文件的 crc32:u32 | 空 |
| 0x23 ABORT | 空 | 空 |
| 0x30 PING | 空 | 上述 8 字节状态 |
| 0x31 ECHO | 不超过 chunk 的数据 | 原数据 |
| 0x40 SET_DEV | enabled:u8 | 空（默认已开） |
| 0x41 GET_DEV | 空 | enabled:u8 |
| 0x42 GET_ACCESS | 空 | 上述 16 字节权限 |
| 0x43 DISCONNECT | 空 | 空 |

LIST entry = `name_len:u8 + name:UTF-8 + is_dir:u8 + size:u32 + mtime:u32`。
文件上传先写同目录临时文件，校验完整长度和 CRC、fsync/close 成功后 rename 发布；失败不删除旧目标文件。
进度事件 `flags=2, opcode=0xc1` 是辅助通知；只有对应请求的 `flags=1` 应答可以完成该请求。

status：0成功，1参数错误，2不存在，3权限/未握手，4已存在，5非目录，6是目录，7空间不足，
8忙/目录非空，9IO失败，10CRC失败，11顺序错误，12不支持，13超出数据限制。

## 课表数据

[示例文件](courses.example.json) 可以直接上传。JSON 必须直接编码 UTF-8 中文；现有解析器不转换 `\uXXXX`。
插件应在发送前检查 JSON 与课程字段，COMMIT 只保证文件传输和发布成功，不代表课程语义已经验证。

- 顶层：name、startDate=`YYYY-MM-DD`、totalWeeks（建议1～32）、periodTimes、courses。
- periodTimes：最多16项，每项 period、start=`HH:MM`、end=`HH:MM`。
- courses：最多48项，每项 name、teacher、room、class、day（周一=1～周日=7）、from、to、weeks（1～32的数组）。
- 字符串容量为 UTF-8 字节数：课表名47、课程名31、教师23、教室31、班级23；插件应避免截断多字节字符。
- 当前课表读取缓冲为8192字节，目标 JSON 要求 **1～8191字节**（建议压缩 JSON）。这是现有课表解析器容量，与已移除的模块 ELF 文件大小上限无关。
- 通用文件接口沿用 Chaos 的32MiB事务限制；新 HELLO、ABORT、超时或断连清理未提交临时文件。

## 构建与验证

```sh
python3 build.py --target 10pro-3.101.043
python3 verification/test_phone_sync.py
python3 verification/check_artifacts.py 10pro-3.101.043
# ARM 探针额外需要 unicorn、pyelftools，以及 clang / ld.lld：
python3 verification/probe_phone_sync.py /absolute/path/to/3.101.043/vela_ap.bin
```

本次主机验证：11项生产协议/文件/权限/状态测试；真实043固件加密包装指令与生产ARM bridge探针；
两目标构建与各19项产物检查通过。测试中的无线、AES primitive、timer调度、VFS/文件分发（分别在不同测试中）有明确替身。
实体插件连接、触摸页面、无线传输和功耗仍须真机验收。

升级通过环间课程表安装器进行：先写 `U` 到 `/dev/timetable`，每120ms检查16字节状态，phase=0x55且result=0后才卸载。
两个 loop 在自身上下文关闭 timer，回调都完成后报告可卸载；若后加载的其他模块仍持有本模块RX回调，安装器拒绝继续卸载并提示重启。
不要绕过这一步直接 rmmod 活跃的同步模块。旧版本对 U 返回未知命令（-4、phase=2），其页面 timer 也不能确认退出；安装器要求重启设备后安装，避免释放仍被回调引用的旧代码。
