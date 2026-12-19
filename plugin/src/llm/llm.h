// Translations by the local LLM, in the background
//
// A text is turned into a template (proper names -> [N1], decorated items -> [O1]): that's the
// cache key. If it's not in the cache, it goes into a queue handled by worker threads that only do
// the HTTP requests, everything else (cache, waits, names) lives in the simulation thread
// When the translation arrives, we check the markers, put the values back, and whoever
// was waiting gets notified. Meanwhile, the text keeps its dictionary version
//
// The cache (the language's llm_cache.tsv) grows while playing and is never shipped prefilled
#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace DFHack {
class color_ostream;
}

namespace trad::llm {

// What a requester waits for: marker values, and what to do with the filled text
struct Wait {
    std::vector<std::string> names, items; // values of [N#] and [O#], language encoding
    bool multi = false;                    // a name can come back several times (Legends)
    std::function<void(const std::string &)> on_ready;
};

bool start(DFHack::color_ostream &out);
void stop(bool kill_server);
bool on();
void status(DFHack::color_ostream &out);

// Simulation thread, every frame: applies the translations that arrived
void update();

// ---- Cache and queue -------------------------------------------------------------------
const std::string *cached(const std::string &key);
void forget(const std::string &key);
bool pending(const std::string &key);
// Asks for the translation of key (user message, UTF-8) if it's neither cached nor in progress,
// adds w to key's waits. plain: text with no markers (sentence piece)
void request(const std::string &key, const std::string &user, Wait w, bool plain = false);

// ---- Templates -------------------------------------------------------------------------
// Replaces decorated items and known proper names with markers
std::string make_template(const std::string &text, std::vector<std::string> &names, std::vector<std::string> &items);
// Puts the values back, false if the markers don't match exactly
bool fill_template(const std::string &translated, const Wait &w, std::string &out);
// Sentence glossary (UTF-8): known groups of 1 to 4 words, longest first
std::string glossary(const std::string &utf8);

// Sex of a figure known by name ('f', 'm' or 0)
char sex_of(const std::string &name);

// Puts back in English the pieces the string hooks translated since the last frame:
// the model translates the original English better than the dictionary's word by word
class Untranslator {
public:
    void build();
    bool ready() const { return any_; }
    std::string apply(const std::string &s) const;

private:
    std::vector<std::pair<std::string, std::string>> by_char_[256]; // translated -> English, longest first
    bool any_ = false;
};

bool is_word_char(unsigned char c);

} // namespace trad::llm
