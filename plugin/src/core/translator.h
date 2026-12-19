// Core of the translation: what the hooks call for each DF string
//
// Built strings (std::string::assign/append/ctor): exact dictionary only, that's
// what translates the pieces of composed texts. Drawn strings (addst): dictionary,
// then item name order, rules, world names and case from the language, with a per
// thread cache. Read from every DF thread: tables are only replaced with hooks off
#pragma once

#include "../lang/language.h"
#include "dictionary.h"
#include "rules.h"

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace DFHack {
class color_ostream;
}

namespace trad::translator {

// Loads the data of the active language (paths::language()): font slots, dictionary,
// rules, grammar. Call it with hooks off
bool load(DFHack::color_ostream &out, const std::string &dict_path = "");

Language &language();
const Dictionary *dictionary();
const Rules *rules();
const std::string &dictionary_path();

// Table number: changes on each load and each time an option that changes the output
// is toggled, translation caches are flushed when it changes
uint64_t generation();
void invalidate();

// Hooks.
const std::string *translate_drawn(const std::string *s);
void translate_raw(const char *&src, size_t &n);

// Announcement text: rules and world names (without the drawn strings cache)
bool polish(std::string &s);

// Words already in the target language, put there by the plugin (Legends): the dictionary would
// take them for English ("son", "a")
void protect_words(const std::vector<std::string> &words);

// Replacements made by the string hooks (translation -> original English), recorded when
// record_substitutions is true: they let us put a text back in English (LLM)
void record_substitutions(bool on);
std::vector<std::pair<std::string, std::string>> substitutions();
void clear_substitutions();

// Drawn strings with no translation ("misses on"), to fill in the dictionary
void record_misses(bool on);
bool recording_misses();
std::vector<std::string> misses();
void clear_misses();

struct Stats {
    uint64_t draw_calls, draw_hits, string_calls, string_hits, polished, reorders;
};
Stats stats();

} // namespace trad::translator
