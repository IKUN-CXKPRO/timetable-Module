# q66 / 4.100.179

环间课程表的 Xiaomi Smart Band 11 目标。复用 `devices/q66`、`presentation/devices/q66`
以及现有业务、页面和日程后端；本次未修改 UI 源码或布局。

## 精确镜像与来源

- 构建：`user-4.100.179-cn-202609302100`。
- AP 大小：12,293,060 字节。
- SHA-256：`307adabe0ff61c77be73d045a8260e279cddd131c7a535a2678eb34199278a2b`。
- 本地输入：`/Users/ikun_cxkpro/Projects/固件修改/11/4.100.179/out/full_unpack/bin/vela_ap.bin`。
- 基础绑定、加载器、字体样式和同步入口来自 Canopus 的精确
  `targets/xiaomi-band-11-4.100.179/`；针对设备注册、文件操作、对象创建、日程刷新
  和通知上下文核对原生指令。没有按全局偏移迁移 `.188` 地址。
- `symbols/*.json` 保存当前目标的入口指纹和关键指令证据。Canopus 为 AGPL-3.0-only，
  来源登记在 `third_party/SOURCES.md`。构建不依赖 Research 或原始 AP。

## ABI 差异

| 接口 | 本目标的约定 |
| --- | --- |
| `register_driver` | `(path, fops, priv)`，没有 mode；第三参数为 0 |
| `unregister_driver` | 原生 inode 注销入口 `0x0c338b0b`；未采用参考符号表中误标的对象清理函数 |
| `lv_obj_create` | 单参数入口 `0x0c382ff1`，会先清空 r1；不使用需要 style-list 的双参数入口 |
| app / page 描述符 | 80 / 120 字节；字段偏移在 `firmware.h`，沿用已核对的 q66 布局 |
| 同步 RX | 五参数 `(handle, channel, opcode, payload, length)`，直接数据指针，`L2_RX_BUFFERED=0` |
| SAR MTU | connection +0x52；原生发送入口 `0x0c98ca84` 的 `ldrh.w` 确认，不能沿用 .188 的 +0x6c |
| libuv 定时器 | 88 字节；UI 与蓝牙分别使用各自 owner loop |
| 文件接口 | `rename=0x0c33d765` 为实际重命名；`lseek` 使用 AAPCS 64 位偏移；stat 为 104 字节，mode +8 / size +32 |
| 日程缓存 | item 36 字节；扩展节点 alarm id +40 / enabled +48；按原生路径更新模型、发布 `0x001b0001` 并刷新 UI |
| 通知 | message 96 字节；reminder +88 / context +92；消费者读取 context +13，使用 16 字节持久上下文 |

`.188` 的 RX 为六参数缓冲 ABI，通知需要 24 字节上下文；两个固件不能混用头文件或产物。
连接探针按原生 SAR 字段初始化 MTU，并执行固件读取指令，避免错误偏移在测试中被同样的配置掩盖；
读取 `.188` 的 +0x6c 可复现 HELLO 返回状态 12（不支持）。
同步仍需在设备上主动点击“接收课表”，手机使用现有环间课程表同步插件和 `TimetableConnect` 协议。

## 构建和验证

```bash
python3 build.py --target q66-4.100.179
python3 verification/check_artifacts.py q66-4.100.179

# Python 需安装 unicorn、pyelftools；下列 AP 必须是上述精确镜像。
python3 verification/check_q66_connect_abi.py --target q66-4.100.179 /path/to/vela_ap.bin
python3 verification/probe_q66_entry.py --target q66-4.100.179 /path/to/vela_ap.bin
python3 verification/probe_q66_ui_create.py --target q66-4.100.179 /path/to/vela_ap.bin
python3 verification/probe_phone_sync.py --target q66-4.100.179 /path/to/vela_ap.bin
python3 verification/probe_q66_storage.py --target q66-4.100.179 /path/to/vela_ap.bin
python3 verification/probe_notifications.py --target q66-4.100.179 /path/to/vela_ap.bin
```

以上检查已通过：ARM 注册接口与对象工厂、接收开关和取消/重开、协议握手和重试、JSON 事务提交、
生产 UnQLite 批量写入/追加/重开/读回、原生 nanopb 缓存替换与日程刷新、通知深拷贝和成功/失败/取消消息。

探针执行生产 ARM 代码与选定固件函数，堆、文件/挂载操作、时钟、无线、系统事件投递和显示等为显式接缝。
不代表蓝牙、闪存或 UI 的完整实机运行。尚未真机验证，产物状态保持 `NOT_PROBED`。

输出：`dist/q66-4.100.179/timetable-q66-4.100.179.elf`、`timetable-q66-4.100.179.ko`、`timetable-installer.bin`。
已有模块驻留时，先重启设备，再安装本目标的新版安装包。
