-- DFHack windows translation (overlay, tools): dfhack.screen.paintString, string.wrap
-- and a few widget constructors are wrapped to pass their text to the trad plugin
-- (the language's ui.tsv dictionary). Run by the plugin on each enable, running it again
-- doesn't wrap twice. The plugin puts the original functions back when it's disabled

local gui = require('gui')
local widgets = require('gui.widgets')

-- "unwrap": puts the DFHack functions back (the plugin calls it before being disabled)
if ({...})[1] == 'unwrap' then
    local o = rawget(_G, '__trad_paintString')
    if o then dfhack.screen.paintString = o end
    local w = rawget(_G, '__trad_wrap')
    if w then string.wrap = w end
    local s = rawget(_G, '__trad_widgets')
    if s then
        gui.Painter.string = s.painter_string
        widgets.Label.setText = s.label_setText
        widgets.Tab.preinit = s.tab_preinit
        gui.View.preinit = s.view_preinit or nil
    end
    for _, k in ipairs{'__trad_paintString', '__trad_wrap', '__trad_widgets', '__trad_ui_tr'} do rawset(_G, k, nil) end
    return
end

local plug = {}
dfhack.open_plugin(plug, 'trad')
local ui_tr, ui_gen = plug.ui_tr, plug.ui_gen

local screen = dfhack.screen
local orig = rawget(_G, '__trad_paintString') or screen.paintString
rawset(_G, '__trad_paintString', orig)

local cache, cache_n, gen = {}, 0, -2
local NONE = false

local function tr(text)
    if type(text) ~= 'string' or #text < 2 then return text end
    local g = ui_gen()
    if g ~= gen then
        cache, cache_n, gen = {}, 0, g
    end
    if g < 0 then return text end
    local t = cache[text]
    if t == nil then
        t = ui_tr(text) or NONE
        if cache_n > 20000 then cache, cache_n = {}, 0 end
        cache[text] = t
        cache_n = cache_n + 1
        -- text already translated (Label, Painter) goes through paintString again: no new lookup
        if t and cache[t] == nil then cache[t] = NONE end
    end
    return t or text
end

screen.paintString = function(pen, x, y, text, ...)
    return orig(pen, x, y, tr(text), ...)
end

-- Paragraphs split into lines (WrappedLabel, help): translated whole before the split,
-- then the translated lines are marked as already translated
local orig_wrap = rawget(_G, '__trad_wrap') or string.wrap
rawset(_G, '__trad_wrap', orig_wrap)

string.wrap = function(self, width, opts)
    if type(self) ~= 'string' or ui_gen() < 0 then
        return orig_wrap(self, width, opts)
    end
    local translated = self:gsub('[^\n]+', tr)
    local res = orig_wrap(translated, width, opts)
    -- lines that already went through the dictionary (as a paragraph): no new lookup
    do
        local lines = type(res) == 'table' and res or {}
        if type(res) == 'string' then
            for l in res:gmatch('[^\n]+') do lines[#lines + 1] = l end
        end
        for _, l in ipairs(lines) do
            if cache[l] == nil then
                cache[l] = NONE
                cache_n = cache_n + 1
            end
            local trimmed = l:match('^(.-)%s*$')
            if trimmed ~= l and cache[trimmed] == nil then cache[trimmed] = NONE end
        end
    end
    return res
end

-- Widgets: translated before their width is computed (tabs, labels), otherwise the translation
-- would be cut at the length of the English
local saved = rawget(_G, '__trad_widgets') or {
    painter_string = gui.Painter.string,
    label_setText = widgets.Label.setText,
    tab_preinit = widgets.Tab.preinit,
    view_preinit = rawget(gui.View, 'preinit') or false,
}
rawset(_G, '__trad_widgets', saved)

gui.Painter.string = function(self, text, ...)
    return saved.painter_string(self, tr(text), ...)
end

local function tr_tokens(text)
    if type(text) == 'string' then
        return (text:gsub('[^\n]+', tr))
    end
    if type(text) ~= 'table' then return text end
    local out = {}
    for i, tok in ipairs(text) do
        if type(tok) == 'string' then
            out[i] = tr(tok)
        elseif type(tok) == 'table' and type(tok.text) == 'string' then
            local c = {}
            for k, v in pairs(tok) do c[k] = v end
            c.text = tr(tok.text)
            out[i] = c
        else
            out[i] = tok
        end
    end
    return out
end

widgets.Label.setText = function(self, text, ...)
    return saved.label_setText(self, tr_tokens(text), ...)
end

widgets.Tab.preinit = function(self, init_table, ...)
    if type(init_table.label) == 'string' then init_table.label = tr(init_table.label) end
    return saved.tab_preinit(self, init_table, ...)
end

-- all widgets: labels and titles translated at construction (widths computed on them)
gui.View.preinit = function(self, init_table, ...)
    if type(init_table) == 'table' then
        for _, k in ipairs{'label', 'frame_title', 'title'} do
            if type(init_table[k]) == 'string' then init_table[k] = tr(init_table[k]) end
        end
    end
    if saved.view_preinit then return saved.view_preinit(self, init_table, ...) end
end

rawset(_G, '__trad_ui_tr', tr)
