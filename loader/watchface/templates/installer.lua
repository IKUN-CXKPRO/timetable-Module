-- 课程表 安装器（Watchface Lua Loader）
--
-- 由 toolchain 的 build.py 从模板生成，不要手改生成物。
-- 流程：解析固件 -> 载入 Canopus Supervisor -> 准备图标 -> 注册管理器 ->
--       暂存课程表模块与回执 -> CPC2 INSTALL -> ENABLE -> RESTORE -> 注册页面。
--
-- 每个步骤独占一个 LuaLVGL 定时器 tick，绝不在事件循环里忙等。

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

-- 设备族差异：ENDPOINT / REPLY_SIZE / SUPERVISOR_MISSING / BUILD_PROPERTY /
-- fallback_identity() / prepare_inbox(checkpoint) / failure_detail(response, exchange)
-- @DEVICE@

local DEVICE_VERSION = device_firmware_version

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
local build = BUILD_PROPERTY and properties[BUILD_PROPERTY]
if not identity then version, build = fallback_identity() end
local target = version and CONFIG.targets[version]
local startup_error
if version and (not target or (target.build and build ~= nil and build ~= target.build)) then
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

local runner, current, request_id
local function checkpoint(text) runner.checkpoint(text) end
local function check(ok, message) if not ok then error(message, 0) end end
local function fixed(data, off, size) return data:sub(off + 1, off + size):match("^[^%z]*") end
local function hex(data) return (data:gsub(".", function(c) return string.format("%02x", c:byte()) end)) end

local function write_file(path, data)
    local f = io.open(path, "wb")
    check(f, "无法打开：" .. path)
    local ok, result = pcall(f.write, f, data)
    local closed, close_result = pcall(f.close, f)
    check(ok and result and (type(result) ~= "number" or result == #data)
        and closed and close_result, "写入失败：" .. path)
end

-- CPC2 一次请求 + 一次回复必须同步完成：Supervisor 的应答信箱是共享的。
-- 请求与结果之间不允许让出事件循环。
local function device_exchange(request, size)
    local f = io.open(ENDPOINT, "wb")
    check(f, SUPERVISOR_MISSING)
    local ok, result, message = pcall(f.write, f, request)
    pcall(f.close, f)
    check(ok and result and (type(result) ~= "number" or result == #request),
        message or "Supervisor write failed")
    f = io.open(ENDPOINT, "rb")
    check(f, "Cannot read supervisor response")
    local read_ok, response = pcall(f.read, f, size)
    pcall(f.close, f)
    check(read_ok and type(response) == "string" and #response == size,
        "Invalid supervisor response")
    return response
end

local CMD_INSTALL, CMD_ENABLE, CMD_NATIVE_STAGE, CMD_RESTORE = 2, 3, 13, 14
local RESULT_COMPLETED, RESULT_REBOOT_REQUIRED = 5, 8

-- 一次 CPC2 往返。payload 原样跟随 36 字节头；命令与载荷格式必须匹配
-- Supervisor 的校验：INSTALL/ENABLE 收模块 id（NUL 结尾），NATIVE_STAGE 收 u32，
-- RESTORE_AFTER_BOOT 不允许带载荷。
local function call(command, payload)
    request_id = (request_id or 0) + 1
    local frame = string.pack("<I4I2I2I2I2I4I4I4I4I4I4",
        0x43504332, 36, 1, 2, 0, 36 + #payload, command, request_id, 0, 0, #payload) .. payload
    local response = device_exchange(frame, 36)
    check(u32(response, 0) == 0x43504332 and u16(response, 4) == 36
        and u16(response, 6) == 2 and u16(response, 8) == 2
        and u32(response, 12) == 36 and u32(response, 16) == command
        and u32(response, 24) == 0 and u32(response, 32) == 0,
        "Invalid supervisor response")
    return u32(response, 28), response
end

local function call_stage(stage) return call(CMD_NATIVE_STAGE, string.pack("<I4", stage)) end
local function call_token(command) return call(command, CONFIG.token .. "\0") end

-- 步骤 1：环境。Supervisor 未常驻时用安装包自带的镜像 insmod 一次。
local function ensure_supervisor()
    checkpoint("检查 Canopus 运行环境")
    local present = io.open(ENDPOINT, "rb")
    if present then present:close(); return end
    check(type(execute) == "function", SUPERVISOR_MISSING)
    local image = read_all(SCRIPT_PATH .. target.supervisor)
    check(type(image) == "string" and #image > 512 and image:sub(1, 4) == "\127ELF"
        and image:byte(5) == 1 and image:byte(6) == 1 and image:byte(7) == 1
        and image:sub(17, 18) == "\1\0" and image:sub(19, 20) == "\40\0",
        "安装包缺少匹配本固件的 Supervisor")
    checkpoint("载入 Canopus 运行环境")
    execute("insmod '" .. SCRIPT_PATH .. target.supervisor .. "' canopus_supervisor")
    present = io.open(ENDPOINT, "rb")
    check(present, "Supervisor 载入失败，请重启手环后重试")
    present:close()
end

-- 步骤 2：管理器内核应用，必须最先就位（否则模块出问题就没有管理入口）。
local function stage_manager_icon()
    checkpoint("准备管理器图标")
    local icon = read_all(SCRIPT_PATH .. CONFIG.manager_icon)
    check(type(icon) == "string" and #icon >= 13 and icon:byte(1) == 0x19,
        "安装包缺少管理器图标")
    check(#icon == 12 + u16(icon, 6) * u16(icon, 8), "管理器图标尺寸不匹配")
    prepare_inbox(checkpoint)
    write_file("/data/canopus/manager_icon.bin", icon)
    check(read_all("/data/canopus/manager_icon.bin") == icon, "管理器图标写入校验失败")
end

-- 步骤 3：暂存课程表模块。安装包里的资源和回执必须先逐字节校验。
local function stage_module()
    checkpoint("读取课程表模块与回执")
    local stem = SCRIPT_PATH .. CONFIG.stem .. "-" .. target.id
    local receipt, module = read_all(stem .. ".cmi.bin"), read_all(stem .. ".bin")
    checkpoint("校验固件与模块配对")
    check(type(receipt) == "string" and #receipt == 176
        and u32(receipt, 0) == 0x32494D43 and u32(receipt, 4) == 2
        and u32(receipt, 8) == 176 and fixed(receipt, 32, 32) == CONFIG.token
        and fixed(receipt, 64, 48) == target.id
        and hex(receipt:sub(113, 144)) == target.firmware,
        "回执与当前固件不匹配")
    check(type(module) == "string" and #module >= 512 and #module <= CONFIG.max_size
        and module:sub(1, 7) == "\127ELF\1\1\1"
        and u16(module, 16) == 1 and u16(module, 18) == 40,
        "课程表模块不是可重定位 ARM ELF")
    check(u32(receipt, 24) == #module, "回执记录的长度与模块不一致")

    -- 应用图标由安装器提供，模块只引用固定路径。
    local icon = read_all(SCRIPT_PATH .. target.icon)
    check(type(icon) == "string" and #icon >= 13 and icon:byte(1) == 0x19
        and #icon == 12 + u16(icon, 6) * u16(icon, 8), "安装包缺少课程表图标")

    local payloads = {
        { "inbox/" .. CONFIG.token .. ".cmi.next", receipt },
        { "inbox/" .. CONFIG.token .. ".ko.next", module },
    }
    for _, item in ipairs(payloads) do
        local path = "/data/canopus/" .. item[1]
        checkpoint("写入：" .. item[1])
        write_file(path, item[2])
        checkpoint("回读校验：" .. item[1])
        check(read_all(path) == item[2], "暂存文件校验失败")
    end
    write_file("/data/canopus/" .. target.icon, icon)
    check(read_all("/data/canopus/" .. target.icon) == icon, "课程表图标写入校验失败")
end

local function install()
    ensure_supervisor()

    checkpoint("注册管理器应用")
    call_stage(0)
    checkpoint("发布管理器入口")
    call_stage(2)

    stage_manager_icon()
    stage_module()

    checkpoint("提交模块安装请求")
    local result = call_token(CMD_INSTALL)
    if result ~= RESULT_COMPLETED and result ~= RESULT_REBOOT_REQUIRED then
        error("Supervisor 返回 " .. tostring(result) .. failure_detail(nil, device_exchange), 0)
    end

    if result == RESULT_REBOOT_REQUIRED then
        return "已提交更新，重启后生效。\n\n重启手环后课程表将出现在应用列表。"
    end

    checkpoint("启用课程表模块")
    local enabled = call_token(CMD_ENABLE)
    -- 已是启用状态等非零返回不影响后续激活尝试。
    print("[timetable-installer] enable result: " .. tostring(enabled))

    checkpoint("加载课程表")
    call(CMD_RESTORE, "")
    checkpoint("注册课程表页面")
    call_stage(1)
    checkpoint("更新应用列表")
    call_stage(2)

    return "安装完成！\n\n请在应用列表打开「课程表」。\n若未出现，重启手环后再试。"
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
