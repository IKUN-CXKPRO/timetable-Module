-- 10 Pro（p67 / 336x480）设备族钩子。
--
-- Band 10 Pro 的 Lua 保留了 os.execute 与 /data 读写，所以安装器可以自己
-- insmod / rmmod。固件版本从 build.prop 读；没有 ro.build.version 时退回 getprop。
local BUILD_PROPERTY = "ro.build.customer_version"
local execute = os.execute

local function getprop(key)
    local temp = "/data/" .. CONFIG.token .. "-installer-prop.tmp"
    local ok = execute("getprop " .. key .. " > " .. temp)
    local value = (ok == true or ok == 0) and read_all(temp)
    if type(os.remove) == "function" then pcall(os.remove, temp) end
    value = type(value) == "string" and value:match("^%s*(.-)%s*$")
    return value ~= "" and value or nil
end

local function fallback_version()
    if type(execute) ~= "function" then return nil end
    return getprop("ro.build.version")
end
