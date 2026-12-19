# Contributing

Everything you need to build the plugin, build the data, fix the translation or add a language


## How it's laid out

```
plugin/src/core/       hooks in DF, dictionary, rules, label width, encoding
plugin/src/lang/       grammar specific to each language (lang/fr)
plugin/src/llm/        llama.cpp server, translation queue, templates, cache
plugin/src/features/   announcements, sheets, Legends, DFHack windows, font, loaded world
plugin/src/plugin.cpp  console commands and plugin lifecycle
lua/                   scripts run by the plugin (raws, language words, DFHack windows)
langs/<code>/          sources of a language
tools/                 data build and LLM drafts
scripts/               hot reload and packaging
```

Each module explains what it does at the top of its `.h`


## Build the plugin

It builds as an external DFHack plugin, so you need the DFHack sources (tag `53.18-r1`) with a working build, see [their doc](https://docs.dfhack.org/en/stable/docs/dev/compile/Compile.html)

```
git clone --recurse-submodules https://github.com/El-Danoun/df-trad.git
```

Then in `dfhack/plugins/external/CMakeLists.txt` :

```
add_subdirectory(<path to this repo>/plugin trad)
```

And build the `trad` target like the rest of DFHack, it outputs `trad.plug.dll` in `build/plugins/external/trad/`

In dev, the plugin reads its data straight from the repo (`build/data`, `lua/`), and `scripts/deploy.ps1` reloads it in a running game :

```
.\scripts\deploy.ps1 -DFHackBuild C:\dev\dfhack\build -Llm
```

For the LLM in dev, it looks for llama.cpp in `build/llama` (a link to your llama.cpp folder does the job)


## Build the data

A language's data starts from the sources in `langs/<lang>/`, written and reviewed by hand, and ends up in `build/data/<lang>/`, in the game encoding

```
py tools/fetch_dfint.py fr
py tools/build.py fr
```

`fetch_dfint.py` downloads the two dfint dictionaries (exe texts and raws)
They're not in the repo : it's the dfint community's work, with no published license, so we fetch them at build time instead of redistributing them

`build.py` runs every step, or only the ones you give it (`py tools/build.py fr rules ui`), the list is in `py tools/build.py --help`

The LLM cache (`llm_cache.tsv`) is never built or shipped, it fills up while playing

Then the package :

```
.\scripts\package.ps1 -Lang fr -DFHackBuild C:\dev\dfhack\build
```


## Fix the translation

The files to touch are all in `langs/fr/`, in UTF-8, one "English<TAB>translation" per line most of the time :

• `dict_corrections.txt` : fixes for the dfint dictionary, they win over it

• `rules.txt` : regex rules applied after the dictionary (agreement, ordinals, dates…)

• `shorts.txt` : short forms for texts that overflow (`trad overflow save` gives the list)

• `extras.txt` : raw names dfint doesn't have

• `order.txt` : item name order, and adjectives that go after the noun

• `interactions.txt` : vocabulary for the powers and curses made up for each world

• `ui_draft.tsv` and `ui_corrections.txt` : DFHack windows

• `words_draft.tsv`, `verbs_draft.tsv`, `words_corrections.txt` : words of the DF language, world names come from them

• `prompts.txt` : the instructions given to the LLM

Drafts (`*_draft.tsv`) come from the LLM, through `tools/draft_ui.py`, `tools/draft_words.py` and `tools/draft_terms.py`
They keep what's already reviewed, so you can run them again without losing your review, but I think it's worth reading them before merging them in

After a change : `py tools/build.py fr <step>` then `trad reload` in game, no need to restart DF

To find what's still in English :

```
trad overflow save         texts too wide for their room -> traces/debordements.txt
trad misses on / save      drawn texts with no translation -> traces/manquants.txt
trad ui save               DFHack texts with no translation -> traces/ui_manquants.txt
trad trace 200 / save      the next 200 draw calls, with their position
```

For raw names still in English, `lua/raws_dump.lua` writes every name loaded in game to a file, put it in `build/work/fr/raws_current.tsv`, and the `extras` step lists what's still missing (`build/work/fr/extras_missing.txt`) while composing what it can (creature young, dyes, flours…)


## New DF version

The plugin hooks 6 functions of the exe, their addresses are in `plugin/src/core/df_version.h`, along with the expected exe timestamp

On every DF version, take them from the offsets published by dfint ([update-data](https://github.com/dfint/update-data), `store/offsets/`) and update the timestamp
The plugin tells you which one it finds if it refuses to enable


## Add a language

A priori no need to touch the plugin for most of the work :

1. Create `langs/<code>/` with a `config.json` (language name on dfint's side), starting from the French one

2. `glyphs.tsv` : the letters the DF CP437 font doesn't have, on the same slots as the dfint font for that language (the dfint dictionary already writes those bytes)

3. `prompts.txt` : the LLM instructions, translated and adapted to the language

4. `py tools/fetch_dfint.py <code>` then `py tools/build.py <code>`, and the fix files as you play

5. `hack/trad/language.txt` holds the language code, or `trad lang <code>` in game

Grammar plugs in at two places, only if the language needs it :

• `langs/<code>/grammar.py`, to build the data (profession feminines, plurals, noun gender…), see the French one

• a class derived from `Language` in `plugin/src/lang/<code>/`, for what happens in game (item name order, world name agreement, profession feminines), to register in `make_language`
Without it the plugin just does dictionary, rules and LLM, which already works pretty well


## Commits

Small commits, one change each, with a message that says what changes for the player or the maintainer
