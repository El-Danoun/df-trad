#include "reports.h"

#include "../core/charset.h"
#include "../core/translator.h"
#include "../llm/llm.h"
#include "../llm/prompts.h"

#include "df/global_objects.h"
#include "df/report.h"
#include "df/unit.h"
#include "df/world.h"
#include "modules/Units.h"

#include <unordered_map>
#include <vector>

namespace trad::reports {
namespace {

int32_t g_last_id = -1;
constexpr size_t kBacklog = 300;

// Units named by new announcements: DF files each combat, hunting or
// training announcement in the log of the units involved
std::unordered_map<int32_t, std::vector<df::unit *>> g_units;

void collect_units(int32_t after) {
    g_units.clear();
    for (auto *u : df::global::world->units.active) {
        if (!u || (u->sex != df::pronoun_type::she && u->sex != df::pronoun_type::he))
            continue;
        for (auto &log : u->reports.log)
            for (auto it = log.rbegin(); it != log.rend() && *it > after; ++it)
                g_units[*it].push_back(u);
    }
}

std::string lower_ascii(std::string s) {
    for (auto &c : s)
        c = (char)std::tolower((unsigned char)c);
    return s;
}

// Sex hint written right in the sentence ("the lasher (femme)"): the model gets agreement way
// better like that than with a separate list
void insert_after_word(std::string &s, const std::string &word, const std::string &tag) {
    std::string low = lower_ascii(s);
    for (size_t p = 0; (p = low.find(word, p)) != std::string::npos;) {
        size_t e = p + word.size();
        bool left_ok = p == 0 || !llm::is_word_char(s[p - 1]) || word.front() == '[';
        bool right_ok = e >= s.size() || !llm::is_word_char(s[e]) || word.back() == ']';
        if (!left_ok || !right_ok || s.compare(e, tag.size(), tag) == 0) {
            p = e;
            continue;
        }
        s.insert(e, tag);
        low.insert(e, tag);
        p = e + tag.size();
    }
}

std::string sex_tag(char sx) { return " " + charset::from_utf8(llm::prompts::get(sx == 'f' ? "female" : "male")); }

std::string add_sexes(const df::report *r, std::string tmpl, const std::vector<std::string> &names) {
    for (size_t i = 0; i < names.size(); ++i)
        if (char sx = llm::sex_of(names[i]))
            insert_after_word(tmpl, "[n" + std::to_string(i + 1) + "]", sex_tag(sx));
    auto it = g_units.find(r->id);
    if (it == g_units.end())
        return tmpl;
    std::unordered_map<std::string, char> seen;
    for (auto *u : it->second) {
        std::string prof = lower_ascii(DFHack::Units::getProfessionName(u));
        char sx = u->sex == df::pronoun_type::she ? 'f' : 'm';
        auto [s, fresh] = seen.emplace(prof, sx);
        if (!fresh && s->second != sx)
            s->second = '?'; // two figures with the same profession and different sexes: nothing
    }
    for (auto &[prof, sx] : seen)
        if (sx != '?' && prof.size() >= 3)
            insert_after_word(tmpl, prof, sex_tag(sx));
    return tmpl;
}

// ---- Job cancellations -----------------------------------------------------------------
// "X cancels JOB: REASON.": job and reason translated separately (keys \x01job: / \x01why:), the
// sentence rebuilt with the language's [cancel] template. The cache no longer depends on who cancels
struct Compose {
    int32_t report_id;
    std::vector<std::string> parts; // fixed pieces, or keys starting with \x01
};
std::vector<Compose> g_compose;

bool try_compose(const Compose &c, std::string &out) {
    out.clear();
    for (auto &p : c.parts) {
        if (p.empty() || p[0] != '\x01') {
            out += p;
            continue;
        }
        const std::string *t = llm::cached(p);
        if (!t)
            return false;
        out += *t;
    }
    return true;
}

// "Name, Profession": profession translated and agreed with the figure's sex
std::string who(const std::string &who_en) {
    size_t comma = who_en.rfind(", ");
    if (comma == std::string::npos)
        return who_en;
    std::string name = who_en.substr(0, comma), prof = who_en.substr(comma + 2);
    if (const Dictionary *d = translator::dictionary()) {
        // DF writes "Gem setter" here and "Gem Setter" elsewhere: we try title case too
        std::string title = prof;
        for (size_t i = 1; i < title.size(); ++i)
            if (title[i - 1] == ' ' && title[i] >= 'a' && title[i] <= 'z')
                title[i] = (char)(title[i] - 32);
        if (auto t = d->find(prof))
            prof = *t;
        else if (auto t2 = d->find(title))
            prof = *t2;
    }
    return name + ", " + translator::language().profession(prof, llm::sex_of(name));
}

std::string piece_prompt(const std::string &key) {
    bool job = key.compare(0, 5, "\x01job:") == 0;
    return llm::prompts::get(job ? "job" : "reason") + " " + charset::to_utf8(key.substr(5));
}

// False if it's not a cancellation, replaced: text rebuilt right away (cache)
bool split_cancel(df::report *r, const std::string &en, bool &replaced) {
    replaced = false;
    const std::string &format = llm::prompts::get("cancel");
    size_t c = en.find(" cancels ");
    if (format.empty() || c == std::string::npos)
        return false;
    size_t colon = en.find(": ", c + 9);
    if (colon == std::string::npos || en.size() < colon + 4)
        return false;
    std::string job = en.substr(c + 9, colon - c - 9), why = en.substr(colon + 2);
    while (!why.empty() && (why.back() == '.' || why.back() == ' '))
        why.pop_back();
    Compose k{r->id, {}};
    std::string fmt = charset::from_utf8(format);
    for (size_t a = 0; a < fmt.size();) {
        size_t b = fmt.find('{', a);
        if (b == std::string::npos) {
            k.parts.push_back(fmt.substr(a));
            break;
        }
        size_t e = fmt.find('}', b);
        if (e == std::string::npos)
            return false;
        k.parts.push_back(fmt.substr(a, b - a));
        std::string field = fmt.substr(b + 1, e - b - 1);
        k.parts.push_back(field == "who" ? who(en.substr(0, c)) : field == "job" ? "\x01job:" + job : "\x01why:" + why);
        a = e + 1;
    }
    for (auto &p : k.parts)
        if (!p.empty() && p[0] == '\x01')
            llm::request(p, piece_prompt(p), {}, true);
    std::string out;
    if (try_compose(k, out)) {
        r->text = out;
        replaced = true;
    } else if (g_compose.size() < 500)
        g_compose.push_back(std::move(k));
    return true;
}

void apply_composed() {
    for (size_t i = 0; i < g_compose.size();) {
        auto &c = g_compose[i];
        bool waiting = false;
        for (auto &p : c.parts)
            waiting = waiting || (!p.empty() && p[0] == '\x01' && llm::pending(p));
        if (waiting) {
            ++i;
            continue;
        }
        std::string out;
        if (try_compose(c, out))
            if (auto *r = df::report::find(c.report_id))
                r->text = out;
        g_compose[i] = std::move(g_compose.back());
        g_compose.pop_back();
    }
}

// ---- Plain announcement -----------------------------------------------------------------
// True if the text was replaced right away (cache)
bool translate(df::report *r, const std::string &orig) {
    if (!llm::on() || orig.size() < 8)
        return false;
    if (bool replaced; split_cancel(r, orig, replaced))
        return replaced;
    llm::Wait w;
    std::string key = add_sexes(r, llm::make_template(orig, w.names, w.items), w.names);
    if (const std::string *c = llm::cached(key)) {
        std::string out;
        if (llm::fill_template(*c, w, out)) {
            r->text = out;
            return true;
        }
        llm::forget(key); // incompatible entry: translate again
    }
    int32_t id = r->id;
    w.on_ready = [id](const std::string &text) {
        if (auto *rep = df::report::find(id))
            rep->text = text;
    };
    std::string user = charset::to_utf8(key);
    std::string gl = llm::glossary(user);
    if (!gl.empty())
        user += "\n\n" + llm::prompts::get("glossary") + " " + gl;
    llm::request(key, user, std::move(w));
    return false;
}

} // namespace

void rescan() { g_last_id = -1; }

void update() {
    apply_composed();
    auto &reps = df::global::world->status.reports;
    if (reps.empty())
        return;
    if (g_last_id < 0)
        g_last_id = reps.size() > kBacklog ? reps[reps.size() - kBacklog - 1]->id : -1;
    size_t i = reps.size();
    while (i > 0 && reps[i - 1]->id > g_last_id)
        --i;
    llm::Untranslator un;
    if (llm::on() && i < reps.size()) {
        un.build();
        collect_units(g_last_id);
    }
    for (; i < reps.size(); ++i) {
        std::string orig = reps[i]->text;
        if (translate(reps[i], un.ready() ? un.apply(orig) : orig))
            continue;
        translator::polish(reps[i]->text); // while waiting for the LLM, or without it
    }
    g_last_id = reps.back()->id;
}

} // namespace trad::reports
