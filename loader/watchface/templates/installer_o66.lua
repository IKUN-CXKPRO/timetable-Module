-- 环间课程表 安装器（Band 10 / o66 Watchface Lua Loader）
--
-- 由 build.py 从模板生成，不要手改生成物。
-- 复用 Minecraft/Canopus 已验证的 o66 staged-kmem-mpu 加载流程，加载 ET_REL 后
-- 通过 /dev/timetable 在 UI 线程登记「环间课程表」应用。

-- @CONFIG@
-- @UI@
-- @PROGRESS@

local recovery = (function()
    local M = {}

    local function address(fn)
        if type(fn) ~= "function" then return nil end
        local text = tostring(fn)
        local hex = text:match("^function:%s*0[xX](%x+)$")
            or text:match("^function:%s*(%x+)$")
        local value = hex and tonumber(hex, 16)
        return value and (value & ~1)
    end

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
        if _VERSION ~= profile.lua_version then return nil, "系统脚本版本不匹配" end
        if type(os) ~= "table" or address(os.execute) ~= profile.os_execute then
            return nil, "系统执行接口不可用\n或版本不匹配"
        end
        return os.execute, "系统执行接口已就绪"
    end

    return M
end)()

local native_loader = (function()
    local M = {}
    local owner, busy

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
            local closed = f:close()
            check(ok and closed and read(path) == data, "安装文件写入校验失败：" .. path)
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
            check(word(addr) == value, "内存写入校验失败")
        end
        local function write_words(addr, words)
            for i, value in ipairs(words) do store(addr + (i - 1) * 4, value) end
        end
        local function crc32(data)
            local crc = 0xffffffff
            for i = 1, #data do
                crc = crc ~ data:byte(i)
                for _ = 1, 8 do crc = (crc >> 1) ~ (0xedb88320 & -(crc & 1)) end
            end
            return (~crc) & 0xffffffff
        end
        local function resource(name, size, crc)
            local data = read(resources .. name)
            check(data and #data == size and crc32(data) == crc, "安装资源校验失败：" .. name)
            return data
        end

        local region, saved_selector, prior_base, prior_limit
        local cave, mailbox

        local function addr_of(value)
            local text = tostring(value)
            return tonumber(text:match("0[xX](%x+)$") or text:match(":%s*(%x+)$"), 16)
        end

        local function acquire_storage()
            local heap = word(profile.umem_slot)
            check(heap == profile.umem_descriptor, "用户内存标识不匹配")
            local low, high = word(heap + 0x1c), word(heap + 0x20)
            check(low >= profile.mem_data_begin and high > low and high <= profile.mem_data_end,
                  "用户内存范围异常")
            local function owned(pointer, count)
                return pointer and pointer % 4 == 0 and pointer > low and pointer + count <= high
            end
            local payload = string.rep("\0", profile.stage0_size + 32)
            owner = (function(value) return function() return value end end)(payload)
            payload = nil
            local upvalue = addr_of(debug.upvalueid(owner, 1))
            check(owned(upvalue, 32), "准备区超出用户内存范围")
            local value = word(upvalue + 8)
            check(value == upvalue + 16 and (word(value + 8) & 255) == 0x54, "脚本变量布局不匹配")
            local object = word(value)
            check(owned(object, #owner() + 17) and (word(object + 4) & 255) == 0x14
                and word(object + 12) == #owner(), "脚本文本布局不匹配")
            cave = (object + 16 + 31) & ~31
            mailbox = cave + profile.stage0_mailbox_offset
            check(cave + profile.stage0_size <= object + 16 + #owner(), "准备区超出已分配空间")
        end

        local function sync()
            check(run(string.format("exec 0x%08x", profile.mpu_sync)), "内存保护同步失败")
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

        local function work()
            checkpoint("正在校验安装资源")
            local stage1 = resource("stage1.bin", profile.stage1_size, profile.stage1_crc)
            local stage2 = resource("bootstrap.bin", profile.bootstrap_size, profile.bootstrap_crc)
            local module = resource(profile.module_file, profile.module_size, profile.module_crc)
            local icon = resource(CONFIG.icon_name, profile.icon_size, profile.icon_crc)
            check(#stage1 <= 0xe00 and #stage1 >= 12 and #stage1 % 4 == 0, "第一阶段资源大小异常")
            check(stage1:sub(9, 12) == string.rep("\0", 4), "第一阶段通信区异常")
            check(profile.stage0_exec_size >= 0x100 + #stage1 and profile.stage0_exec_size % 32 == 0,
                  "内存保护范围不足")

            execute("mkdir " .. CONFIG.data_dir)
            write(CONFIG.data_dir .. "/bootstrap.bin", stage2)
            write(CONFIG.data_dir .. "/" .. CONFIG.token .. ".elf", module)
            write(CONFIG.data_dir .. "/" .. CONFIG.icon_name, icon)
            module = nil; stage2 = nil; icon = nil
            if type(collectgarbage) == "function" then collectgarbage("collect") end

            checkpoint("正在核对内存保护")
            local mpu_ctrl = word(profile.mpu_type_addr)
            check((mpu_ctrl & 1) == 1 and word(profile.mair0_addr) == profile.mair0_expected,
                  "暂不支持此内存保护配置")
            acquire_storage()
            check(mailbox >= cave + profile.stage0_exec_size
                and mailbox + 32 <= cave + (profile.stage0_size or 0x1000),
                "安装通信区与只读区域冲突")

            local bitmap = word(profile.mpu_bitmap)
            local free_regions = 0
            for i = 0, profile.mpu_region_count - 1 do
                if (bitmap & (1 << i)) == 0 then free_regions = free_regions + 1 end
            end
            check(free_regions >= 3, "可用内存保护区不足\n安装至少需要三个空闲区")
            saved_selector = word(profile.mpu_rnr)
            for i = 0, profile.mpu_region_count - 1 do
                store(profile.mpu_rnr, i)
                local low, high = word(profile.mpu_rbar), word(profile.mpu_rlar)
                check((high & 1) == 0 or cave > (high | 31) or
                    cave + profile.stage0_exec_size - 1 < (low & ~31),
                    "安装准备区与现有内存保护区重叠")
            end
            local selected
            for i = 0, profile.mpu_region_count - 1 do
                if (bitmap & (1 << i)) == 0 then selected = i; break end
            end
            check(selected, "没有可用的安装准备区")
            store(profile.mpu_rnr, selected)
            prior_base, prior_limit = word(profile.mpu_rbar), word(profile.mpu_rlar)
            check((prior_limit & 1) == 0, "安装准备区已被系统占用")
            store(profile.mpu_bitmap, bitmap | (1 << selected)); region = selected

            checkpoint("正在加载课程表模块")
            local words = {}
            for offset = 1, #stage1, 4 do words[#words + 1] = string.unpack("<I4", stage1, offset) end
            words[3] = mailbox
            local stage1_address = cave + 0x100
            write_words(stage1_address, words)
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
                error("内存访问权限配置异常", 0)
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
            local executed = run(table.concat(commands, "; "))
            local result = word(mailbox)
            check(result ~= 0x7ffffffe, "第一阶段未响应")
            if result >= 0x80000000 then result = result - 0x100000000 end
            if result == -403 then error("内存不足\n请重启手环后安装\n错误码：-403", 0) end
            check(executed and result == 0, "模块加载失败，错误码：" .. result)
            return "模块已就绪"
        end

        check(not busy, "正在安装，请稍候"); busy = true
        local ok, result = pcall(work)
        local cleaned, cleanup_error = pcall(cleanup)
        busy = false
        if cleaned then owner = nil end
        if not cleaned then error("安装准备区清理失败：" .. tostring(cleanup_error), 0) end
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

local lvgl = require("lvgl")
local already_loaded = false
local existing = io.open(CONFIG.device, "rb")
if existing then
    pcall(existing.close, existing)
    already_loaded = true
end

local ready = (execute ~= nil) and (not already_loaded)
local status_msg = already_loaded and "环间课程表已加载，无需重复安装" or (recovery_msg or recovery_res)
local options = installer_ui.install_options(CONFIG.device_name, PROFILE.firmware_version, ready, status_msg)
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
