-- 环间课程表 安装器（Band 10 / o66 Watchface Lua Loader）
--
-- 由 build.py 从模板生成，不要手改生成物。
-- 根据模块文件名选择系统固件版本，加载 ET_REL 后通过 /dev/timetable 登记应用。

-- @CONFIG@
-- @UI@
-- @PROGRESS@

local recovery = (function()
    local M = {}

    function M.select_profile(profiles)
        local file = io.open("/etc/build.prop", "rb")
        if not file then return nil, "无法读取系统版本" end
        local text = file:read("*a")
        file:close()
        local version = text and ("\n" .. text):match("\nro%.build%.version=([^\r\n]+)")
        local profile = version and profiles[version]
        if not profile then return nil, "暂不支持此系统版本" end
        return profile
    end

    function M.recover(profile)
        if type(os) ~= "table" or type(os.execute) ~= "function" then
            return nil, "系统执行接口不可用"
        end
        return os.execute, "系统固件 " .. profile.firmware_version .. " 已就绪"
    end

    return M
end)()

local native_loader = (function()
    local M = {}
    local owner, busy, cancel_active

    function M.cancel()
        if cancel_active then cancel_active() end
    end

    function M.release()
        if not busy then owner = nil end
    end

    function M.load(profile, resources, execute, checkpoint)
        local function check(ok, message) if not ok then error(message, 0) end end
        local function read(path)
            local f = io.open(path, "rb")
            if not f then return nil end
            local data = f:read("*a")
            f:close()
            return data
        end
        local function write(path, data)
            local f = io.open(path, "wb")
            check(f, "无法写入安装文件：" .. path)
            local ok = f:write(data)
            f:close()
            check(ok, "安装文件写入失败：" .. path)
        end
        local function run(command)
            local rc = execute(command)
            return rc == true or rc == 0
        end
        local function word(addr)
            local path = CONFIG.data_dir .. "/bootstrap-word.txt"
            check(run(string.format("mw %08x 4 > %s", addr, path)), "读取内存失败")
            local text = read(path) or ""
            local value = text:match("=%s*0[xX](%x+)") or text:match("%-%>%s*0[xX](%x+)")
            check(value, "未收到内存读取结果")
            return tonumber(value, 16)
        end
        local function store(addr, value)
            check(run(string.format("mw %08x=%08x", addr, value)), "写入内存失败")
        end
        local function write_words(addr, words)
            for i, value in ipairs(words) do
                store(addr + (i - 1) * 4, value)
                if profile.cooperative_load and i % 16 == 0 then
                    checkpoint(string.format("正在准备加载器\n%d/%d", i, #words))
                end
            end
        end

        local region, saved_selector, prior_base, prior_limit
        local cave, mailbox
        local native_started, cancelled = false, false

        local function addr_of(value)
            local text = tostring(value)
            return tonumber(text:match("0[xX](%x+)$") or text:match(":%s*(%x+)$"), 16)
        end

        local function acquire_storage()
            local payload = string.rep("\0", profile.stage0_size + 32)
            owner = (function(value) return function() return value end end)(payload)
            payload = nil
            local upvalue = addr_of(debug.upvalueid(owner, 1))
            local value = word(upvalue + 8)
            local object = word(value)
            cave = (object + 16 + 31) & ~31
            mailbox = cave + profile.stage0_mailbox_offset
        end

        local function sync()
            run(string.format("exec 0x%08x", profile.mpu_sync))
        end

        local function cleanup()
            if region then
                store(profile.mpu_rnr, region)
                store(profile.mpu_rlar, 0); sync()
                store(profile.mpu_rbar, prior_base)
                store(profile.mpu_rlar, prior_limit); sync()
                store(profile.mpu_bitmap, word(profile.mpu_bitmap) & ~(1 << region))
                region = nil
            end
            if saved_selector then store(profile.mpu_rnr, saved_selector); saved_selector = nil end
        end

        cancel_active = function()
            cancelled = true
            if native_started then
                store(mailbox + 48, 1) -- cooperative native cancellation flag
                check(run(string.format("exec 0x%08x", cave + 1)), "加载器清理命令失败")
                check(word(mailbox) == 0xfffffd9f, "加载器尚未停止") -- -609
                native_started = false
            end
            cleanup()
            cancel_active = nil; busy = false; owner = nil
        end

        local function work()
            checkpoint("正在准备安装文件")
            local stage1 = read(resources .. (profile.stage1_file or "stage1.bin"))
            local stage2 = read(resources .. (profile.bootstrap_file or "bootstrap.bin"))
            local module = read(resources .. profile.module_file)
            local icon = read(resources .. CONFIG.icon_name)
            check(stage1 and stage2 and module and icon, "安装资源读取失败")
            if (#stage1 % 4) ~= 0 then
                stage1 = stage1 .. string.rep("\0", 4 - (#stage1 % 4))
            end

            execute("mkdir " .. CONFIG.data_dir)
            write(CONFIG.data_dir .. "/bootstrap.bin", stage2)
            write(CONFIG.data_dir .. "/" .. profile.module_file, module)
            write(CONFIG.data_dir .. "/" .. CONFIG.icon_name, icon)
            module = nil; stage2 = nil; icon = nil
            if type(collectgarbage) == "function" then collectgarbage("collect") end

            acquire_storage()
            local bitmap = word(profile.mpu_bitmap)
            saved_selector = word(profile.mpu_rnr)
            local selected
            for i = 0, profile.mpu_region_count - 1 do
                if (bitmap & (1 << i)) == 0 then selected = i; break end
            end
            check(selected, "没有可用的内存保护区")
            store(profile.mpu_rnr, selected)
            prior_base, prior_limit = word(profile.mpu_rbar), word(profile.mpu_rlar)
            store(profile.mpu_bitmap, bitmap | (1 << selected)); region = selected

            checkpoint("正在加载课程表模块")
            local words = {}
            for offset = 1, #stage1, 4 do words[#words + 1] = string.unpack("<I4", stage1, offset) end
            words[3] = mailbox
            local stage1_address = cave + 0x100
            write_words(stage1_address, words)
            if profile.cooperative_load then
                for i = 0, 12 do store(mailbox + i * 4, 0) end
            end
            store(mailbox, 0x7ffffffe)
            write_words(cave, {
                0x4803B510, 0x47984B03, 0x60104A01, 0xBF00BD10,
                mailbox, stage1_address + 1,
            })

            local function rbar_attr(access)
                if access == 0 then return 0x02 end
                if access == 1 or access == 2 then return 0x06 end
                if access == 3 then return 0x03 end
                if access == 4 then return 0x07 end
                return 0x06
            end
            local limit = cave + profile.stage0_exec_size - 32
            local rlar = limit + (profile.exec_mem_attr * 2) % 16 + 1
            local commands = {
                string.format("mw %08x=%08x", profile.mpu_rnr, region),
                string.format("mw %08x=%08x", profile.mpu_rbar, cave + rbar_attr(profile.rw_access_attr)),
                string.format("mw %08x=%08x", profile.mpu_rlar, rlar),
                string.format("mw %08x=%08x", profile.mpu_rbar, cave + rbar_attr(profile.exec_access_attr)),
                string.format("exec 0x%08x", profile.cache_d_clean),
                string.format("exec 0x%08x", profile.mpu_sync),
                string.format("exec 0x%08x", profile.cache_i_invalidate),
                string.format("exec 0x%08x", profile.mpu_sync),
                string.format("exec 0x%08x", cave + 1),
            }
            native_started = profile.cooperative_load == true
            local executed = run(table.concat(commands, "; "))
            local result = word(mailbox)
            if profile.cooperative_load then
                local steps = 0
                while executed and result == 1 do
                    steps = steps + 1
                    check(steps <= 2048, "加载步骤超限")
                    local phase, completed = word(mailbox + 36), word(mailbox + 40)
                    local names = {"读取并校验课表模块", "准备模块内存", "复制模块内容", "重定位模块"}
                    local detail
                    if phase == 4 then detail = string.format("已处理 %d 项", completed)
                    else
                        local total = word(mailbox + 44)
                        detail = string.format("%d%%", total > 0 and math.floor(completed * 100 / total) or 0)
                    end
                    checkpoint("正在加载课程表\n" .. (names[phase] or "准备中") .. "\n" .. detail)
                    check(not cancelled, "安装已取消")
                    executed = run(string.format("exec 0x%08x", cave + 1))
                    result = word(mailbox)
                end
                if result ~= 1 and result ~= 0x7ffffffe then native_started = false end
            end
            check(result ~= 0x7ffffffe, "第一阶段未响应")
            if result >= 0x80000000 then result = result - 0x100000000 end
            check(executed and result == 0, "模块加载失败，错误码：" .. result)
            return "模块已就绪"
        end

        check(not busy, "正在安装，请稍候"); busy = true
        local ok, result = pcall(work)
        local cleaned, cleanup_error = pcall(function()
            if native_started then cancel_active() else cleanup() end
        end)
        busy = false
        if cleaned then owner = nil; cancel_active = nil end
        if not cleaned then error("安装准备区清理失败：" .. tostring(cleanup_error), 0) end
        if not ok then error(result, 0) end
        return result
    end

    return M
end)()

local PROFILE = CONFIG.profile
local profiles = {}
for _, candidate in pairs(CONFIG.profiles or {PROFILE}) do
    local _, version = module_catalog.parse(candidate.module_file)
    if not version or version ~= candidate.firmware_version or profiles[version] then
        error("模块名称或固件版本无效/重复", 0)
    end
    profiles[version] = candidate
end
local selected, profile_err = recovery.select_profile(profiles)
local recovery_ok, recovery_res, recovery_msg = false, profile_err, nil
if selected then
    PROFILE = selected
    recovery_ok, recovery_res, recovery_msg = pcall(recovery.recover, PROFILE)
end
local execute = recovery_ok and type(recovery_res) == "function" and recovery_res or nil

local lvgl = require("lvgl")
local already_loaded = false
local existing = io.open(CONFIG.device, "rb")
if existing then
    pcall(existing.close, existing)
    already_loaded = true
end

local ready = (execute ~= nil) and (not already_loaded)
local status_msg = already_loaded and "环间课程表已加载，无需重复安装" or (recovery_msg or recovery_res)
local options = installer_ui.install_options(CONFIG.device_name, PROFILE.firmware_version, ready, status_msg, CONFIG.supported_versions)
if already_loaded then
    options.status = "环间课程表已加载\n请前往应用列表打开\n无需重复安装"
end
local view = installer_ui.new(lvgl, options)
local busy = false

local function u32(data, off) return string.unpack("<I4", data, off + 1) end

local function register_app(checkpoint)
    checkpoint("正在添加应用\n请稍候")
    local dev = io.open(CONFIG.device, "wb")
    if not dev then error("无法打开 " .. CONFIG.device, 0) end
    local wrote, result = pcall(dev.write, dev, CONFIG.cmd_register)
    pcall(dev.close, dev)
    if not wrote or not result then error("命令写入失败", 0) end

    dev = io.open(CONFIG.device, "rb")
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
    return string.format("安装完成\n请在应用列表打开「环间课程表」\n(app_id=0x%02X)", app_id)
end

local runner = progress.new(lvgl, function(text) view:set_status(text) end, function(ok, msg)
    busy = false
    if ok then
        view:set_status(msg)
    else
        view:set_status("安装失败\n" .. tostring(msg))
    end
end)

if PROFILE.cooperative_load and lvgl.EVENT and lvgl.EVENT.DELETE and type(view.root.onevent) == "function" then
    view.root:onevent(lvgl.EVENT.DELETE, function()
        -- Stop the coroutine before reclaiming the state it suspended with.
        runner.cancel()
        local ok, err = pcall(native_loader.cancel)
        if not ok then print("[timetable-loader] 清理失败：" .. tostring(err)) end
        busy = false
    end)
end

view:on_click(function()
    if busy or not ready then return end
    local check_dev = io.open(CONFIG.device, "rb")
    if check_dev then
        pcall(check_dev.close, check_dev)
        ready = false
        view:set_status("环间课程表已加载\n请前往应用列表打开\n无需重复安装")
        return
    end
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
