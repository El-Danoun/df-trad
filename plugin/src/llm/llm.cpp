#include "llm.h"

#include "../core/charset.h"
#include "../core/dictionary.h"
#include "../core/translator.h"
#include "../paths.h"
#include "prompts.h"
#include "server.h"

#include "ColorText.h"
#include "df/global_objects.h"
#include "df/historical_entity.h"
#include "df/unit.h"
#include "df/world.h"
#include "df/world_data.h"
#include "df/world_site.h"
#include "modules/Translation.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <fstream>
#include <mutex>
#include <regex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <windows.h>

using DFHack::color_ostream;

namespace trad::llm {
namespace {

struct Job {
    std::string key;  // template (language encoding)
    std::string user; // message sent (UTF-8)
};
struct Done {
    std::string key, text; // empty text: failure
};

// ---- Shared with the worker threads ----------------------------------------------------
std::vector<std::thread> g_threads;
std::mutex g_mutex;
std::condition_variable g_cv;
std::deque<Job> g_jobs;
std::deque<Done> g_done;
std::atomic<bool> g_on{false}, g_ready{false};
std::atomic<uint64_t> g_sent{0}, g_ok{0}, g_fail{0}, g_rejected{0}, g_cache_hits{0}, g_dropped{0};
std::atomic<double> g_total_s{0};
constexpr size_t kMaxQueue = 300;

// ---- Simulation thread only ------------------------------------------------------------
std::unordered_map<std::string, std::string> g_cache; // template -> translation
struct Pending {
    std::vector<Wait> waits;
    bool plain = false;
};
std::unordered_map<std::string, Pending> g_pending;
std::vector<std::string> g_names; // known proper names, longest first
std::unordered_map<std::string, char> g_name_sex;
uint32_t g_names_at = 0;
std::unordered_map<std::string, std::string> g_gloss; // lowercase English -> translation (UTF-8)

std::string cache_path() { return paths::data("llm_cache.tsv"); }

void load_files() {
    g_cache.clear();
    for (auto &c : read_tsv(cache_path()))
        if (c.size() >= 2)
            g_cache[unescape(c[0])] = unescape(c[1]);
    g_gloss.clear();
    for (auto &c : read_tsv(paths::data("glossary.tsv")))
        if (c.size() >= 2 && c[0].size() < 60)
            g_gloss.emplace(c[0], c[1]);
    std::string err;
    if (!prompts::load(paths::data("prompts.txt"), err))
        g_gloss.clear(); // no instructions, nothing goes out
}

void cache_store(const std::string &key, const std::string &text) {
    g_cache[key] = text;
    std::ofstream f(cache_path(), std::ios::binary | std::ios::app);
    f << escape_tsv(key) << '\t' << escape_tsv(text) << '\n';
}

void log_rejected(const std::string &key, const std::string &text) {
    g_rejected++;
    std::ofstream f(paths::trace("llm_rejets.txt"), std::ios::binary | std::ios::app);
    f << key << '\t' << text << '\n';
}

// ---- Proper names ----------------------------------------------------------------------
void add_name(std::unordered_set<std::string> &set, const std::string &n) {
    if (n.size() < 3)
        return;
    set.insert(n);
    if (n.compare(0, 4, "The ") == 0 && n.size() > 7)
        set.insert(n.substr(4));
}

void refresh_names() {
    using DFHack::Translation::translateName;
    std::unordered_set<std::string> set;
    g_name_sex.clear();
    auto *w = df::global::world;
    for (auto *u : w->units.active) {
        if (!u || !u->name.has_name)
            continue;
        std::string ns[3] = {translateName(&u->name, false), translateName(&u->name, true),
                             u->name.first_name.empty() ? std::string()
                                                        : DFHack::Translation::capitalize(u->name.first_name)};
        for (auto &n : ns) {
            if (n.empty())
                continue;
            add_name(set, n);
            if (u->sex == df::pronoun_type::she || u->sex == df::pronoun_type::he)
                g_name_sex[n] = u->sex == df::pronoun_type::she ? 'f' : 'm';
        }
    }
    for (auto *e : w->entities.all)
        if (e && e->name.has_name) {
            add_name(set, translateName(&e->name, false));
            add_name(set, translateName(&e->name, true));
        }
    if (w->world_data)
        for (auto *s : w->world_data->sites)
            if (s && s->name.has_name) {
                add_name(set, translateName(&s->name, false));
                add_name(set, translateName(&s->name, true));
            }
    g_names.assign(set.begin(), set.end());
    std::sort(g_names.begin(), g_names.end(), [](const std::string &a, const std::string &b) { return a.size() > b.size(); });
    g_names_at = GetTickCount();
}

// ---- Worker threads --------------------------------------------------------------------
std::string clean_answer(const std::string &content) {
    std::string one;
    for (char c : content)
        one.push_back(c == '\n' || c == '\r' || c == '\t' ? ' ' : c);
    size_t a = one.find_first_not_of(' '), b = one.find_last_not_of(' ');
    if (a == std::string::npos)
        return "";
    std::string text = charset::from_utf8(one.substr(a, b - a + 1));
    // sex hints copied by the model
    for (const char *k : {"female", "male"}) {
        std::string tag = charset::from_utf8(prompts::get(k));
        if (tag.empty())
            continue;
        for (const std::string &t : {" " + tag, tag})
            for (size_t p; (p = text.find(t)) != std::string::npos;)
                text.erase(p, t.size());
    }
    return text;
}

void worker() {
    for (int i = 0; i < 180 && g_on && !g_ready; ++i) { // model loading: up to 3 minutes
        if (server::healthy())
            g_ready = true;
        else
            Sleep(1000);
    }
    const std::string system = prompts::get("system");
    while (g_on) {
        Job job;
        {
            std::unique_lock<std::mutex> lk(g_mutex);
            g_cv.wait(lk, [] { return !g_on || !g_jobs.empty(); });
            if (!g_on)
                break;
            job = std::move(g_jobs.front());
            g_jobs.pop_front();
        }
        auto t0 = std::chrono::steady_clock::now();
        std::string content, text;
        g_sent++;
        bool ok = server::chat(system, job.user, 300, content);
        double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        for (double cur = g_total_s.load(); !g_total_s.compare_exchange_weak(cur, cur + dt);) {
        }
        if (ok) {
            text = clean_answer(content);
            g_ok++;
        } else {
            g_fail++;
        }
        std::lock_guard<std::mutex> lk(g_mutex);
        g_done.push_back({job.key, text});
    }
}

// Sentence piece with no markers: trailing punctuation and « » quotes removed
std::string clean_plain(std::string text) {
    while (!text.empty() && (text.back() == '.' || text.back() == ' '))
        text.pop_back();
    uint8_t open = charset::from_unicode(0xAB), close = charset::from_unicode(0xBB);
    if (text.size() >= 2 && (uint8_t)text[0] == open && (uint8_t)text.back() == close)
        text = text.substr(1, text.size() - 2);
    return text;
}

} // namespace

bool is_word_char(unsigned char c) { return std::isalnum(c) || c >= 0x80 || c == '\''; }

// ---- Startup ---------------------------------------------------------------------------
bool start(color_ostream &out) {
    if (g_on)
        return true;
    load_files();
    if (prompts::get("system").empty()) {
        out.printerr("trad: pas de consignes pour le LLM ({})\n", paths::data("prompts.txt"));
        return false;
    }
    refresh_names();
    if (!server::start(out))
        return false;
    translator::record_substitutions(true);
    g_on = true;
    g_ready = false;
    for (int i = 0; i < server::kParallel; ++i)
        g_threads.emplace_back(worker);
    out.print("trad: traduction par LLM active ({} en cache, {} termes de glossaire, {} noms)\n", g_cache.size(),
              g_gloss.size(), g_names.size());
    return true;
}

void stop(bool kill_server) {
    if (g_on) {
        g_on = false;
        g_cv.notify_all();
    }
    for (auto &th : g_threads)
        if (th.joinable())
            th.join();
    g_threads.clear();
    {
        std::lock_guard<std::mutex> lk(g_mutex);
        g_jobs.clear();
        g_done.clear();
    }
    g_pending.clear();
    translator::record_substitutions(false);
    if (kill_server)
        server::stop();
}

bool on() { return g_on; }

// ---- Cache and queue -------------------------------------------------------------------
const std::string *cached(const std::string &key) {
    auto it = g_cache.find(key);
    if (it == g_cache.end())
        return nullptr;
    g_cache_hits++;
    return &it->second;
}

void forget(const std::string &key) { g_cache.erase(key); }
bool pending(const std::string &key) { return g_pending.count(key) > 0; }

void request(const std::string &key, const std::string &user, Wait w, bool plain) {
    if (g_cache.count(key))
        return;
    auto [it, fresh] = g_pending.try_emplace(key);
    it->second.plain = plain;
    it->second.waits.push_back(std::move(w));
    if (!fresh)
        return;
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_jobs.size() >= kMaxQueue) { // the oldest request makes room
        g_pending.erase(g_jobs.front().key);
        g_jobs.pop_front();
        g_dropped++;
    }
    g_jobs.push_back({key, user});
    g_cv.notify_one();
}

void update() {
    if (!g_on)
        return;
    if (GetTickCount() - g_names_at > 20000) // newcomers, visitors...
        refresh_names();
    std::deque<Done> done;
    {
        std::lock_guard<std::mutex> lk(g_mutex);
        done.swap(g_done);
    }
    for (auto &d : done) {
        auto it = g_pending.find(d.key);
        if (it == g_pending.end())
            continue;
        Pending p = std::move(it->second);
        g_pending.erase(it);
        if (p.plain) {
            if (!d.text.empty() && d.text.find('[') == std::string::npos)
                cache_store(d.key, clean_plain(d.text));
            for (auto &w : p.waits)
                if (w.on_ready)
                    w.on_ready(g_cache.count(d.key) ? g_cache[d.key] : std::string());
            continue;
        }
        bool stored = false;
        for (auto &w : p.waits) {
            std::string out;
            if (d.text.empty() || !fill_template(d.text, w, out)) {
                if (!d.text.empty())
                    log_rejected(d.key, d.text);
                break; // broken markers: keep the dictionary version
            }
            if (!stored) {
                cache_store(d.key, d.text);
                stored = true;
            }
            if (w.on_ready)
                w.on_ready(out);
        }
    }
}

// ---- Templates -------------------------------------------------------------------------
std::string make_template(const std::string &text, std::vector<std::string> &names, std::vector<std::string> &items) {
    std::string s;
    // Items inside decorations: {..}, x(..)x, ≡..≡ (0xF0), *..*, +..+, «..», the outer group
    for (size_t i = 0; i < text.size();) {
        unsigned char c = text[i];
        size_t end = std::string::npos;
        if (c == '{') {
            end = text.find('}', i + 1);
            while (end != std::string::npos && end + 1 < text.size() && (text[end + 1] == '}' || text[end + 1] == ')'))
                ++end;
        } else if (c == 'x' && i + 1 < text.size() && text[i + 1] == '(' && (i == 0 || !is_word_char(text[i - 1]))) {
            end = text.find(")x", i + 2);
            if (end != std::string::npos)
                ++end;
        } else if (c == '(' && i + 1 < text.size() && text[i + 1] == '{') {
            end = text.find("})", i + 2);
            if (end != std::string::npos)
                ++end;
        } else if ((c == 0xF0 || c == '*' || c == '+' || c == 0xAE) && i + 1 < text.size() && text[i + 1] != ' ' &&
                   (i == 0 || !is_word_char(text[i - 1]))) {
            unsigned char z = c == 0xAE ? 0xAF : c;
            size_t q = text.find((char)z, i + 1);
            while (q != std::string::npos && q + 1 < text.size() && (unsigned char)text[q + 1] == z) // ≡≡ .. ≡≡
                ++q;
            if (q != std::string::npos && q - i > 3 && q - i < 90 && text[q - 1] != ' ' &&
                (q + 1 >= text.size() || !is_word_char(text[q + 1])))
                end = q;
        }
        if (end != std::string::npos && end - i < 100) {
            items.push_back(text.substr(i, end - i + 1));
            s += "[O" + std::to_string(items.size()) + "]";
            i = end + 1;
            continue;
        }
        s.push_back((char)c);
        ++i;
    }
    for (auto &n : g_names) { // proper names, longest first, whole words
        for (size_t p = 0; (p = s.find(n, p)) != std::string::npos;) {
            size_t e = p + n.size();
            if ((p > 0 && is_word_char(s[p - 1])) || (e < s.size() && is_word_char(s[e]))) {
                p = e;
                continue;
            }
            size_t idx = std::find(names.begin(), names.end(), n) - names.begin();
            if (idx == names.size())
                names.push_back(n);
            std::string tok = "[N" + std::to_string(idx + 1) + "]";
            s.replace(p, n.size(), tok);
            p += tok.size();
        }
    }
    return s;
}

bool fill_template(const std::string &translated, const Wait &w, std::string &out) {
    out.clear();
    std::string tr = translated;
    if (w.names.empty() && w.items.empty()) { // no marker asked for: the ones the model added go away
        static const std::regex invented(" ?\\[[A-Z][0-9]{1,2}\\]");
        tr = std::regex_replace(tr, invented, "");
    }
    std::vector<int> seen_n(w.names.size(), 0), seen_o(w.items.size(), 0);
    for (size_t i = 0; i < tr.size();) {
        if (tr[i] == '[' && i + 2 < tr.size() && tr[i + 1] >= 'A' && tr[i + 1] <= 'Z' && tr[i + 1] != 'N' &&
            tr[i + 1] != 'O' && std::isdigit((unsigned char)tr[i + 2]))
            return false; // made up marker ([A1], [X2]...)
        if (tr[i] == '[' && i + 2 < tr.size() && (tr[i + 1] == 'N' || tr[i + 1] == 'O')) {
            size_t e = tr.find(']', i);
            if (e != std::string::npos && e - i <= 5) {
                int k = std::atoi(tr.substr(i + 2, e - i - 2).c_str()) - 1;
                bool name = tr[i + 1] == 'N';
                auto &vals = name ? w.names : w.items;
                auto &seen = name ? seen_n : seen_o;
                if (k < 0 || k >= (int)vals.size())
                    return false;
                std::string v = vals[k];
                if (!name) { // item: translated like when drawn
                    if (auto t = translator::dictionary() ? translator::dictionary()->find(v) : nullptr)
                        v = *t;
                    else
                        translator::language().reorder_item_name(v);
                }
                ++seen[k];
                out += v;
                i = e + 1;
                continue;
            }
        }
        out.push_back(tr[i++]);
    }
    for (int c : seen_n) // a name copied twice is almost always made up by the model
        if (c != 1 && !(w.multi && c > 1))
            return false;
    for (int c : seen_o)
        if (c != 1)
            return false;
    return true;
}

std::string glossary(const std::string &utf8) {
    std::vector<std::string> words;
    std::string cur;
    for (char ch : utf8) {
        unsigned char c = ch;
        if (std::isalpha(c) || c == '\'' || c == '-' || c >= 0x80) {
            cur.push_back((char)std::tolower(c));
        } else if (!cur.empty()) {
            words.push_back(cur);
            cur.clear();
        }
    }
    if (!cur.empty())
        words.push_back(cur);
    static const std::unordered_set<std::string> stop = {"the", "and", "but", "his", "her", "its", "with", "into",
                                                         "from", "has", "have", "been", "was", "for", "you", "your"};
    std::string out;
    std::unordered_set<std::string> used;
    int found = 0;
    for (size_t i = 0; i < words.size() && found < 14; ++i) {
        for (size_t n = (std::min<size_t>)(4, words.size() - i); n >= 1; --n) {
            std::string k = words[i];
            for (size_t j = 1; j < n; ++j)
                k += " " + words[i + j];
            if (n == 1 && stop.count(k))
                continue;
            auto it = g_gloss.find(k);
            if (it != g_gloss.end() && used.insert(k).second) {
                out += (out.empty() ? "" : " ; ") + k + " = " + it->second;
                ++found;
                i += n - 1;
                break;
            }
        }
    }
    return out;
}

char sex_of(const std::string &name) {
    auto it = g_name_sex.find(name);
    return it == g_name_sex.end() ? 0 : it->second;
}

// ---- Back to English -------------------------------------------------------------------
void Untranslator::build() {
    for (auto &[tr, en] : translator::substitutions()) {
        if (tr.size() < 2 || tr == en)
            continue;
        by_char_[(unsigned char)tr[0]].emplace_back(tr, en);
        any_ = true;
        // DF often capitalizes afterwards ("the" -> "la*e" -> "La*e")
        unsigned char c0 = tr[0];
        if (c0 >= 'a' && c0 <= 'z' && !en.empty()) {
            std::string t2 = tr, e2 = en;
            t2[0] = (char)std::toupper(c0);
            e2[0] = (char)std::toupper((unsigned char)e2[0]);
            by_char_[(unsigned char)t2[0]].emplace_back(std::move(t2), std::move(e2));
        }
    }
    for (auto &v : by_char_)
        std::sort(v.begin(), v.end(), [](auto &a, auto &b) { return a.first.size() > b.first.size(); });
}

std::string Untranslator::apply(const std::string &s) const {
    std::string o;
    for (size_t i = 0; i < s.size();) {
        bool hit = false;
        for (auto &[tr, en] : by_char_[(unsigned char)s[i]]) {
            if (s.compare(i, tr.size(), tr) != 0)
                continue;
            size_t e = i + tr.size();
            if (is_word_char(tr.front()) && i > 0 && is_word_char(s[i - 1]))
                continue;
            if (is_word_char(tr.back()) && e < s.size() && is_word_char(s[e]))
                continue;
            o += en;
            i = e;
            hit = true;
            break;
        }
        if (!hit)
            o.push_back(s[i++]);
    }
    return o;
}

void status(color_ostream &out) {
    size_t q;
    {
        std::lock_guard<std::mutex> lk(g_mutex);
        q = g_jobs.size();
    }
    uint64_t ok = g_ok.load();
    out.print("trad: LLM {}{}, {} en file, {} en attente ; {} envoyées, {} reçues ({:.2f} s en moyenne), {} échecs, "
              "{} rejetées (marqueurs), {} abandonnées ; {} trouvées dans le cache ({} entrées) ; {} noms propres\n",
              g_on ? "actif" : "coupé", g_on && !g_ready ? " (modèle en chargement)" : "", q, g_pending.size(),
              g_sent.load(), ok, ok ? g_total_s.load() / ok : 0.0, g_fail.load(), g_rejected.load(), g_dropped.load(),
              g_cache_hits.load(), g_cache.size(), g_names.size());
}

} // namespace trad::llm
