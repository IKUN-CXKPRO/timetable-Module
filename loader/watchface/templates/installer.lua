-- 课程表 安装器（Watchface Lua Loader）
--
-- 由 build.py 从模板生成，不要手改生成物。
--
-- 与 Chaos 同一套路：安装器只负责把模块和图标摆到 /data，insmod 之后向
-- /dev/timetable 发命令 —— 那时回调落在 UI 线程，应用登记才安全。
-- 不依赖任何第三方 Supervisor，也没有 CPC2/回执协议。
--
-- 流程：解析固件 -> mkdir -> 写模块与图标(逐字节回读) -> rmmod/insmod ->
--       写 'R' 命令 -> 读状态 -> 显示结果

-- @CONFIG@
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
if not identity then version = fallback_version() end
local target = version and CONFIG.targets[version]
local startup_error
if version and not target then
    startup_error = "不支持的固件：" .. tostring(version)
end

local width, height = lvgl.HOR_RES(), lvgl.VER_RES()
local rootbase = lvgl.Object(nil, {
    w = width, h = height, bg_color = 0x07111F,
    bg_opa = lvgl.OPA(100), border_width = 0,
})
local root = lvgl.Object(rootbase, {
    w = width, h = height, bg_color = 0x07111F, bg_opa = lvgl.OPA(100),
    border_width = 0, pad_all = 0, align = lvgl.ALIGN.CENTER,
})
rootbase:clear_flag(lvgl.FLAG.SCROLLABLE)
root:clear_flag(lvgl.FLAG.SCROLLABLE)
lvgl.Label(root, {
    text = CONFIG.title, text_color = 0xFFFFFF,
    text_font = lvgl.Font("MiSans-Regular", width < 300 and 18 or 24),
    w = width - 32, h = 48,
    align = { type = lvgl.ALIGN.TOP_MID, x_ofs = 0, y_ofs = 52 },
})
local status = lvgl.Label(root, {
    text = "准备安装...", text_color = 0xBFD9FF,
    text_font = lvgl.Font("MiSans-Regular", width < 300 and 14 or 18),
    w = width - 32, h = height - 146,
    align = { type = lvgl.ALIGN.TOP_MID, x_ofs = 0, y_ofs = 106 },
})
local function fail(message)
    status:set { text = "安装失败\n" .. tostring(message), text_color = 0xFF9A9A }
end
if startup_error then fail(startup_error); return end

local runner, current
local function checkpoint(text) runner.checkpoint(text) end
local function check(ok, message) if not ok then error(message, 0) end end

local function write_file(path, data)
    local f = io.open(path, "wb")
    check(f, "无法打开：" .. path)
    local ok, result = pcall(f.write, f, data)
    local closed, close_result = pcall(f.close, f)
    check(ok and result and (type(result) ~= "number" or result == #data)
        and closed and close_result, "写入失败：" .. path)
end

local function stage_file(name, data)
    local path = CONFIG.data_dir .. "/" .. name
    checkpoint("写入：" .. name)
    write_file(path, data)
    checkpoint("回读校验：" .. name)
    check(read_all(path) == data, "暂存文件校验失败：" .. name)
    return path
end

local function install()
    checkpoint("准备安装目录")
    check(type(execute) == "function", "此固件没有 os.execute，无法加载模块")
    execute("mkdir -p " .. CONFIG.data_dir)

    checkpoint("读取课程表模块")
    local module = read_all(SCRIPT_PATH .. target.module)
    check(type(module) == "string" and #module >= 512 and #module <= CONFIG.max_size
        and module:sub(1, 4) == "\127ELF"
        and module:byte(5) == 1 and module:byte(6) == 1 and module:byte(7) == 1
        and module:sub(17, 18) == "\1\0" and module:sub(19, 20) == "\40\0",
        "安装包内的模块不是 ELF32 可重定位 ARM 对象")

    checkpoint("读取应用图标")
    local icon = read_all(SCRIPT_PATH .. target.icon)
    check(type(icon) == "string" and #icon >= 13 and icon:byte(1) == 0x19
        and #icon == 12 + u16(icon, 6) * u16(icon, 8), "安装包缺少有效图标")

    local module_path = stage_file(CONFIG.token .. ".ko", module)
    stage_file(CONFIG.icon_name, icon)

    -- 先卸掉旧实例：insmod 对已加载的模块名会直接失败
    checkpoint("卸载旧实例")
    execute("rmmod " .. CONFIG.token)

    checkpoint("加载课程表模块")
    local loaded = execute("insmod " .. module_path .. " " .. CONFIG.token)
    check(loaded == true or loaded == 0, "insmod 失败")
    local node = io.open(CONFIG.device, "rb")
    check(node, "模块已加载但没有 " .. CONFIG.device)
    node:close()

    -- 这一步的回调落在 UI 线程：应用登记与桌面图标都在里面做
    checkpoint("登记原生应用")
    local dev = io.open(CONFIG.device, "wb")
    check(dev, "无法打开 " .. CONFIG.device)
    local wrote, result = pcall(dev.write, dev, CONFIG.cmd_register)
    pcall(dev.close, dev)
    check(wrote and result and (type(result) ~= "number" or result == 1), "命令写入失败")

    checkpoint("读取结果")
    dev = io.open(CONFIG.device, "rb")
    check(dev, "无法读取模块状态")
    local raw = dev:read(16)
    dev:close()
    check(type(raw) == "string" and #raw == 16, "状态长度不足")
    check(u32(raw, 0) == CONFIG.status_magic, "状态魔数不匹配")
    local code = u32(raw, 4)
    local app_id = u32(raw, 8)
    local phase = u32(raw, 12)
    check(code == 0, string.format("登记失败 code=%d phase=%d", code, phase))

    return "安装完成！\n\n已在应用列表加入「课程表」\napp_id=" .. tostring(app_id)
        .. "\n\n重启手环后会消失，重新运行本安装器即可。"
end

local sequence = 0
runner = progress.new(lvgl, function(text)
    current, sequence = text, sequence + 1
    status:set { text = "步骤 " .. sequence .. "\n" .. text, text_color = 0xBFD9FF }
end, function(ok, message)
    if ok then status:set { text = message, text_color = 0x8FF0A4 }
    else fail(tostring(current) .. "\n" .. tostring(message)) end
end)
if lvgl.EVENT.DELETE then rootbase:onevent(lvgl.EVENT.DELETE, function() runner.cancel() end) end
local ok, message = runner.start(install)
if not ok then fail(message) end
