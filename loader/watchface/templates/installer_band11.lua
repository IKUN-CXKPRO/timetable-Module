-- 课程表 安装器（Band 11 / q66 Watchface Lua Loader）
--
-- 由 build.py 从模板生成，不要手改生成物。
-- Band 11 Lua 隐藏了 os.execute 并限制了 io.open，这里复用 Minecraft/Canopus
-- 已验证的 pmain 恢复 + Umem bootstrap.bin 自举流程，加载 ET_REL 后通过
-- /dev/timetable 在 UI 线程登记「课程表」应用。

-- @CONFIG@
-- @UI@
-- @PROGRESS@

local recovery = (function()
    local M = {}
    local STATE_KEY = "timetable.band11.execute_recovery.v1"

    local function address(fn)
        if type(fn) ~= "function" then return nil end
        local text = tostring(fn)
        local hex = text:match("^function:%s*0[xX](%x+)$")
            or text:match("^function:%s*(%x+)$")
        local value = hex and tonumber(hex, 16)
        return value and value - value % 2
    end

    local function read_identity(path)
        if type(io) ~= "table" or type(io.open) ~= "function" then return nil end
        local ok, file = pcall(io.open, path, "rb")
        if not ok or not file then return nil end
        local read_ok, content = pcall(file.read, file, 4097)
        local close_ok, closed = pcall(file.close, file)
        if not read_ok or not close_ok or not closed or
           type(content) ~= "string" or #content > 4096 then return nil end
        local properties = {}
        for line in (content .. "\n"):gmatch("([^\n]*)\n") do
            local key, value = line:gsub("\r$", ""):match("^([^=]+)=(.*)$")
            if key then
                if properties[key] ~= nil then return nil end
                properties[key] = value
            end
        end
        return properties
    end

    function M.select_profile(profiles)
        local properties = read_identity("/etc/build.prop")
        local profile = properties and profiles[properties["ro.build.version"]]
        if not profile then return nil, "不支持或无法读取固件版本" end
        if properties["ro.build.id"] ~= profile.firmware_build then
            return nil, "固件 Build 不匹配"
        end
        return profile
    end

    function M.recover(profile)
        local properties = read_identity(profile.identity_path)
        if not properties or properties["ro.build.version"] ~= profile.firmware_version
           or properties["ro.build.id"] ~= profile.firmware_build then
            return nil, "固件身份校验失败"
        end
        if _VERSION ~= profile.lua_version then return nil, "Lua 版本不匹配" end
        local D = debug
        if type(D) ~= "table" then return nil, "Lua debug 不可用" end
        for _, key in ipairs({"getinfo", "getlocal", "getregistry", "getmetatable", "setmetatable"}) do
            if type(D[key]) ~= "function" then return nil, "Lua debug 接口不完整" end
        end
        local old_os = os
        if type(old_os) ~= "table" then return nil, "OS 库不可用" end
        if type(old_os.execute) == "function" then
            if address(old_os.execute) ~= profile.os_execute then
                return nil, "os.execute 地址不匹配"
            end
            return old_os.execute, "Native execute available"
        end

        local registry = D.getregistry()
        if rawget(registry, STATE_KEY) then
            return nil, "请重新打开安装表盘再试"
        end
        local init, path, loop, root
        for level = 2, 32 do
            local info = D.getinfo(level, "fS")
            if not info then break end
            if info.what == "C" and address(info.func) == profile.pmain then
                init = info.func
                local _
                _, path = D.getlocal(level, 1)
                _, loop = D.getlocal(level, 2)
                _, root = D.getlocal(level, 3)
                break
            end
        end
        if not init then return nil, "未找到 pmain 栈帧" end
        local cached_root = false
        if type(path) == "string" and type(loop) == "userdata" and
           type(root) == "function" and address(root) == profile.pmain_error_handler then
            root = rawget(registry, "luavgl_key")
            if type(root) ~= "userdata" or type(D.getuservalue) ~= "function" or
               D.getmetatable(root) ~= nil then return nil, "Root 上下文不可用" end
            local valid, value, present = pcall(D.getuservalue, root, 1)
            if not valid then return nil, "Root 上下文异常" end
            local _, extra = D.getuservalue(root, 2)
            if not present or value ~= nil or extra then return nil, "Root 上下文异常" end
            cached_root = true
        end
        if type(path) ~= "string" or type(loop) ~= "userdata" or type(root) ~= "userdata" then
            return nil, "pmain 参数异常"
        end
        local loaded = rawget(registry, "_LOADED")
        if type(loaded) ~= "table" or rawget(loaded, "os") ~= old_os or
           D.getmetatable(loaded) ~= nil then return nil, "模块表异常" end
        if cached_root and not rawget(loaded, "lvgl") then
            return nil, "LVGL 未就绪"
        end

        local stop, saved = {}, nil
        rawset(registry, STATE_KEY, {status = "attempted"})
        D.setmetatable(loaded, {
            __newindex = function(t, key, value)
                if key == "os" then
                    if type(value) == "table" then saved = rawget(value, "execute") end
                    error(stop, 0)
                end
                rawset(t, key, value)
            end,
        })
        rawset(loaded, "os", nil)
        local old_dataman = rawget(registry, "dataman.meta")
        if cached_root then rawset(registry, "dataman.meta", nil) end
        local ok, err = pcall(init, path, loop, root)
        if cached_root then rawset(registry, "dataman.meta", old_dataman) end
        D.setmetatable(loaded, nil)
        rawset(loaded, "os", old_os)
        rawset(_G, "os", old_os)
        if ok or err ~= stop then return nil, "未能拦截 OS 初始化" end
        if address(saved) ~= profile.os_execute or D.getinfo(saved, "S").what ~= "C" then
            return nil, "恢复的 os.execute 地址不匹配"
        end
        rawset(old_os, "execute", saved)
        rawset(registry, STATE_KEY, {status = "recovered"})
        return saved, "Native execute restored"
    end
    return M
end)()

local native_loader = (function()
    local M = {}
    local owner
    local function address(value)
        local text = tostring(value)
        return tonumber(text:match("0[xX](%x+)$") or text:match(":%s*(%x+)$"), 16)
    end
    function M.crc32(data)
        local crc = 0xffffffff
        for i = 1, #data do
            crc = crc ~ data:byte(i)
            for _ = 1, 8 do crc = (crc >> 1) ~ (0xedb88320 & -(crc & 1)) end
        end
        return (~crc) & 0xffffffff
    end
    function M.release() owner = nil end
    function M.load(profile, resources, execute, checkpoint)
        local function check(ok, message) if not ok then error(message, 0) end end
        local function read(path)
            local f = io.open(path, "rb"); if not f then return nil end
            local d = f:read("*a"); f:close(); return d
        end
        local function write(path, data)
            local f = io.open(path, "wb"); check(f, "无法写入 " .. path)
            local ok = f:write(data); local closed = f:close(); check(ok and closed, "写入失败: " .. path)
        end
        local function run(command)
            local rc = execute(command)
            check(rc == true or rc == 0, "命令失败: " .. command)
        end
        local function word(p)
            local path = CONFIG.data_dir .. "/word.txt"
            run(string.format("mw %08x 4 > %s", p, path))
            local txt = read(path) or ""
            local value = txt:match("=%s*0[xX](%x+)") or txt:match("%-%>%s*0[xX](%x+)")
            check(value, "内存读取失败"); return tonumber(value, 16)
        end
        local function store(p, v) run(string.format("mw %08x=%08x", p, v)) end

        local function work()
            checkpoint("校验模块与加载器")
            local blob = read(resources .. "bootstrap.bin")
            local elf = read(resources .. profile.module_file)
            local icon = read(resources .. CONFIG.icon_name)
            check(blob and #blob == profile.bootstrap_size and M.crc32(blob) == profile.bootstrap_crc, "加载器校验失败")
            check(elf and #elf == profile.module_size and M.crc32(elf) == profile.module_crc, "模块校验失败")
            check(icon and #icon == profile.icon_size and M.crc32(icon) == profile.icon_crc, "图标校验失败")
            check(elf:sub(1, 7) == "\127ELF\1\1\1", "不是 ELF32 LE")

            checkpoint("写入模块与图标")
            execute("mkdir " .. CONFIG.data_dir)
            write(CONFIG.data_dir .. "/timetable.elf", elf)
            check(read(CONFIG.data_dir .. "/timetable.elf") == elf, "模块回读校验失败")
            write(CONFIG.data_dir .. "/" .. CONFIG.icon_name, icon)
            check(read(CONFIG.data_dir .. "/" .. CONFIG.icon_name) == icon, "图标回读校验失败")

            checkpoint("校验运行环境")
            check(word(profile.mpu_type_addr) == profile.mpu_type_expected and
                  word(profile.mair0_addr) == profile.mair0_expected, "MPU 配置不匹配")
            local heap = word(profile.umem_slot)
            check(heap == profile.umem_descriptor, "Umem 描述符不匹配")
            local lo, hi = word(heap + 0x1c), word(heap + 0x20)
            check(lo >= profile.mem_data_begin and hi > lo and hi <= profile.mem_data_end, "堆边界异常")
            local function owned(p, n) return p and p % 4 == 0 and p > lo and p + n <= hi end

            checkpoint("准备自举载荷")
            local payload = string.pack("<I4", 0x7ffffffe) .. string.rep("\0", 28) .. blob .. string.rep("\0", 32)
            owner = (function(value) return function() return value end end)(payload)
            payload = nil
            local upvalue = address(debug.upvalueid(owner, 1))
            check(owned(upvalue, 32), "Upvalue 不在 Umem 内")
            local value = word(upvalue + 8)
            check(value == upvalue + 16 and (word(value + 8) & 0xff) == 0x54, "UpVal 布局异常")
            local object = word(value)
            check(owned(object, #owner() + 17) and (word(object + 4) & 0xff) == 0x14 and word(object + 12) == #owner(), "TString 布局异常")
            local mailbox, code = object + 16, object + 48
            check(word(mailbox) == 0x7ffffffe and word(code) == string.unpack("<I4", blob), "载荷偏移异常")
            store(code + profile.mailbox_offset, mailbox)
            check(word(code + profile.mailbox_offset) == mailbox, "Mailbox 补丁失败")

            checkpoint("正在加载课程表")
            check((word(profile.icache_ctrl) & 1) == 1 and (word(profile.dcache_ctrl) & 1) == 1, "缓存未启用")
            for _, entry in ipairs({profile.cache_d_clean, profile.cache_barrier, profile.cache_i_invalidate, profile.cache_barrier}) do
                run(string.format("exec 0x%08x", entry))
            end
            local ok = execute(string.format("exec 0x%08x > %s/exec.txt",
                (code - profile.mem_code_alias_delta) | 1, CONFIG.data_dir))
            local result = word(mailbox)
            if result >= 0x80000000 then result = result - 0x100000000 end
            if result == -302 then
                error(string.format("加载器返回错误 -302\nctl=%08x ipsr=%08x\nmpu=%08x mair=%08x",
                    word(mailbox + 4), word(mailbox + 8), word(mailbox + 12), word(mailbox + 16)), 0)
            end
            check(result == 0, "加载器返回错误 " .. result)
            check(ok == true or ok == 0, "NSH exec 未完成")
        end

        local ok, result = pcall(work)
        owner = nil
        if not ok then error(result, 0) end
        return result
    end
    return M
end)()

local PROFILE = CONFIG.profile
local selected, profile_err = recovery.select_profile({[PROFILE.firmware_version] = PROFILE})
local recovery_ok, recovery_res, recovery_msg = false, profile_err, nil
if selected then
    recovery_ok, recovery_res, recovery_msg = pcall(recovery.recover, PROFILE)
end
local execute = recovery_ok and type(recovery_res) == "function" and recovery_res or nil
local control_open
if execute and type(debug.getupvalue) == "function" then
    local _, original = debug.getupvalue(io.open, 1)
    local addr = type(original) == "function" and (tostring(original):match("0[xX](%x+)$") or tostring(original):match(":%s*(%x+)$"))
    if addr and (tonumber(addr, 16) & ~1) == PROFILE.io_open then
        control_open = original
    end
end

local lvgl = require("lvgl")
local ready = (execute ~= nil) and (control_open ~= nil)
local options = installer_ui.install_options(CONFIG.device_name, PROFILE.firmware_version, ready, recovery_msg or recovery_res)
local view = installer_ui.new(lvgl, options)
local busy = false

local function u32(data, off) return string.unpack("<I4", data, off + 1) end

local function register_app(checkpoint)
    checkpoint("正在添加应用\n请稍候")
    local dev = control_open(CONFIG.device, "wb")
    if not dev then error("无法打开 " .. CONFIG.device, 0) end
    local wrote, result = pcall(dev.write, dev, CONFIG.cmd_register)
    pcall(dev.close, dev)
    if not wrote or not result then error("命令写入失败", 0) end

    dev = control_open(CONFIG.device, "rb")
    if not dev then error("无法读取安装状态", 0) end
    local ok, raw = pcall(dev.read, dev, 16)
    pcall(dev.close, dev)
    if not ok or type(raw) ~= "string" or #raw < 16 or u32(raw, 0) ~= CONFIG.status_magic then
        error("状态魔数不匹配", 0)
    end
    local rc = u32(raw, 4)
    if rc >= 0x80000000 then rc = rc - 0x100000000 end
    local app_id = u32(raw, 8)
    local phase = u32(raw, 12)
    if rc ~= 0 or app_id == 0 then
        error(string.format("应用注册失败（rc=%d 阶段=%d）", rc, phase), 0)
    end
    return string.format("安装完成\n请在应用列表打开「课程表」\n(app_id=0x%02X)", app_id)
end

local runner = progress.new(lvgl, function(text) view:set_status(text) end, function(ok, msg)
    busy = false
    if ok then
        view:set_status(msg)
    else
        view:set_status("安装失败\n" .. tostring(msg))
    end
end)

view:on_click(function()
    if busy or not ready then return end
    busy = true
    local ok, err = runner.start(function()
        native_loader.load(PROFILE, SCRIPT_PATH, execute, runner.checkpoint)
        return register_app(runner.checkpoint)
    end)
    if not ok then
        busy = false
        view:set_status("安装失败\n" .. tostring(err))
    end
end)

if lvgl.EVENT.DELETE then
    view.root:onevent(lvgl.EVENT.DELETE, function()
        runner.cancel()
        native_loader.release()
    end)
end
