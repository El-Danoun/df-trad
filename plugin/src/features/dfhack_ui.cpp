#include "dfhack_ui.h"

#include "../core/charset.h"
#include "../core/dictionary.h"
#include "../core/translator.h"
#include "../paths.h"

#include "Core.h"
#include "LuaTools.h"

#include <atomic>
#include <fstream>
#include <memory>
#include <mutex>
#include <set>
#include <unordered_map>
#include <unordered_set>

using DFHack::color_ostream;

namespace trad::dfhack_ui {
namespace {

std::shared_ptr<const Dictionary> g_ui; // replaced as a whole
std::mutex g_ui_mutex;                  // for threads other than the Lua one (translate_utf8)
std::atomic<bool> g_on{true};
std::mutex g_miss_mutex;
std::unordered_set<std::string> g_misses;
std::atomic<uint64_t> g_calls{0}, g_hits{0}, g_gen{0};

std::shared_ptr<const Dictionary> dict() {
    std::lock_guard<std::mutex> lk(g_ui_mutex);
    return g_ui;
}

// Text to translate? At least two lowercase letters in a row, and not a tool name
bool worth(const std::string &s) {
    if (s.size() < 2 || s.size() > 300)
        return false;
    if (s.find(' ') == std::string::npos) { // a single word: tool name ("autobutcher") or path?
        bool tool_like = true;
        for (char c : s)
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '/' || c == '.' || c == '_'))
                tool_like = false;
        if (tool_like)
            return false;
    }
    for (size_t i = 0; i + 1 < s.size(); ++i)
        if (s[i] >= 'a' && s[i] <= 'z' && s[i + 1] >= 'a' && s[i + 1] <= 'z')
            return true;
    return false;
}

void note_miss(const std::string &s) {
    if (!worth(s))
        return;
    std::lock_guard<std::mutex> lk(g_miss_mutex);
    if (g_misses.size() < 50000)
        g_misses.insert(s);
}

// Translation or empty string. Edge spaces are kept as is ("Filter: ")
std::string lookup(const Dictionary &d, const std::string &s) {
    size_t a = s.find_first_not_of(' ');
    if (a == std::string::npos)
        return "";
    size_t b = s.find_last_not_of(' ');
    auto t = d.find(s.data() + a, b + 1 - a);
    return t ? s.substr(0, a) + *t + s.substr(b + 1) : "";
}

} // namespace

bool load(color_ostream &out) {
    std::string err;
    auto d = Dictionary::load(paths::data("ui.tsv"), false, err);
    {
        std::lock_guard<std::mutex> lk(g_ui_mutex);
        g_ui = d;
    }
    g_gen.fetch_add(1);
    if (!d) {
        out.print("trad: pas de textes DFHack ({})\n", err);
        return false;
    }
    out.print("trad: {} textes de l'interface DFHack\n", d->size());
    return true;
}

void wrap(color_ostream &out) { DFHack::Core::getInstance().runCommand(out, "lua -f " + paths::lua("dfhack_ui.lua")); }

void unwrap(color_ostream &out) {
    DFHack::Core::getInstance().runCommand(out, "lua -f " + paths::lua("dfhack_ui.lua") + " unwrap");
}

void set_enabled(bool on) {
    g_on = on;
    g_gen.fetch_add(1);
}

int ui_tr(lua_State *L) {
    size_t n = 0;
    const char *p = lua_tolstring(L, 1, &n);
    if (!p || !g_on) {
        lua_pushnil(L);
        return 1;
    }
    std::string s(p, n);
    g_calls.fetch_add(1, std::memory_order_relaxed);
    std::string t;
    if (auto d = dict())
        t = lookup(*d, s);
    if (t.empty()) // the game dictionary already knows some of the DFHack words ("Cancel")
        if (const Dictionary *d = translator::dictionary())
            if (auto hit = d->find(s)) {
                t = *hit;
                if (t.find('*') != std::string::npos) // agreement marks: default form
                    if (const Rules *r = translator::rules())
                        r->apply(t);
            }
    if (t.empty()) {
        note_miss(s);
        lua_pushnil(L);
        return 1;
    }
    g_hits.fetch_add(1, std::memory_order_relaxed);
    lua_pushlstring(L, t.data(), t.size());
    return 1;
}

int ui_gen(lua_State *L) {
    lua_pushinteger(L, (lua_Integer)(g_on ? g_gen.load() : -1));
    return 1;
}

// The returned pointer stays valid as long as the plugin is loaded (per-thread cache, never flushed
// for the same string). Callable from any thread
const char *translate_utf8(const char *s) {
    if (!s || !*s || !g_on)
        return s;
    thread_local std::unordered_map<std::string, std::string> cache;
    thread_local uint64_t cache_gen = ~0ull;
    thread_local std::vector<std::unique_ptr<std::string>> keep; // old values still referenced
    uint64_t gen = g_gen.load();
    if (gen != cache_gen) {
        for (auto &[k, v] : cache)
            keep.push_back(std::make_unique<std::string>(std::move(v)));
        cache.clear();
        cache_gen = gen;
    }
    auto it = cache.find(s);
    if (it != cache.end())
        return it->second.empty() ? s : it->second.c_str();
    std::string cp = charset::from_utf8(s), res;
    if (auto d = dict()) {
        std::string t = lookup(*d, cp);
        if (!t.empty())
            res = charset::to_utf8(t);
    }
    if (res.empty())
        note_miss(cp);
    auto &slot = cache[s];
    slot = res;
    return res.empty() ? s : slot.c_str();
}

void save_misses(color_ostream &out, const std::string &path) {
    std::set<std::string> all; // we keep what's already in the file (several sessions)
    for (auto &c : read_tsv(path))
        if (!c.empty() && !c[0].empty())
            all.insert(c[0]);
    {
        std::lock_guard<std::mutex> lk(g_miss_mutex);
        for (auto &s : g_misses)
            if (s.find('\n') == std::string::npos && s.find('\t') == std::string::npos)
                all.insert(s);
    }
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    for (auto &s : all)
        f << s << "\n";
    out.print("trad: {} textes DFHack sans traduction écrits dans {}\n", all.size(), path);
}

void status(color_ostream &out) {
    auto d = dict();
    size_t miss;
    {
        std::lock_guard<std::mutex> lk(g_miss_mutex);
        miss = g_misses.size();
    }
    out.print("trad: interface DFHack {} ; {} textes, {} demandes, {} traduites, {} sans traduction\n",
              g_on ? "traduite" : "en anglais", d ? d->size() : 0, g_calls.load(), g_hits.load(), miss);
}

} // namespace trad::dfhack_ui
