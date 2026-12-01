-- 环间课程表安装器视图。
--
-- 版式取自 Minecraft 的 installer_ui.lua（同一套几何、字号与交互），
-- 只把配色和文案换成本项目的。设备差异、加载与登记逻辑留在 main.lua。
--
-- MC 原始版式：标题 y=-120 / MiSans-Demibold 32(窄屏 24)，状态 y=-10 / 高 140 /
-- MiSans-Regular 22(18)，按钮 250x64 / 圆角 10 / y=+125。
local M = {}

-- 配色（与 MC 的区别仅此一处）
local COLOR_BG = 0x1B2130      -- 深蓝灰底（MC: 0x252725）
local COLOR_TEXT = 0xFFFFFF
local COLOR_STATUS = 0xDCE6F5  -- 状态文字（MC: 0xFFFFFF）
local COLOR_ACCENT = 0x2F6BFF  -- 按钮（MC: 0x43812C 绿）

function M.install_options(device, version, ready, message, supported)
    local detail = tostring(device or "未知设备") .. " · " .. tostring(version or "未知固件")
    local options = {
        title = "环间课程表",
        status = ready
            and (detail .. "\n准备安装\n请点击下方按钮")
            or ("暂时无法安装\n" .. tostring(message or "系统接口不可用")),
    }
    if supported then options.status = options.status .. "\n适配：" .. supported end
    return options
end

function M.new(lvgl, options)
    options = options or {}
    local width, height = lvgl.HOR_RES(), lvgl.VER_RES()
    local narrow = width < 350

    local root = lvgl.Object(nil, {
        w = width, h = height, bg_color = COLOR_BG,
        bg_opa = lvgl.OPA(100), border_width = 0,
    })
    root:clear_flag(lvgl.FLAG.SCROLLABLE)

    local title = lvgl.Label(root, {
        text = options.title or "环间课程表", text_color = COLOR_TEXT,
        text_font = lvgl.Font("MiSans-Demibold", narrow and 24 or 32),
        width = math.min(300, width - 24), height = 48,
        align = { type = lvgl.ALIGN.CENTER, x_ofs = 0, y_ofs = -120 },
    })
    local status = lvgl.Label(root, {
        text = options.status or "准备安装", text_color = COLOR_STATUS,
        text_font = lvgl.Font("MiSans-Regular", narrow and 18 or 22),
        width = math.min(310, width - 24), height = 140,
        align = { type = lvgl.ALIGN.CENTER, x_ofs = 0, y_ofs = -10 },
    })
    local button = lvgl.Object(root, {
        w = math.min(250, width - 24), h = 64,
        bg_color = COLOR_ACCENT, bg_opa = lvgl.OPA(100), radius = 10,
        align = { type = lvgl.ALIGN.CENTER, x_ofs = 0, y_ofs = 125 },
    })
    button:add_flag(lvgl.FLAG.CLICKABLE)
    button:clear_flag(lvgl.FLAG.SCROLLABLE)
    local caption = lvgl.Label(button, {
        text = "安装环间课程表", text_color = COLOR_TEXT,
        text_font = lvgl.Font("MiSans-Regular", narrow and 20 or 24),
        align = lvgl.ALIGN.CENTER,
    })

    local view = { root = root, status = status, button = button, title = title }

    function view:set_status(text) status:set { text = tostring(text) } end

    function view:set_action(text, enabled)
        caption:set { text = text }
        if enabled then button:add_flag(lvgl.FLAG.CLICKABLE)
        else button:clear_flag(lvgl.FLAG.CLICKABLE) end
    end

    -- 兼容两代 LuaLVGL：新固件走 onevent，旧固件走 onClicked
    local function bind(object, callback)
        if type(object.onevent) == "function" and lvgl.EVENT and lvgl.EVENT.CLICKED then
            object:onevent(lvgl.EVENT.CLICKED, callback)
        else
            object:onClicked(callback)
        end
    end

    function view:on_click(callback) bind(button, callback) end
    function view:on_title_click(callback)
        title:add_flag(lvgl.FLAG.CLICKABLE)
        bind(title, callback)
    end

    return view
end

return M
