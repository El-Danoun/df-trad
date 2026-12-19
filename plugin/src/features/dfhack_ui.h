// Texts of the DFHack interface (overlay, tool windows) and of other plugins
//
// DFHack doesn't go through graphicst::addst: its Lua windows write with
// dfhack.screen.paintString and build their widgets in Lua. lua/dfhack_ui.lua wraps
// these functions and asks for the translation here (Lua function ui_tr), with a cache on the Lua side
// Dictionary: the language's ui.tsv. Texts with no translation are recorded, "ui save"
// writes them out to translate them outside the game (tools/extract_ui.py, tools/draft_ui.py)
#pragma once

#include <string>

struct lua_State;

namespace DFHack {
class color_ostream;
}

namespace trad::dfhack_ui {

bool load(DFHack::color_ostream &out);
void wrap(DFHack::color_ostream &out);   // installs the Lua wrappers
void unwrap(DFHack::color_ostream &out); // puts the DFHack functions back (before disabling the plugin)

void set_enabled(bool on);
void save_misses(DFHack::color_ostream &out, const std::string &path);
void status(DFHack::color_ostream &out);

// Lua: ui_tr(text) -> translation or nil, ui_gen() -> dictionary number (-1: off)
int ui_tr(lua_State *L);
int ui_gen(lua_State *L);

// Other plugins (UTF-8), see plugin.cpp: trad_tr_utf8
const char *translate_utf8(const char *s);

} // namespace trad::dfhack_ui
