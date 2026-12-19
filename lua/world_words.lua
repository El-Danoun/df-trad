-- World names translated: replaces in memory the English forms of the DF language words
-- (world.raws.language.words) with the ones from words.tsv, so DF builds for example
-- "Le Sombre Joyau" instead of "The Dark Jewel". The plugin then agrees article and
-- adjectives ("L'Ombre Éternelle"). Nothing is written to disk, the original forms are
-- kept in _G.__trad_words
-- Usage: lua -f world_words.lua <words.tsv> [revert]  or  lua -f world_words.lua - forget

local path, mode = ...
local words = df.global.world.raws.language.words
local saved = rawget(_G, '__trad_words')

local function revert()
    if not saved then return 0 end
    local n = 0
    for i, forms in pairs(saved) do
        local w = words[i]
        if w then
            for k, v in pairs(forms) do w.forms[k] = v end
            n = n + 1
        end
    end
    rawset(_G, '__trad_words', nil)
    saved = nil
    return n
end

if mode == 'forget' then  -- new world loaded: the kept forms are the old world's
    rawset(_G, '__trad_words', nil)
    return
end
if mode == 'revert' then
    print(('trad : %d mots de la langue de DF remis en anglais'):format(revert()))
    return
end
revert()

local f = io.open(path, 'rb')
if not f then qerror('trad : fichier introuvable ' .. tostring(path)) end
local tr = {}
for line in f:lines() do
    line = line:gsub('\r$', '')
    local cols = {}
    for c in (line .. '\t'):gmatch('([^\t]*)\t') do cols[#cols + 1] = c end
    tr[cols[1]] = cols
end
f:close()

-- columns: 1 WORD, 2 noun, 3 plural, 4 adj_m, 5 adj_f, 6 gender, 7 pres, 8 pp, 9 ppr
local POS = df.part_of_speech
local map = {
    [POS.Noun] = 2, [POS.NounPlural] = 3, [POS.Adjective] = 4, [POS.Prefix] = 2,
    [POS.Verb] = 7, [POS.Verb3rdPerson] = 7, [POS.VerbPast] = 8, [POS.VerbPassive] = 8, [POS.VerbGerund] = 9,
}
saved = {}
local n = 0
for i, w in ipairs(words) do
    local c = tr[w.word]
    if c then
        local old = {}
        for pos, col in pairs(map) do
            local v = c[col]
            if pos == POS.Prefix and (not v or v == '') then v = c[4] end
            if v and v ~= '' and w.forms[pos] ~= '' then
                old[pos] = w.forms[pos]
                w.forms[pos] = v
            end
        end
        if next(old) then
            saved[i] = old
            n = n + 1
        end
    end
end
rawset(_G, '__trad_words', saved)
print(('trad : %d mots de la langue de DF traduits sur %d'):format(n, #words))
