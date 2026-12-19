-- Lists profession names (exe labels, singular and plural) and the positions
-- of the world's entities (masculine / feminine, singular / plural), one per line, in the game encoding
-- Usage: lua -f professions_dump.lua <output file>
local out = assert(({...})[1], "fichier de sortie attendu")
local seen, list = {}, {}
local function add(s) if s and s ~= '' and not seen[s] then seen[s] = true; table.insert(list, s) end end
for i = df.profession._first_item, df.profession._last_item do
    local a = df.profession.attrs[i]
    if a then add(a.caption); pcall(function() add(a.caption_plural) end) end
end
for _, e in ipairs(df.global.world.entities.all) do
    for _, p in ipairs(e.positions.own) do
        for k = 0, 1 do add(p.name[k]); add(p.name_female[k]); add(p.name_male[k]); add(p.spouse[k]); add(p.spouse_female[k]); add(p.spouse_male[k]) end
    end
end
local f = io.open(out, 'wb')
for _, s in ipairs(list) do f:write(s, '\n') end
f:close()
print(#list .. ' noms -> ' .. out)
