// DF text encoding: CP437, plus the letters the language puts in unused
// font slots (the language's glyphs.tsv: "À" on ╖, "œ" on ½...)
//
// Every string in the plugin is in this encoding (it's what DF draws). The
// conversions to UTF-8 are for the LLM, DFHack and the other plugins
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace trad::charset {

// Letter added to the font, and how to draw it from existing glyphs
struct ExtraGlyph {
    enum class Recipe { Accent, Ligature };
    uint8_t slot = 0;   // reused CP437 slot
    uint32_t code = 0;  // Unicode character shown
    Recipe recipe = Recipe::Accent;
    uint8_t base = 0;   // Accent: capital, Ligature: first letter
    uint8_t second = 0; // Accent: accented lowercase that lends its accent, Ligature: second letter
};

// Reads the language slots (UTF-8: "slot<TAB>character<TAB>recipe"). No file:
// CP437 only. Call it with hooks off: the case tables are rebuilt
bool load(const std::string &path, std::string &err);
const std::vector<ExtraGlyph> &extra_glyphs();

uint32_t to_unicode(uint8_t c);
uint8_t from_unicode(uint32_t code); // 0: missing
std::string to_utf8(const std::string &s);
std::string from_utf8(const std::string &s); // missing letters: closest form, otherwise "?"
void put_utf8(std::string &out, uint32_t code);

uint8_t upper(uint8_t c);
uint8_t lower(uint8_t c);
bool is_upper(uint8_t c);
bool is_lower(uint8_t c);
bool is_letter(uint8_t c);
std::string lower(const std::string &s);
bool starts_with_vowel(const std::string &s); // vowel or h, accents included

} // namespace trad::charset
