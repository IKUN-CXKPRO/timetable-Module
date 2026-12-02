# O66 / 小米手环 10 / 3.1.28

目标：`o66-3.1.28`，模块版本 `1.0.1`。复用现有 O66 3.1.33 页面、字体处理、
日期/时间列表选择、同步、日程刷新和通知实现，UI 不另建一套；布局仍为 Q66 的 212×520。

## 精确固件

- AP：`/Users/ikun_cxkpro/Projects/固件修改/10/3.1.28/out/full_unpack/bin/vela_ap.bin`
- 大小：7,515,648 字节。
- SHA-256：`fb726472416e99ba11d1c20ce8f0d4f0831a6e9a673d63bb5918e2c3921d8845`。
- 版本：`3.1.28`；Build：`9d8f394:nx_bestbsp_ap`。
- XIP 基址：`0x0c0a0000`，只读别名 `+0x20000000`。
- ROM 版本位于 `0x0c64d7ad`，以换行结束；关于页有界读取，不直接当 NUL 字符串。

用户目录更正后的 AP 与本地 MC 研究缓存、Canopus 精确目标记录一致。
此前该目录中的 `af2e49…` 升级包实际为 3.1.16，未用于此目标。
补充核对的 `03ac3e2b…` 完整包 AP 也具有上述哈希。普通构建不依赖这些本地缓存。

## ABI 与复用来源

MC 的 `body-matches.json` 提供 3.1.28→3.1.33 完整函数对应记录；Canopus 的精确目标
提供应用、L2、通知和加载器线索。候选或错名接口按实际 AP 调用点修正，所有绑定独立存放。
Canopus 旧目标的 LVGL v8 标注与其后续通知证据冲突；本镜像实际使用 O66 v9 的
对象布局、样式属性和图片头，未套用 N67 的 v8 转换器。

| 部分 | 3.1.28 约定 |
| --- | --- |
| 应用/页面 | app64 / page116，名称回调 +28；三参数 register_driver，inode fops +16 / private +24 |
| 对象构造 | 安全单参数包装 `0xc22d6ab`，先清 r1，再调用原生对象工厂 |
| 卡片 | 原生 list item，标题 +0x5c、副标题 +0x60；只允许页面上下滚动 |
| 字体/图标 | 本机托管 MiSans 字体；v9 图标，不读取 P67 固定样式表 |
| Connect | 五参数 RX，connection MTU +0x52；connection list `0x20092620`；owner `0x200a2b80` / BT `0x2009cea0` |
| VFS | open/read/write/rename/stat 等独立地址；stat size +24，64 位 lseek，挂载 rename +0x5c / stat +0x60 |
| 日程 | PB item28，原生链表 payload48，alarm ID +32 / enabled +40；提交后刷新缓存、提醒、事件与日程 UI |
| 通知 | 原生插入 `0xc52dad1`；消息88、reminder +80 / context +84；16 字节持久上下文，事件31 |
| 加载 | O66 Lua 持有工作区 → stage1 Kmem → bootstrap → Umem ELF；保留原有版本校验 |

O66 bootstrap 的 Thumb 分支重定位复用项目已内嵌的 Canopus ARM 原语，保留可执行节、
Thumb 目标与范围检查；两版 O66 共用该修正，并通过完整加载链探针回归。

`symbols/native.json`、`connect.json`、`calendar.json`、`notification.json` 保存原生入口指纹及字段证据。
`probe-addresses.json` 仅供共用回归脚本选择各自精确固件的测试接缝，不重写镜像或生产 ELF。

## 构建和交付

```bash
python3 build.py --target o66-3.1.28
python3 verification/check_artifacts.py o66-3.1.28

# O66 全部已登记固件，一个安装包
python3 build.py --device o66 --universal
python3 verification/check_artifacts.py o66
```

独立包：`dist/o66-3.1.28/timetable-installer.bin`。
模块：`timetable-o66-3.1.28.elf`（KO 为相同内容的兼容副本）。
双版本包：`dist/o66/timetable-o66-installer.bin`，支持 3.1.28 / 3.1.33。
Lua 从模块名解析固件，分别配对对应的 ELF、stage1 和 bootstrap；未知/缺失版本不注入。
已有模块驻留时，更新前先重启设备。

## 验证范围

```bash
python3 verification/check_o66_abi.py /path/to/vela_ap.bin
# 需要 Unicorn、pyelftools：
python3 verification/probe_o66_launch.py --target o66-3.1.28 /path/to/vela_ap.bin
python3 verification/probe_phone_sync.py --target o66-3.1.28 /path/to/vela_ap.bin
python3 verification/probe_q66_storage.py --target o66-3.1.28 /path/to/vela_ap.bin
python3 verification/probe_notifications.py --target o66-3.1.28 /path/to/vela_ap.bin
python3 verification/probe_o66_loader.py --target o66-3.1.28 /path/to/vela_ap.bin
# 需要 lupa，执行容器实际 main.lua：
python3 verification/test_universal_installer.py dist/o66/timetable-o66-installer.bin
```

检查覆盖精确镜像哈希、81 个函数入口指纹、原生字段见证、首次/重复首页创建、ROM 版本显示、
接收门控与取消重开、原生会话/MTU/加密包装、JSON 原子提交、生产 UnQLite 和 PB 读回、
日程缓存/提醒/UI 刷新及失败保留缓存、原生通知深拷贝和上下文寿命。

加载链探针执行生产 stage1→bootstrap→实际 ELF 重定位→模块构造器→原生设备节点注册，
并检查临时分配清理、映像保留及错误版本拒绝。MPU/cache、MMIO、堆、VFS 和 inode 分配为
显式模拟接缝；不能据此宣称原生硬件缓存/MPU 已验证。直接混跑这些硬件例程的 Unicorn
实验未作为通过结果。其余探针也有 GUI/字体/无线/系统事件等接缝。
**没有完成真机注入、界面显示和 BLE 联调，产物保持 `NOT_PROBED`。**
