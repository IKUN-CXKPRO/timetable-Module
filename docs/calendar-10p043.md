# Xiaomi Smart Band 10 Pro (3.101.043) 系统日历（Calendar）固件机制

本文档记录 `10pro-3.101.043`（`vela_ap.bin`，SHA-256 `519307675665e4866d722a8119a98589c397b614ac3294cb87bfc86de45756ec`）中系统日历（`com.xiaomi.miwear.calendar`）的数据库格式、创建/读取流程、内存缓存刷新及显示/提醒逻辑。

> 注：本固件字符串表位于 `0x0CB0_0000..0x0CE0_0000`，代码通过 D-Cache 别名 `0x2C0C_0000 + offset`（如 `0x2CB934E0`）引用字面量池，而不是 `0x0C0C_0000`。

## 1. 数据库位置与格式

- **路径**：`/data/app/calendar/calendar.db`
- **引擎**：UnQLite（内置 KV 引擎）
- **主键**：`"c_data"`（另有同步计数键 `"calendar_count_key"` 与 `"%ld_data"`，清理时由 `FUN_0c4e5fa0` 一并清除）
- **编码**：nanopb（Protobuf）

顶层消息为 `repeated` 条目（`field 1`，wire type 2）：

| Field | Wire Type | 固件内存结构体偏移 (`0x24` B) | 语义 |
|---|---|---|---|
| `1` | length-delimited (`string`) | `+0x00` (`char *`) | 日程标题（`title`） |
| `2` | length-delimited (`string`) | `+0x04` (`char *`) | 地点 / 副文本（`location`） |
| `3` | length-delimited (`string`) | `+0x08` (`char *`) | 描述（`description`） |
| `4` | varint (`uint32`) | `+0x0C` (`uint32_t`) | 开始时间（Unix 秒级时间戳，UTC） |
| `5` | varint (`uint32`) | `+0x10` (`uint32_t`) | 结束时间（Unix 秒级时间戳，UTC） |
| `6` | varint (`uint32`) | `+0x14` (`uint8_t`) | 是否全天（`0`=普通时段，`1`=全天） |
| `7` | varint (`uint32`) | `+0x18` (`uint32_t`) | 提前提醒分钟数（`remind_min`，如 `0`/`5`/`10`） |
| `8` | varint (`uint32`) | `+0x1C` (`uint8_t`) | 标志位（样本中通常省略） |
| `9` | length-delimited (`string`) | `+0x20` (`char *`) | 扩展文本（样本中为空串 `""`） |

## 2. 固件核心函数（`10pro-3.101.043`）

| 函数地址（Thumb） | 名称 / 用途 | 说明 |
|---|---|---|
| `0x0C4E4719` (`FUN_0c4e4718`) | `calendar_init_reload()` | 开机初始化加载入口：清空内存链表 -> 调 `db_calendars_read` -> 设置 `has_data` 标志 -> 为每条日程注册提醒 -> 发送状态通知 `FUN_0caa5158(0xc, 1, ...)` |
| `0x0C4E5E51` (`FUN_0c4e5e50`) | `db_calendars_read(list)` | 从 `/data/app/calendar/calendar.db` 读取 `"c_data"` 并 nanopb 解码到内存链表（节点大小 `0x34` B） |
| `0x0C4E5D0D` (`FUN_0c4e5d0c`) | `db_calendars_write(list)` | 将内存链表 nanopb 编码后写入 `"c_data"` |
| `0x0C4E5FA1` (`FUN_0c4e5fa0`) | `db_calendars_clean()` | 删除 `calendar_count_key`、`%ld_data`、`c_data` |
| `0x0C4E3511` (`FUN_0c4e3510`) | `calendar_list_clear()` | 释放内存链表并注销已注册的 RTC 提醒 |
| `0x0C4E3D99` (`FUN_0c4e3d98`) | `calendar_register_reminder(node)` | 按 `remind_ts = start - field7 * 60` 注册系统原生提醒 |
| `0x0C4E3D50` 族 (`FUN_0c4e3d50` 等) | `calendar_get_info_data(...)` | UI 显示查询：通过 `localtime_r(&start)` / `localtime_r(&end)` 按本地日期过滤，且要求 `now < end`（未过期） |
| `0x0C4E40D9` (`FUN_0c4e40d8`) | `update_calendar_info(...)` | 手机同步写入内存链表并落盘 `db_calendars_write` |

## 3. 为什么直接写 `calendar.db` 后系统日历不显示

系统日历应用**不会在每次打开页面时重新读取 `/data/app/calendar/calendar.db`**。它只在开机时通过 `0x0C4E4719` (`FUN_0c4e4718`) 读取一次到内存链表，并将 `has_data` 标志缓存在 RAM 中。

因此，第三方模块向 `/data/app/calendar/calendar.db` 写入 `"c_data"` 并 `unqlite_commit` + `unqlite_close` 后，必须调用 `0x0C4E4719` 触发内存链表重载与提醒重注册，系统日历才能立即看到新日程。
