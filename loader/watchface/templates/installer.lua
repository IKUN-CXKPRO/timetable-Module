-- 环间课程表 安装器（Watchface Lua Loader）
--
-- 由 build.py 从模板生成，不要手改生成物。
-- 版式与交互遵循 Minecraft 安装器规范（标题 / 状态 / 单按钮 + 进度协程），
-- 配色换成本项目的深蓝 + 蓝按钮。
--
-- 与 Chaos 同一套路：安装器只负责把模块和图标摆到 /data，insmod 之后向
-- /dev/timetable 发命令 —— 那时回调落在 UI 线程，应用登记才安全。
-- 不依赖任何第三方 Supervisor。

-- @CONFIG@
-- @UI@
-- @PROGRESS@

local lvgl = require("lvgl")

local function read_all(path)
    local f = io.open(path, "rb")
    if not f then return nil end
    local ok, data = pcall(f.read, f, "*a")
    local closed, result = pcall(f.close, f)
    if not ok or not closed or not result then return nil end
    return data
end

local function u16(data, off) return string.unpack("<I2", data, off + 1) end
local function u32(data, off) return string.unpack("<I4", data, off + 1) end

-- 设备族差异：BUILD_PROPERTY / fallback_version() / execute
-- @DEVICE@

local properties = {}
local identity = read_all("/etc/build.prop")
local identity_invalid = false
if identity then
    for line in (identity .. "\n"):gmatch("([^\n]*)\n") do
        local k, v = line:gsub("\r$", ""):match("^([^=]+)=(.*)$")
        if k then
            if properties[k] ~= nil then identity_invalid = true end
            properties[k] = v
        end
    end
end
local version = not identity_invalid and properties["ro.build.version"]
if not version and not identity_invalid then version = fallback_version() end
local targets = {}
for _, candidate in pairs(CONFIG.targets) do
    local _, firmware = module_catalog.parse(candidate.module)
    if not firmware or targets[firmware] then error("模块名称或固件版本重复", 0) end
    targets[firmware] = candidate
end
local target = version and targets[version]
local startup_error
if version and not target then
    startup_error = "不支持的固件：" .. tostring(version)
end
local ready = (target ~= nil) and (type(execute) == "function")
if not ready and not startup_error then
    startup_error = "此固件没有 os.execute，无法加载模块"
end

local options = installer_ui.install_options(CONFIG.device_name, version, ready, startup_error, CONFIG.supported_versions)
local view = installer_ui.new(lvgl, options)
local busy = false

local function write_file(path, data)
    local f = io.open(path, "wb")
    if not f then error("无法打开：" .. path, 0) end
    local ok, result = pcall(f.write, f, data)
    local closed, close_result = pcall(f.close, f)
    if not ok or not result or (type(result) == "number" and result ~= #data)
        or not closed or not close_result then
        error("写入失败：" .. path, 0)
    end
end

local function stage_file(name, data, checkpoint)
    local path = CONFIG.data_dir .. "/" .. name
    checkpoint("写入：" .. name)
    write_file(path, data)
    checkpoint("回读校验：" .. name)
    if read_all(path) ~= data then error("暂存文件校验失败：" .. name, 0) end
    return path
end

local function install(runner)
    runner.checkpoint("准备安装目录")
    execute("mkdir -p " .. CONFIG.data_dir)

    runner.checkpoint("读取环间课程表模块")
    local module = read_all(SCRIPT_PATH .. target.module)
    if type(module) ~= "string" or #module < 512
        or module:sub(1, 4) ~= "\127ELF"
        or module:byte(5) ~= 1 or module:byte(6) ~= 1 or module:byte(7) ~= 1
        or module:sub(17, 18) ~= "\1\0" or module:sub(19, 20) ~= "\40\0" then
        error("安装包内的模块不是 ELF32 可重定位 ARM 对象", 0)
    end

    runner.checkpoint("读取应用图标")
    local icon = read_all(SCRIPT_PATH .. target.icon)
    if type(icon) ~= "string" or #icon < 13 or icon:byte(1) ~= 0x19
        or #icon ~= 12 + u16(icon, 6) * u16(icon, 8) then
        error("安装包缺少有效图标", 0)
    end

    local module_path = stage_file(target.module, module, runner.checkpoint)
    stage_file(CONFIG.icon_name, icon, runner.checkpoint)

    runner.checkpoint("停止旧同步连接")
    local old = io.open(CONFIG.device, "rb")
    if old then
        old:close()
        local stopped = false
        for attempt = 1, 50 do
            local command = io.open(CONFIG.device, "wb")
            if not command then error("无法停止旧模块", 0) end
            command:write("U")
            command:close()
            runner.checkpoint("等待旧同步连接结束")
            local state = io.open(CONFIG.device, "rb")
            local status = state and state:read(16)
            if state then state:close() end
            if status and #status >= 16 then
                local code, phase = u32(status, 4), u32(status, 12)
                if phase == 2 and code == 0xfffffffc then
                    -- Older pages retained UI timers and cannot acknowledge teardown.
                    error("旧版本不支持安全退出，请重启设备后安装", 0)
                end
                if phase == 0x55 and code == 0 then
                    stopped = true
                    break
                end
            end
        end
        if not stopped then error("旧同步连接仍在使用，请重启设备后安装", 0) end
    end
    runner.checkpoint("卸载旧实例")
    execute("rmmod " .. CONFIG.token)
    local still_loaded = io.open(CONFIG.device, "rb")
    if still_loaded then still_loaded:close(); error("旧模块未卸载，请重启后安装", 0) end

    runner.checkpoint("正在加载环间课程表")
    local loaded = execute("insmod " .. module_path .. " " .. CONFIG.token)
    if not (loaded == true or loaded == 0) then error("insmod 失败", 0) end
    local node = io.open(CONFIG.device, "rb")
    if not node then error("模块已加载但没有 " .. CONFIG.device, 0) end
    node:close()

    -- 这一步的回调落在 UI 线程：应用登记与桌面图标都在里面做
    runner.checkpoint("正在添加应用\n请稍候")
    local dev = io.open(CONFIG.device, "wb")
    if not dev then error("无法打开 " .. CONFIG.device, 0) end
    local wrote, result = pcall(dev.write, dev, CONFIG.cmd_register)
    pcall(dev.close, dev)
    if not wrote or not result or (type(result) == "number" and result ~= 1) then
        error("命令写入失败", 0)
    end

    runner.checkpoint("读取登记结果")
    dev = io.open(CONFIG.device, "rb")
    if not dev then error("无法读取模块状态", 0) end
    local raw = dev:read(16)
    dev:close()
    if type(raw) ~= "string" or #raw ~= 16 then error("状态长度不足", 0) end
    if u32(raw, 0) ~= CONFIG.status_magic then error("状态魔数不匹配", 0) end
    local code, app_id, phase = u32(raw, 4), u32(raw, 8), u32(raw, 12)
    if code ~= 0 then
        error(string.format("登记失败\n错误码：%d（阶段 %d）", code, phase), 0)
    end

    return "安装完成\n请前往应用列表\n打开「环间课程表」\napp_id=" .. tostring(app_id)
end

local runner = progress.new(lvgl, function(text)
    view:set_status(text)
end, function(ok, response)
    busy = false
    if ok then
        view:set_action("已安装", false)
        view:set_status(response)
    else
        view:set_action("重新安装", true)
        view:set_status("安装失败\n" .. tostring(response))
    end
end)

view:on_click(function()
    if busy then
        view:set_status("正在安装，请稍候")
        return
    end
    busy = true
    view:set_action("安装中…", false)
    local started, message = runner.start(function() return install(runner) end)
    if not started then
        busy = false
        view:set_action("重新安装", true)
        view:set_status("启动安装流程失败\n" .. tostring(message))
    end
end)

if lvgl.EVENT.DELETE then
    view.root:onevent(lvgl.EVENT.DELETE, function() runner.cancel() end)
end
