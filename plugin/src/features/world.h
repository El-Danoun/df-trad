// Loaded world data translated in memory by Lua scripts, on each load (DF
// reads the raws again from the save):
// - lua/raws.lua: names from the raws (creatures, plants, materials, items, workshops...)
// - lua/world_words.lua: words of the DF language, that DF builds world names from
#pragma once

namespace DFHack {
class color_ostream;
}

namespace trad::world {

void on_world_loaded(DFHack::color_ostream &out); // forgets the old world and translates the new one
void refresh(DFHack::color_ostream &out);         // language data read again: revert then apply again
void apply_words(DFHack::color_ostream &out);     // language words (world already loaded)
void set_names(DFHack::color_ostream &out, bool on); // world names translated or original

} // namespace trad::world
