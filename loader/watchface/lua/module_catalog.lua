-- Module filenames are the package's public model/firmware catalogue.
local M = {}
function M.parse(name)
    if type(name) ~= "string" then return nil end
    local model, version = name:match("^timetable%-([%w_]+)%-(%d+%.%d+%.%d+)%.elf$")
    if not model then return nil end
    return model, version
end
function M.describe(names)
    local models, versions, seen_models, seen_versions = {}, {}, {}, {}
    for _, name in ipairs(names or {}) do
        local model, version = M.parse(name)
        if not model then error("模块名称无效：" .. tostring(name), 0) end
        if not seen_models[model] then models[#models+1] = model:upper(); seen_models[model] = true end
        if seen_versions[version] then error("固件版本重复：" .. version, 0) end
        versions[#versions+1] = version; seen_versions[version] = true
    end
    if #models ~= 1 then error("安装包必须属于同一个机型", 0) end
    return models[1], #versions > 1 and table.concat(versions, "\n") or nil
end
return M
