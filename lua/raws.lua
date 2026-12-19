-- Translates in memory the names that come from the raws (creatures, plants, materials,
-- items, reactions, workshops, colors, shapes, body parts)
-- Nothing is written to disk: DF reads the raws again from the save on load,
-- so this script has to run again after each game load
--
-- Usage (run by the plugin on each game load):
--  lua -f raws.lua apply  <language folder>/   apply
--  lua -f raws.lua revert                      back to English
--  lua -f raws.lua stats  <language folder>/   report without changing anything
--  lua -f raws.lua forget                      forget the kept state (new world loaded)
-- Tables in the language folder: raws.tsv and extras.tsv (tools/build.py raws extras),
-- in the game encoding. Writes order_dyn.tsv (see the end)

local args = {...}
local mode = args[1] or 'apply'
local OUT = args[2] or ''
local TABLE = OUT .. 'raws.tsv'
local SEP = '\31'

-- Original values, kept between two runs of the script
local state = rawget(_G, '__trad_raws')
if not state then
    state = {backup = {}, applied = false}
    rawset(_G, '__trad_raws', state)
end

if mode == 'forget' then  -- new world loaded: the kept values are the old world's
    rawset(_G, '__trad_raws', nil)
    return
end
if mode == 'revert' then
    local n = 0
    for i = #state.backup, 1, -1 do
        local b = state.backup[i]
        b.obj[b.key] = b.old
        n = n + 1
    end
    state.backup, state.applied = {}, false
    print(('trad raws : %d champs remis en anglais'):format(n))
    return
end
if mode == 'apply' and state.applied then
    print('trad raws : déjà appliqué (revert d\'abord pour réappliquer)')
    return
end

local dry = mode == 'stats'
local changed, missing = 0, {}

local function split(s, sep)
    local t = {}
    for part in (s .. sep):gmatch('(.-)' .. sep) do t[#t + 1] = part end
    return t
end

-- Replaces obj[key] if it holds the expected English. For string* vectors,
-- obj is the element and key is 'value'
local function set(obj, key, en, tr)
    if not obj or en == nil or tr == nil or en == '' or tr == '' or en == tr then return false end
    local ok, cur = pcall(function() return obj[key] end)
    if not ok or cur ~= en then return false end
    if not dry then
        table.insert(state.backup, {obj = obj, key = key, old = cur})
        obj[key] = tr
    end
    changed = changed + 1
    return true
end

local STATES = {'Solid', 'Liquid', 'Gas', 'Powder', 'Paste', 'Pressed'}
local function set_material(mat, tag, en, tr)
    local hit = false
    for _, st in ipairs(STATES) do
        if tag == 'STATE_NAME' or tag == 'STATE_NAME_ADJ' then hit = set(mat.state_name, st, en, tr) or hit end
        if tag == 'STATE_ADJ' or tag == 'STATE_NAME_ADJ' then hit = set(mat.state_adj, st, en, tr) or hit end
    end
    return hit
end

local function set_strvec(vec, en, tr)
    local hit = false
    for _, p in ipairs(vec) do hit = set(p, 'value', en, tr) or hit end
    return hit
end

-- ---- Objects indexed by id ----------------------------------------------------
local raws = df.global.world.raws
local function index(list, idfield)
    local t = {}
    for _, o in ipairs(list) do t[o[idfield]] = o end
    return t
end
local creatures = index(raws.creatures.all, 'creature_id')
local plants = index(raws.plants.all, 'id')
local inorganics = index(raws.inorganics.all, 'id')
local itemdefs = index(raws.itemdefs.all, 'id')
local workshops = index(raws.buildings.all, 'code')
local colors = index(raws.descriptors.colors, 'id')
local shapes = index(raws.descriptors.shapes, 'id')

-- All materials (for material templates, applied by value)
local function all_materials(fn)
    for _, m in ipairs(raws.mat_table.builtin) do if m then fn(m) end end
    for _, c in ipairs(raws.creatures.all) do for _, m in ipairs(c.material) do fn(m) end end
    for _, p in ipairs(raws.plants.all) do for _, m in ipairs(p.material) do fn(m) end end
    for _, i in ipairs(raws.inorganics.all) do fn(i.material) end
end

-- ---- Applied by context / token -----------------------------------------------
local handlers = {}

handlers.CREATURE = function(o, tag, en, tr)
    if tag == 'NAME' then
        local h = false
        for i = 0, 2 do h = set(o.name, i, en[i + 1], tr[i + 1]) or h end
        return h
    elseif tag == 'GENERAL_CHILD_NAME' then
        return set(o.general_child_name, 0, en[1], tr[1]) or set(o.general_child_name, 1, en[2], tr[2])
    elseif tag == 'CASTE_NAME' then
        local h = false
        for _, ca in ipairs(o.caste) do
            for i = 0, 2 do h = set(ca.caste_name, i, en[i + 1], tr[i + 1]) or h end
        end
        return h
    elseif tag == 'DESCRIPTION' then
        local h = false
        for _, ca in ipairs(o.caste) do h = set(ca, 'description', en[1], tr[1]) or h end
        return h
    elseif tag:match('^STATE_') then
        local h = false
        for _, m in ipairs(o.material) do h = set_material(m, tag, en[2], tr[2]) or h end
        return h
    elseif tag == 'PREFSTRING' then
        return set_strvec(o.prefstring, en[1], tr[1])
    elseif tag == 'GENERAL_BABY_NAME' then
        local a = set(o.general_baby_name, 0, en[1], tr[1])
        return set(o.general_baby_name, 1, en[2], tr[2]) or a
    elseif tag == 'BABYNAME' or tag == 'CHILDNAME' then
        local f = tag == 'BABYNAME' and 'baby_name' or 'child_name'
        local h = false
        for _, ca in ipairs(o.caste) do
            h = set(ca[f], 0, en[1], tr[1]) or h
            h = set(ca[f], 1, en[2], tr[2]) or h
        end
        return h
    elseif tag == 'ATTACK_VERB' then
        -- attack verbs ("mord" / "mordez") of every caste
        local h = false
        for _, ca in ipairs(o.caste) do
            for _, a in ipairs(ca.body_info.attacks) do
                h = set(a, 'verb_2nd', en[1], tr[1]) or h
                h = set(a, 'verb_3rd', en[2], tr[2]) or h
            end
        end
        return h
    end
end

handlers.PLANT = function(o, tag, en, tr)
    if tag == 'NAME' then
        return set(o, 'name', en[1], tr[1])
    elseif tag == 'NAME_PLURAL' then
        return set(o, 'name_plural', en[1], tr[1])
    elseif tag == 'ADJ' then
        return set(o, 'adj', en[1], tr[1])
    elseif tag == 'ALL_NAMES' then
        local a = set(o, 'name', en[1], tr[1])
        local b = set(o, 'name_plural', en[1], tr[1])
        local c = set(o, 'adj', en[1], tr[1])
        return a or b or c
    elseif tag == 'SEED' then
        local a = set(o, 'seed_singular', en[1], tr[1])
        return set(o, 'seed_plural', en[2], tr[2]) or a
    elseif tag == 'GROWTH_NAME' then
        local h = false
        for _, g in ipairs(o.growths) do
            h = set(g, 'name', en[1], tr[1]) or h
            h = set(g, 'name_plural', en[2], tr[2]) or h
        end
        return h
    elseif tag:match('^STATE_') then
        local h = false
        for _, m in ipairs(o.material) do h = set_material(m, tag, en[2], tr[2]) or h end
        return h
    end
end

handlers.INORGANIC = function(o, tag, en, tr)
    if tag:match('^STATE_') then return set_material(o.material, tag, en[2], tr[2]) end
    if tag == 'IS_GEM' then
        local m = o.material
        local a = set(m, 'gem_name1', en[1], tr[1])
        return set(m, 'gem_name2', en[2], tr[2]) or a
    elseif tag == 'STONE_NAME' then
        return set(o.material, 'stone_name', en[1], tr[1])
    elseif tag == 'BLOCK_NAME' then
        local a = set(o.material.block_name, 0, en[1], tr[1])
        return set(o.material.block_name, 1, en[2], tr[2]) or a
    end
end

handlers.ITEM = function(o, tag, en, tr)
    if tag == 'NAME' then
        local a = set(o, 'name', en[1], tr[1])
        return set(o, 'name_plural', en[2], tr[2]) or a
    elseif tag == 'ADJECTIVE' then
        return set(o, 'adjective', en[1], tr[1])
    elseif tag == 'PREPLURAL' then
        return set(o, 'name_preplural', en[1], tr[1])
    elseif tag == 'MATERIAL_PLACEHOLDER' then
        return set(o, 'material_placeholder', en[1], tr[1])
    elseif tag == 'ATTACK' then
        -- ATTACK:type:contact:penetration:2nd verb:3rd verb:noun:speed
        local ok, atks = pcall(function() return o.attacks end)
        if not ok or not atks then return false end
        local h = false
        for _, a in ipairs(atks) do
            h = set(a, 'verb_2nd', en[4], tr[4]) or h
            h = set(a, 'verb_3rd', en[5], tr[5]) or h
        end
        return h
    end
end

handlers.BUILDING_WORKSHOP = function(o, tag, en, tr)
    if tag == 'NAME' then return set(o, 'name', en[1], tr[1]) end
end

handlers.COLOR = function(o, tag, en, tr)
    if tag == 'NAME' then return set(o, 'name', en[1], tr[1]) end
end

handlers.SHAPE = function(o, tag, en, tr)
    if tag == 'NAME' then
        local a = set(o, 'name', en[1], tr[1])
        return set(o, 'name_plural', en[2], tr[2]) or a
    elseif tag == 'ADJ' then
        return set_strvec(o.adj, en[1], tr[1])
    end
end

-- Contexts applied by value to the whole game: we gather English -> French,
-- then a single pass over the objects (body parts count in the hundreds
-- of thousands, one pass per token would freeze the game for a minute or more)
local bp_sing, bp_plur, mat_name, mat_adj, react_name = {}, {}, {}, {}, {}
local function by_value(ctx, tag, en, tr)
    if ctx == 'BODY' and tag == 'BP' then
        if en[2] and tr[2] then bp_sing[en[2]] = tr[2] end
        if en[3] and tr[3] and tr[3] ~= 'STP' then bp_plur[en[3]] = tr[3] end
        return true
    elseif ctx == 'MATERIAL_TEMPLATE' and tag:match('^STATE_') then
        if not en[2] or not tr[2] then return false end
        if tag ~= 'STATE_ADJ' then mat_name[en[2]] = tr[2] end
        if tag ~= 'STATE_NAME' then mat_adj[en[2]] = tr[2] end
        return true
    elseif ctx == 'REACTION' and tag == 'NAME' then
        if en[1] and tr[1] then react_name[en[1]] = tr[1] end
        return true
    end
end

local function set_map(obj, key, map)
    local ok, cur = pcall(function() return obj[key] end)
    if ok and cur and map[cur] then return set(obj, key, cur, map[cur]) end
    return false
end

local function apply_by_value()
    for _, c in ipairs(raws.creatures.all) do
        for _, ca in ipairs(c.caste) do
            for _, bp in ipairs(ca.body_info.body_parts) do
                for _, p in ipairs(bp.name_singular) do set_map(p, 'value', bp_sing) end
                for _, p in ipairs(bp.name_plural) do set_map(p, 'value', bp_plur) end
            end
        end
    end
    all_materials(function(m)
        for _, st in ipairs(STATES) do
            set_map(m.state_name, st, mat_name)
            set_map(m.state_adj, st, mat_adj)
        end
    end)
    for _, r in ipairs(raws.reactions.reactions) do set_map(r, 'name', react_name) end
end

-- ---- Reading the table --------------------------------------------------------
local f = assert(io.open(TABLE, 'rb'))
local total, applied, byctx = 0, 0, {}
local body_done = {}
for line in f:lines() do
    local cols = split(line, '\t')
    if #cols == 4 then
        total = total + 1
        local ctx_full, tag = cols[1], cols[2]
        local en, tr = split(cols[3], SEP), split(cols[4], SEP)
        local kind, id = ctx_full:match('^([^:]+):(.*)$')
        local hit = false
        if kind == 'BODY' or kind == 'MATERIAL_TEMPLATE' or kind == 'REACTION' then
            local key = kind .. tag .. cols[3]
            if not body_done[key] then
                body_done[key] = true
                hit = by_value(kind, tag, en, tr)
            else
                hit = true -- same token already applied for another context
            end
        else
            local obj, h
            if kind == 'CREATURE' then obj, h = creatures[id], handlers.CREATURE
            elseif kind == 'PLANT' then obj, h = plants[id], handlers.PLANT
            elseif kind == 'INORGANIC' then obj, h = inorganics[id], handlers.INORGANIC
            elseif kind and kind:match('^ITEM_') then obj, h = itemdefs[id], handlers.ITEM
            elseif kind == 'BUILDING_WORKSHOP' then obj, h = workshops[id], handlers.BUILDING_WORKSHOP
            elseif kind == 'COLOR' then obj, h = colors[id], handlers.COLOR
            elseif kind == 'SHAPE' then obj, h = shapes[id], handlers.SHAPE
            end
            if obj and h then hit = h(obj, tag, en, tr) end
        end
        if hit then applied = applied + 1 end
        local k = (kind or '?') .. ' ' .. tag
        byctx[k] = byctx[k] or {0, 0}
        byctx[k][1] = byctx[k][1] + 1
        if hit then byctx[k][2] = byctx[k][2] + 1 end
    end
end
f:close()
apply_by_value()

-- ---- Extras: names missing from dfint (tools/build.py extras) -----------------
-- English -> French, applied by value to any raw text still in English
local comp, ncomp, before = {}, 0, changed
local cf = io.open(OUT .. 'extras.tsv', 'rb')
if cf then
    for line in cf:lines() do
        local en, tr = line:match('^([^\t]+)\t([^\t]+)$')
        if en then comp[en] = tr; ncomp = ncomp + 1 end
    end
    cf:close()
    local function strs(obj, keys) for _, k in ipairs(keys) do set_map(obj, k, comp) end end
    for _, c in ipairs(raws.creatures.all) do
        strs(c.name, {0, 1, 2}); strs(c.general_child_name, {0, 1}); strs(c.general_baby_name, {0, 1})
        for _, ca in ipairs(c.caste) do
            strs(ca.caste_name, {0, 1, 2}); strs(ca.child_name, {0, 1}); strs(ca.baby_name, {0, 1}); strs(ca, {'description'})
        end
    end
    all_materials(function(m)
        for _, st in ipairs(STATES) do
            set_map(m.state_name, st, comp)
            set_map(m.state_adj, st, comp)
        end
        set_map(m, 'gem_name1', comp); set_map(m, 'gem_name2', comp)
    end)
    for _, p in ipairs(raws.plants.all) do
        strs(p, {'name', 'name_plural', 'adj', 'seed_singular', 'seed_plural'})
        for _, g in ipairs(p.growths) do strs(g, {'name', 'name_plural'}) end
    end
    for _, it in ipairs(raws.itemdefs.all) do strs(it, {'name', 'name_plural', 'adjective'}) end
    for _, r in ipairs(raws.reactions.reactions) do set_map(r, 'name', comp) end
    for _, b in ipairs(raws.buildings.all) do set_map(b, 'name', comp) end
    for _, c in ipairs(raws.descriptors.colors) do set_map(c, 'name', comp) end
    for _, s in ipairs(raws.descriptors.shapes) do strs(s, {'name', 'name_plural'}) end
end
print(('trad raws : compléments %d entrées, %d champs'):format(ncomp, changed - before))

if not dry then state.applied = true end

-- Lists for item name ordering by the language grammar (order_dyn.tsv):
--  M<TAB>material name as DF puts it before the item ("schiste", "cuir")
--  C<TAB>creature or plant adjective put before a generic material
--        ("crapaud" in "crapaud cuir")
-- DF builds "[creature] [material] [item]", in French the plugin rewrites it as
-- "[item] en/de [material] de [creature]". Words marked X in order.tsv are never
-- materials ("none" is "aucun", otherwise "Aucun travail" would become "Travail en aucun")
if not dry then
    local seen, out = {}, assert(io.open(OUT .. 'order_dyn.tsv', 'wb'))
    local NOT_MATERIAL = {}
    local of = io.open(OUT .. 'order.tsv', 'rb')
    if of then
        for line in of:lines() do
            local w = line:match('^X\t([^\t\r]+)')
            if w then NOT_MATERIAL[w] = true end
        end
        of:close()
    end
    local function emit(kind, s)
        if s and s ~= '' and not s:find('[%d%[%]]') and not NOT_MATERIAL[s] then
            local k = kind .. s
            if not seen[k] then seen[k] = true; out:write(kind, '\t', s, '\n') end
        end
    end
    all_materials(function(m)
        for _, st in ipairs(STATES) do
            emit('M', m.state_adj[st])
            emit('M', m.state_name[st])
        end
    end)
    for _, c in ipairs(raws.creatures.all) do emit('C', c.name[2]); emit('C', c.name[0]) end
    for _, p in ipairs(raws.plants.all) do emit('C', p.adj); emit('C', p.name) end
    out:close()
end
print(('trad raws : %d jetons dans la table, %d appliqués, %d champs %s'):format(
    total, applied, changed, dry and 'à changer (simulation)' or 'changés'))
local keys = {}
for k in pairs(byctx) do keys[#keys + 1] = k end
table.sort(keys, function(a, b) return byctx[a][1] > byctx[b][1] end)
for i = 1, math.min(#keys, 25) do
    local k = keys[i]
    print(('  %-28s %5d / %5d'):format(k, byctx[k][2], byctx[k][1]))
end
