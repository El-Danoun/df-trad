#include "fit.h"

#include "../paths.h"
#include "dictionary.h"

#include "ColorText.h"
#include "df/global_objects.h"
#include "df/graphic.h"

#include <atomic>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <windows.h>

using DFHack::color_ostream;

namespace trad::fit {
namespace {

std::shared_ptr<const std::unordered_map<std::string, std::string>> g_short;
std::atomic<bool> g_on{true};
std::atomic<uint64_t> g_short_used{0}, g_cut{0};
std::mutex g_overflow_mutex;
std::unordered_map<std::string, int> g_overflows; // text -> smallest room seen

struct Start {
    uint32_t seen; // last time seen (ms)
    char first;    // first character of the text starting there
};
std::map<int, Start> g_rows[2][256]; // [layer][y] -> x -> Start, draw thread only

bool is_alnum437(char c) {
    auto u = (uint8_t)c;
    return (u >= '0' && u <= '9') || (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z') || (u >= 0x80 && u <= 0xA5);
}

bool has_letter(const std::string &s) {
    for (char c : s) {
        auto u = (uint8_t)c;
        if ((u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z') || u >= 0x80)
            return true;
    }
    return false;
}

// Room from x on line y: up to the next text, minus a space if
// the two texts would touch letter to letter (columns), but no space if the
// next one starts with a space or punctuation (pieces of the same sentence). -1: unknown
int budget_at(int layer, int x, int y, uint32_t now, const std::string &t) {
    auto &row = g_rows[layer][y];
    for (auto it = row.upper_bound(x); it != row.end();) {
        if (now - it->second.seen > 300) { // text gone from the screen
            it = row.erase(it);
            continue;
        }
        int room = it->first - x;
        bool glue = !t.empty() && is_alnum437(t.back()) && is_alnum437(it->second.first);
        return (int)t.size() >= room && glue ? room - 1 : room;
    }
    return -1;
}

} // namespace

void load(color_ostream &out) {
    auto shorts = std::make_shared<std::unordered_map<std::string, std::string>>();
    bool ok = false;
    for (auto &c : read_tsv(paths::data("shorts.tsv"), &ok))
        if (c.size() >= 2 && !c[0].empty())
            (*shorts)[c[0]] = c[1];
    if (!ok)
        out.printerr("trad: pas de formes courtes ({})\n", paths::data("shorts.tsv"));
    g_short = std::move(shorts);
}

const std::string *fit_width(int layer, const std::string *t, int just) {
    auto *g = df::global::gps;
    if (!g || just != 0 || t->empty() || !g_on.load(std::memory_order_relaxed))
        return t;
    int x = g->screenx, y = g->screeny;
    if (y < 0 || y >= 256)
        return t;
    uint32_t now = GetTickCount();
    g_rows[layer][y][x] = Start{now, (*t)[0]};
    int budget = budget_at(layer, x, y, now, *t);
    if (budget < 3 || (int)t->size() <= budget || !has_letter(*t))
        return t;
    {
        std::lock_guard<std::mutex> lk(g_overflow_mutex);
        auto [it, fresh] = g_overflows.emplace(*t, budget);
        if (!fresh && budget < it->second)
            it->second = budget;
    }
    if (auto sh = g_short.get()) {
        auto it = sh->find(*t);
        if (it != sh->end()) {
            g_short_used.fetch_add(1, std::memory_order_relaxed);
            return &it->second;
        }
    }
    // No short form: clean cut "Boisson" -> "Boiss."
    thread_local std::unordered_map<std::string, std::string> cut_cache;
    if (cut_cache.size() > 5000)
        cut_cache.clear();
    std::string key = *t;
    key.push_back('\0');
    key += std::to_string(budget);
    auto it = cut_cache.find(key);
    if (it == cut_cache.end()) {
        std::string c = t->substr(0, budget > 1 ? budget - 1 : 0);
        while (!c.empty() && c.back() == ' ')
            c.pop_back();
        c.push_back('.');
        it = cut_cache.emplace(std::move(key), std::move(c)).first;
    }
    g_cut.fetch_add(1, std::memory_order_relaxed);
    return &it->second;
}

void set_enabled(bool on) { g_on = on; }
bool enabled() { return g_on; }

void save_overflows(color_ostream &out, const std::string &path) {
    std::lock_guard<std::mutex> lk(g_overflow_mutex);
    std::ofstream f(path, std::ios::binary);
    for (auto &[s, b] : g_overflows)
        f << b << '\t' << s << '\n';
    out.print("trad: {} textes trop longs écrits dans {} (place<TAB>texte)\n", g_overflows.size(), path);
}

void status(color_ostream &out) {
    size_t n;
    {
        std::lock_guard<std::mutex> lk(g_overflow_mutex);
        n = g_overflows.size();
    }
    out.print("trad: largeur {}, {} formes courtes, {} utilisées, {} coupes, {} textes trop longs notés\n",
              g_on ? "ajustée" : "libre", g_short ? g_short->size() : 0, g_short_used.load(), g_cut.load(), n);
}

} // namespace trad::fit
