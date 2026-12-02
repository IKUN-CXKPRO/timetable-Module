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
