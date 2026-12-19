# df-trad, Dwarf Fortress translated live

A DFHack plugin that translates Dwarf Fortress while you play, without touching the game files

For now there's French, but the plugin is built so a new language can be added without touching the C++ (see [CONTRIBUTING.md](CONTRIBUTING.md))

It works in two layers :

• fixed text (menus, buttons, creature, material and item names) goes through a dictionary, built from the [dfint](https://github.com/dfint) one and fixed by hand

• text the game generates (announcements, dwarf sheets, Legends mode) goes to a small LLM running locally, and every translation is cached so it's never asked twice

Everything happens in memory at launch, so uninstalling is just removing the plugin

> Alpha : it's playable, but expect English leftovers, odd phrasing here and there, and labels a bit too long for their box. Feedback welcome in the issues


## What gets translated

• the game UI, with label widths adjusted so French doesn't spill over

• raw names (creatures, plants, materials, items, workshops), put back in French order : « cuir de crapaud » instead of « crapaud cuir »

• world names (« L'Ombre Éternelle »), dates, professions in the feminine for female dwarves, the powers and curses made up for each world

• DFHack windows (overlay, tools), and other plugins can ask for a translation through `trad_tr_utf8`

• with the LLM : announcements and their tooltips, sheets (thoughts, health, description), Legends

Capital letters with accents (À, É, Ê…) and œ are missing from the DF font, so the plugin draws them itself at startup


## Requirements

• Windows, Dwarf Fortress 0.53.18 (Steam) and DFHack 53.18-r1

The plugin checks the executable version and refuses to enable on another one, because the addresses of the functions it hooks change with every version

• for the LLM (optional) : a GPU with ~10 GB of memory, [llama.cpp](https://github.com/ggml-org/llama.cpp) and a `.gguf` model

I use Ministral 3 14B Instruct (Q4_K_M), it was the best one on a bench of ~250 real announcements from a game, at ~0.5 s per sentence without hurting the FPS


## Install

Grab the zip from the [releases](https://github.com/El-Danoun/df-trad/releases) and copy its content into the Dwarf Fortress folder (the one with `Dwarf Fortress.exe`), merging the `hack` and `dfhack-config` folders

At launch, DFHack enables the plugin by itself (`dfhack-config/init/dfhack_trad.init`)

For the LLM, put llama.cpp in `hack/trad/llama/bin` and the model in `hack/trad/llama/models`, then in the DFHack console :

```
trad llm on
```

The server starts by itself and stops with the game
If you want it on every time, uncomment the line in `dfhack_trad.init`

Uninstall : delete `hack/plugins/trad.plug.dll`, the `hack/trad` folder and `dfhack-config/init/dfhack_trad.init`


## Commands

```
trad                       state and counters
trad llm on|off            generated texts translated by the LLM
trad sheets on|off         figure and item sheets
trad legends on|off        Legends mode
trad ui on|off             DFHack windows
trad names on|off          world names translated or original
trad font on|off           letters added to the font
trad lang <code>           switch language (data in hack/trad/<code>/)
trad reload                read the language data again
trad test <text>           see how a text comes out, as if it was drawn
```


## Known limits

• string hooks translate pieces of text before DF puts them together, so some translated texts end up in the save (the announcement log for example)

• a few screens draw without going through the hooked functions, their item names stay in English order (a dwarf's Items tab)

• the LLM can get things wrong, mostly agreement, and its translations stay cached
To redo one, remove its line from `llm_cache.tsv`


## Credits

Thanks to the [dfint](https://github.com/dfint) community, their dictionaries are where all of this starts
Licenses of the projects used are in [NOTICE.md](NOTICE.md), the code of this repo is under the MIT license
