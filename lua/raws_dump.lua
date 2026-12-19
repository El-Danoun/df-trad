-- Writes the displayable texts of the loaded raws (after translation) to spot the ones
-- still in English: "TYPE<TAB>id<TAB>field<TAB>value", in the game encoding
-- Usage: lua -f raws_dump.lua <output file>  (then py tools/build.py <lang> extras)
local raws = df.global.world.raws
local out = assert(io.open(assert(({...})[1], 'fichier de sortie attendu'), 'wb'))
local n = 0
local function w(kind, id, field, v)
    if type(v) == 'string' and v ~= '' then
        out:write(kind, '\t', tostring(id), '\t', field, '\t', (v:gsub('[\t\n]', ' ')), '\n')
        n = n + 1
    end
end
local STATES = {'Solid', 'Liquid', 'Gas', 'Powder', 'Paste', 'Pressed'}
local function mat(kind, id, m)
    for _, st in ipairs(STATES) do
        w(kind, id, 'state_name.' .. st, m.state_name[st])
        w(kind, id, 'state_adj.' .. st, m.state_adj[st])
    end
end
for _, c in ipairs(raws.creatures.all) do
    local id = c.creature_id
    for i = 0, 2 do w('CREATURE', id, 'name' .. i, c.name[i]) end
    for i = 0, 1 do w('CREATURE', id, 'child' .. i, c.general_child_name[i]) end
    for i = 0, 1 do w('CREATURE', id, 'baby' .. i, c.general_baby_name[i]) end
    for _, ca in ipairs(c.caste) do
        for i = 0, 2 do w('CREATURE', id, 'caste_name' .. i, ca.caste_name[i]) end
        w('CREATURE', id, 'description', ca.description)
        for i = 0, 1 do w('CREATURE', id, 'caste_child' .. i, ca.child_name[i]) end
        for i = 0, 1 do w('CREATURE', id, 'caste_baby' .. i, ca.baby_name[i]) end
        for _, a in ipairs(ca.body_info.attacks) do w('CREATURE', id, 'verb2', a.verb_2nd); w('CREATURE', id, 'verb3', a.verb_3rd) end
    end
    for _, m in ipairs(c.material) do mat('CREATURE', id, m) end
end
for _, p in ipairs(raws.plants.all) do
    local id = p.id
    w('PLANT', id, 'name', p.name); w('PLANT', id, 'name_plural', p.name_plural); w('PLANT', id, 'adj', p.adj)
    w('PLANT', id, 'seed_singular', p.seed_singular); w('PLANT', id, 'seed_plural', p.seed_plural)
    for _, g in ipairs(p.growths) do w('PLANT', id, 'growth', g.name); w('PLANT', id, 'growth_plural', g.name_plural) end
    for _, m in ipairs(p.material) do mat('PLANT', id, m) end
end
for _, i in ipairs(raws.inorganics.all) do
    mat('INORGANIC', i.id, i.material)
    w('INORGANIC', i.id, 'gem_name1', i.material.gem_name1)
    w('INORGANIC', i.id, 'gem_name2', i.material.gem_name2)
end
for _, it in ipairs(raws.itemdefs.all) do
    w('ITEM', it.id, 'name', it.name)
    pcall(function() w('ITEM', it.id, 'name_plural', it.name_plural) end)
    pcall(function() w('ITEM', it.id, 'adjective', it.adjective) end)
end
for _, r in ipairs(raws.reactions.reactions) do w('REACTION', r.code, 'name', r.name) end
for _, b in ipairs(raws.buildings.all) do w('BUILDING', b.code, 'name', b.name) end
for _, c in ipairs(raws.descriptors.colors) do w('COLOR', c.id, 'name', c.name) end
for _, s in ipairs(raws.descriptors.shapes) do w('SHAPE', s.id, 'name', s.name); w('SHAPE', s.id, 'name_plural', s.name_plural) end
out:close()
print(('raws_dump: %d textes écrits'):format(n))
