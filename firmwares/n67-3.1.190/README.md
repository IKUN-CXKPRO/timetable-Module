# N67（小米手环 9 Pro）/ 3.1.190

精确 AP：7,775,288 字节，SHA-256
`3e264bc267431ec71843cc7c2e4acd928b9280ea39ee1cd888636adcebabf82f`。
构建：`CONBINE_LTALM054_T1190_09161923_release_6006`，ROM 基址 `0x0c080000`。
用户提供镜像位于 `固件修改/9p/out190_miwear.watch.n67cn_v3.1.190_full_77174e6a/extracted/data/ota/app/vela_ap.bin`。

设备配置独立放在 `devices/n67`。屏幕为 336×480，通过 `presentation_device="10pro"`
直接复用 10 Pro 的布局和同一套业务页面。没有复制另一份课程表项目。

## 接口与来源

基础 ABI、Symbol、通知和 L2 证据复用 Canopus 精确目标；采用 Minecraft N67 已更正的
LVGL 原语、页面和桌面入口，避免原始移植包中部分错名/未解析的高层 UI 符号。

| 部分 | N67 约定 |
| --- | --- |
| 设备节点 | 三参数 register_driver；字符类型 1，fops +16 / private +28 |
| 应用与页面 | 60 字节 app，名称回调 +28；112 字节 page，signal +48 / create +72 / resume +76 |
| UI | LVGL v8；事件码为 +8 的低 7 位，user data +12；复用 MC 属性/颜色映射，字体在标签构造前继承 |
| 时间/日期 | 复用 10 Pro 滚轮页面；使用 N67 原生 zoom picker，visible rows +0x2d8 / mode +0x2da；确认按钮、遮罩路径映射到 N67 系统资源 |
| 图标 | 由同一图标生成 v8 TRUE_COLOR_ALPHA：4 字节头 + BGRA8888，96×96 |
| 同步 | 五参数直接 RX；原生 SAR MTU 在 connection +0x4a；两个 owner loop / 88 字节定时器 |
| 文件 | 使用实际 rename；64 位 lseek；stat 的 mode +8 / size +24 |
| 日程 | 原生 nanopb item 28 字节，运行时 list payload 48 字节，alarm id +32 / enabled +40；写库后替换缓存、更新提醒、发事件并刷新日程页 |
| 通知 | 88 字节，reminder +80 / context +84，16 字节持久上下文，原生事件 29 |

`native_ui.c` 只转换 ABI、系统资源路径和本机控件；日期/时间仍由共享页面处理。
桌面添加后发布系统布局变更事件，保留原桌面顺序。同步沿用 `TimetableConnect` 与现有手机插件，
默认未接收，点击“接收课表”后才开放。

## 加载器

复用 MC N67 的 Canopus stage1/stage2 + ELF 重定位核心，保留 REL32=3 修正。
Lua 闭包持有工作区，校验真实 Lua 对象后才写入；不写固定 SRAM 空隙。
stage1 配对使用 Kmem 分配/释放，stage2 从 Umem 加载模块，发布缓存后执行构造器；临时分配和 MPU 区域会清理。
模块自行注册 `/dev/timetable`，安装器在 UI 线程发送 `R` 注册应用。

安装器只读取 ROM 版本字符串并检查其为 `3.1.190`，不匹配构建字符串或入口指令；不依赖仅含屏幕属性的 build.prop。
版本读取前先创建数据目录，保证首次安装时 shell 读回文件可以写入。
已有模块驻留时先重启，再安装新版。当前无运行中释放整个自定义加载映像的路径。
构建不依赖 Research 或原始镜像。

## 构建与验证

```bash
python3 build.py --target n67-3.1.190
python3 verification/check_artifacts.py n67-3.1.190
python3 verification/check_n67_abi.py /path/to/vela_ap.bin
# 以下需要 unicorn、pyelftools：
python3 verification/probe_n67.py /path/to/vela_ap.bin
python3 verification/probe_phone_sync.py --target n67-3.1.190 /path/to/vela_ap.bin
python3 verification/probe_q66_storage.py --target n67-3.1.190 /path/to/vela_ap.bin
python3 verification/probe_notifications.py --target n67-3.1.190 /path/to/vela_ap.bin
# 需要 lupa；按容器实际入口执行 Lua，检查初始安装页面（LVGL 为测试接缝）：
python3 verification/test_n67_installer_entry.py
```

已通过：实际 stage1→stage2→本模块构造器→原生设备节点/应用/12 页注册；重复注册与桌面刷新；
共享时间/日期页的原生滚轮范围、选中值、取值与确认写回；插件握手、接收/取消/重开、重试与卸载准备；
JSON 提交，生产 UnQLite 批量写入/追加/重开/读回，原生日程缓存与提醒刷新，成功/失败/取消通知深拷贝。

这些是精确固件指令和生产 ARM 代码的探针检查。堆、VFS/挂载、GUI 分配/布局、虚拟列表 viewport、
字体/图片引擎、无线及系统事件显示等是显式接缝，不能视为完整模拟器或真机显示结果。
**尚未真机验证，device_status 保持 NOT_PROBED。**

表盘入口按资源名称解析到 `main.lua`。分阶段资源排在前面时，不能固定使用资源 0，
否则会执行只返回机器码表的 `stage1.bin`，不创建安装界面。
构建回读和产物检查均验证入口；Lua 回归从容器实际入口执行，检查标题、状态、按钮和事件绑定。

输出：`dist/n67-3.1.190/timetable.elf`、`timetable.ko`、`timetable-installer.bin`。
