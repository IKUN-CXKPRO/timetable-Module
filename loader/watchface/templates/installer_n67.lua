-- 环间课程表 / N67 原生分阶段加载器。
-- @CONFIG@
-- @UI@
-- @BACKEND@
local view=installer_ui.new(lvgl,installer_ui.install_options(CONFIG.device_name,CONFIG.firmware_version,true,nil,CONFIG.supported_versions))
local busy=false
local function u32(s,n) return string.unpack("<I4",s,n+1) end
view:on_click(function()
    if busy then return end
    busy=true;view:set_action("正在安装",false)
    local ok,err=pcall(function()
        -- shell_word redirects into this directory, including on a clean install.
        run("mkdir /data/timetable")
        local words={}
        for offset=0,#CONFIG.firmware_version,4 do
            local value=shell_word(CONFIG.version_address+offset)
            if value==nil then error("无法读取固件版本，请重试") end
            words[#words+1]=string.pack("<I4",value)
        end
        local version=table.concat(words):match("^([^%z]*)")
        if version~=CONFIG.firmware_version then
            error("固件版本不匹配：仅支持 "..CONFIG.firmware_version)
        end
        if not select_target() or not resources_ready() then error("安装资源缺失或格式错误") end
        if supervisor_present() then error("模块已驻留，请重启设备后安装新版") end
        view:set_status("正在加载环间课程表模块")
        local loaded,why=load_supervisor()
        if not loaded or not supervisor_present() then error(why or "模块加载失败") end
        local icon=read_all(SCRIPT_PATH.."timetable_icon.bin","rb")
        if type(icon)~="string" or #icon~=CONFIG.icon_size
            or not write_all("/data/timetable/timetable_icon.bin",icon) then error("图标写入校验失败") end
        view:set_status("正在注册应用与页面")
        local f=io.open(DEVICE_PATH,"wb")
        if not f then error("无法打开模块控制节点") end
        local written=f:write("R");f:close()
        if not written then error("注册命令发送失败") end
        f=io.open(DEVICE_PATH,"rb")
        local reply=f and f:read(16);if f then f:close() end
        if type(reply)~="string" or #reply~=16 or u32(reply,0)~=0x31305454
            or u32(reply,4)~=0 or u32(reply,8)==0 then error("应用注册回查失败") end
        view:set_status("安装完成\n请从应用列表打开环间课程表")
    end)
    if not ok then view:set_status(tostring(err)) end
    view:set_action(ok and "已安装" or "重试",not ok);busy=false
end)
