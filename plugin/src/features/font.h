// Language letters added to the DF font (glyphs.tsv slots), in memory
#pragma once

#include <cstdint>

namespace DFHack {
class color_ostream;
}

namespace trad::font {

int on();     // builds the glyphs in every loaded font, returns the number of fonts
void off();   // puts the original tables back
void check(); // simulation thread: rebuilds if DF reloaded its fonts
void dump(DFHack::color_ostream &out, uint8_t ch); // text preview of a glyph

} // namespace trad::font
