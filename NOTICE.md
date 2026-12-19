# Credits and licenses

The code of this repo is under the MIT license (see `LICENSE`). It builds on the work of other projects, each keeping its own license

| Project | Role | License |
|---|---|---|
| [dfint](https://github.com/dfint) (autobuild, update-data) | Community dictionaries of the game texts and raws, made on Transifex, addresses of the DF functions | Data with no published license : it's **not** in this repo, `tools/fetch_dfint.py` downloads it when building the data |
| [MinHook](https://github.com/TsudaKageyu/minhook) | Hooks on DF functions (submodule `plugin/third_party/minhook`) | BSD 2-Clause |
| [DFHack](https://github.com/DFHack/dfhack) | The plugin is built as an external DFHack plugin | zlib |
| [llama.cpp](https://github.com/ggml-org/llama.cpp) | Local LLM server (optional, not shipped) | MIT |
| Language model (`.gguf`) | Translation of generated texts (optional, not shipped) | the chosen model's |

Thanks to the dfint translators : without their dictionary, this project would start from scratch

Dwarf Fortress is a game by Bay 12 Games, published by Kitfox Games. This project isn't affiliated with either of them
