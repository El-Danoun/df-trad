#include "translator.h"

#include "../paths.h"
#include "charset.h"

#include "ColorText.h"

#include <atomic>
#include <mutex>
#include <shared_mutex>
#include <unordered_map>
#include <unordered_set>

using DFHack::color_ostream;

namespace trad::translator {
namespace {

std::unique_ptr<Language> g_lang = std::make_unique<Language>();
std::shared_ptr<const Dictionary> g_dict;
std::shared_ptr<const Rules> g_rules;
std::string g_dict_path;
std::atomic<uint64_t> g_gen{1};

std::atomic<uint64_t> g_calls{0}, g_hits{0}, g_str_calls{0}, g_str_hits{0}, g_polished{0}, g_reorders{0};

std::shared_mutex g_protected_mutex;
std::unordered_set<std::string> g_protected;
std::atomic<bool> g_protected_any{false};

std::atomic<bool> g_record_subs{false};
std::mutex g_subs_mutex;
std::unordered_map<const std::string *, std::string> g_subs;
constexpr size_t kMaxSubs = 20000;

std::atomic<bool> g_record_misses{false};
std::mutex g_miss_mutex;
std::unordered_set<std::string> g_misses;
constexpr size_t kMaxMisses = 200000;

bool is_protected(const std::string &s) {
    if (!g_protected_any.load(std::memory_order_relaxed) || s.size() >= 40)
        return false;
    std::shared_lock<std::shared_mutex> lk(g_protected_mutex);
    return g_protected.count(s) > 0;
}

// Order, rules, world names, case, true if the text changed
bool grammar(std::string &out) {
    bool changed = false;
    if (g_lang->reorder_item_name(out)) {
        changed = true;
        g_reorders.fetch_add(1, std::memory_order_relaxed);
    }
    if (g_rules && out.size() >= 4)
        changed = g_rules->apply(out) || changed;
    changed = g_lang->fix_world_names(out) || changed;
    changed = g_lang->fix_case(out) || changed;
    return changed;
}

} // namespace

bool load(color_ostream &out, const std::string &dict_path) {
    std::string err;
    charset::load(paths::data("glyphs.tsv"), err);
    std::string path = dict_path.empty() ? paths::data("dict.tsv") : dict_path;
    auto d = Dictionary::load(path, true, err);
    if (!d) {
        out.printerr("trad: {}\n", err);
        return false;
    }
    auto rules = Rules::load(paths::data("rules.tsv"), err);
    if (!rules) { // optional
        out.printerr("trad: règles ignorées : {}\n", err);
        rules = std::make_shared<Rules>();
    }
    auto lang = make_language(paths::language());
    lang->world_names_on = g_lang->world_names_on;
    lang->load(out);
    g_dict = std::move(d);
    g_dict_path = path;
    g_rules = std::move(rules);
    g_lang = std::move(lang);
    invalidate();
    out.print("trad: langue {}, {} entrées ({}), {} règles\n", paths::language(), g_dict->size(), path, g_rules->size());
    return true;
}

Language &language() { return *g_lang; }
const Dictionary *dictionary() { return g_dict.get(); }
const Rules *rules() { return g_rules.get(); }
const std::string &dictionary_path() { return g_dict_path; }
uint64_t generation() { return g_gen.load(std::memory_order_relaxed); }
void invalidate() { g_gen.fetch_add(1); }

const std::string *translate_drawn(const std::string *s) {
    g_calls.fetch_add(1, std::memory_order_relaxed);
    const Dictionary *d = g_dict.get();
    if (!s || !d || is_protected(*s))
        return s;
    const std::string *hit = d->find(*s);
    if (hit) {
        g_hits.fetch_add(1, std::memory_order_relaxed);
        if (hit->find('*') == std::string::npos) // agreement marks ("Heureux*se"): they go through the rules
            return hit;
    }
    // Per-thread cache: the returned pointer stays valid during the addst call
    struct Cached {
        bool changed;
        std::string out;
    };
    thread_local std::unordered_map<std::string, Cached> cache;
    thread_local uint64_t cache_gen = 0;
    uint64_t gen = generation();
    if (cache_gen != gen || cache.size() > 20000) {
        cache.clear();
        cache_gen = gen;
    }
    auto it = cache.find(*s);
    if (it == cache.end()) {
        std::string out = hit ? *hit : *s;
        bool changed = grammar(out) || hit != nullptr;
        it = cache.emplace(*s, Cached{changed, changed ? std::move(out) : std::string()}).first;
    }
    if (it->second.changed) {
        g_polished.fetch_add(1, std::memory_order_relaxed);
        return &it->second.out;
    }
    if (s->size() >= 2 && g_record_misses.load(std::memory_order_relaxed)) {
        std::lock_guard<std::mutex> lk(g_miss_mutex);
        if (g_misses.size() < kMaxMisses)
            g_misses.insert(*s);
    }
    return s;
}

void translate_raw(const char *&src, size_t &n) {
    g_str_calls.fetch_add(1, std::memory_order_relaxed);
    const Dictionary *d = g_dict.get();
    if (!d)
        return;
    const std::string *t = d->find(src, n);
    if (!t)
        return;
    g_str_hits.fetch_add(1, std::memory_order_relaxed);
    if (g_record_subs.load(std::memory_order_relaxed)) {
        std::lock_guard<std::mutex> lk(g_subs_mutex);
        if (g_subs.size() < kMaxSubs)
            g_subs.try_emplace(t, src, n);
    }
    src = t->data();
    n = t->size();
}

bool polish(std::string &s) {
    bool changed = g_lang->fix_world_names(s);
    if (g_rules)
        changed = g_rules->apply(s) || changed;
    return changed;
}

void protect_words(const std::vector<std::string> &words) {
    std::unique_lock<std::shared_mutex> lk(g_protected_mutex);
    if (g_protected.size() > 50000)
        g_protected.clear();
    for (auto &w : words)
        g_protected.insert(w);
    g_protected_any = true;
}

void record_substitutions(bool on) { g_record_subs = on; }

std::vector<std::pair<std::string, std::string>> substitutions() {
    std::lock_guard<std::mutex> lk(g_subs_mutex);
    std::vector<std::pair<std::string, std::string>> v;
    v.reserve(g_subs.size());
    for (auto &[tr, en] : g_subs)
        v.emplace_back(*tr, en);
    return v;
}

void clear_substitutions() {
    std::lock_guard<std::mutex> lk(g_subs_mutex);
    g_subs.clear();
}

void record_misses(bool on) { g_record_misses = on; }
bool recording_misses() { return g_record_misses; }

std::vector<std::string> misses() {
    std::lock_guard<std::mutex> lk(g_miss_mutex);
    return {g_misses.begin(), g_misses.end()};
}

void clear_misses() {
    std::lock_guard<std::mutex> lk(g_miss_mutex);
    g_misses.clear();
}

Stats stats() {
    return {g_calls.load(), g_hits.load(), g_str_calls.load(), g_str_hits.load(), g_polished.load(), g_reorders.load()};
}

} // namespace trad::translator
