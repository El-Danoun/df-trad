// For each box DF keeps the raw text (raw_thought_str[i]...) and its version split into lines
// at the box width (thought_box[i]). We translate the raw text (put back in English like
// announcements), then rebuild the box lines. Until the translation
// arrives, the box keeps the dictionary version
#include "sheets.h"

#include "../core/charset.h"
#include "../core/translator.h"
#include "../llm/llm.h"
#include "../llm/prompts.h"
#include "../paths.h"

#include "ColorText.h"
#include "df/color_text_boxst.h"
#include "df/color_text_linest.h"
#include "df/curses_text_boxst.h"
#include "df/gamest.h"
#include "df/global_objects.h"
#include "df/main_interface.h"
#include "df/unit.h"
#include "df/view_sheets_interfacest.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <fstream>
#include <unordered_map>
#include <unordered_set>

namespace trad::sheets {
namespace {

std::atomic<bool> g_on{true};
std::atomic<uint64_t> g_done{0}, g_skipped{0};

struct SheetText {
    std::string key;        // template (LLM cache key), empty: nothing to translate
    llm::Wait wait;         // names and items to put back
    std::string base, emph; // [C:..] color tags of the text and of the highlighted words
};
std::unordered_map<std::string, SheetText> g_seen; // raw text seen -> request
std::unordered_set<std::string> g_written;         // raw texts written by us
char g_sex = 0;                                    // figure of the open sheet ('f', 'm', 0)

std::string user_message(const std::string &key) {
    const std::string &sex = llm::prompts::get(g_sex == 'f' ? "sheet_female" : g_sex == 'm' ? "sheet_male" : "");
    return llm::prompts::get("sheet") + "\n" + (sex.empty() ? "" : sex + "\n") + "\n" + charset::to_utf8(key.substr(2));
}

// Splits out the color tags: highlighted parts stay between [ ]. False if the
// text has other tags (links...)
bool strip_color_tags(const std::string &raw, std::string &plain, std::string &base, std::string &emph) {
    plain.clear();
    base.clear();
    emph.clear();
    bool in_emph = false;
    for (size_t i = 0; i < raw.size();) {
        if (raw[i] != '[') {
            plain.push_back(raw[i++]);
            continue;
        }
        size_t e = raw.find(']', i);
        if (e == std::string::npos || raw.compare(i, 3, "[C:") != 0)
            return false;
        std::string tag = raw.substr(i, e - i + 1);
        i = e + 1;
        if (base.empty()) {
            base = tag;
        } else if (tag == base) {
            if (in_emph) { // space before the end of the highlight: move it out
                std::string sp;
                while (!plain.empty() && plain.back() == ' ') {
                    sp += ' ';
                    plain.pop_back();
                }
                plain += "]" + sp;
            }
            in_emph = false;
        } else {
            if (emph.empty())
                emph = tag;
            if (!in_emph)
                plain += "[";
            in_emph = true;
        }
    }
    if (in_emph)
        plain += "]";
    return true;
}

// Puts the tags back: [ ] -> highlight color
std::string restore_color_tags(const std::string &tr, const SheetText &st) {
    size_t lt = std::count(tr.begin(), tr.end(), '['), gt = std::count(tr.begin(), tr.end(), ']');
    std::string o = st.base;
    for (char c : tr) {
        if ((c == '[' || c == ']') && (lt != gt || st.emph.empty()))
            continue;
        if (c == '[')
            o += st.emph;
        else if (c == ']')
            o += st.base;
        else
            o.push_back(c);
    }
    return o;
}

// Asks for a paragraph's translation, returns the translated text (tags included) if it's there
bool translate_paragraph(const std::string &raw, const llm::Untranslator &un, std::string &out) {
    auto it = g_seen.find(raw);
    if (it == g_seen.end()) {
        if (g_seen.size() > 4000)
            g_seen.clear();
        SheetText st;
        std::string plain;
        if (raw.size() >= 8 && strip_color_tags(raw, plain, st.base, st.emph)) {
            std::string en = translator::language().agree(un.ready() ? un.apply(plain) : plain, g_sex);
            st.key = std::string("\x02") + (g_sex ? g_sex : '?') + llm::make_template(en, st.wait.names, st.wait.items);
        } else {
            g_skipped++;
            static int logged = 0;
            if (logged++ < 50) {
                std::ofstream f(paths::trace("fiches_balises.txt"), std::ios::binary | std::ios::app);
                f << raw << '\n';
            }
        }
        it = g_seen.emplace(raw, std::move(st)).first;
        auto &s = it->second;
        if (!s.key.empty() && !llm::cached(s.key) && !llm::pending(s.key))
            llm::request(s.key, user_message(s.key), s.wait);
    }
    auto &st = it->second;
    if (st.key.empty())
        return false;
    const std::string *c = llm::cached(st.key);
    std::string tr;
    if (!c || !llm::fill_template(*c, st.wait, tr))
        return false;
    out = restore_color_tags(translator::language().agree(tr, st.key[1]), st);
    return true;
}

// Whole text: each paragraph ([B]: line break, with its color) translated separately, the
// text is only replaced once they all are
bool translate_text(const std::string &raw, const llm::Untranslator &un, std::string &out) {
    out.clear();
    for (size_t a = 0;;) {
        size_t b = raw.find("[B]", a);
        std::string part = raw.substr(a, b == std::string::npos ? std::string::npos : b - a), t;
        std::string trimmed = part;
        while (!trimmed.empty() && trimmed.back() == ' ')
            trimmed.pop_back();
        if (trimmed.empty())
            t = part;
        else if (!translate_paragraph(trimmed, un, t))
            return false;
        out += t;
        if (b == std::string::npos)
            return true;
        out += "[B]";
        a = b + 3;
    }
}

// Paragraphs without tags, to rebuild a box
std::vector<std::string> plain_paragraphs(const std::string &text) {
    std::vector<std::string> paras;
    for (size_t a = 0;;) {
        size_t b = text.find("[B]", a);
        std::string plain, base, emph;
        strip_color_tags(text.substr(a, b == std::string::npos ? std::string::npos : b - a), plain, base, emph);
        plain.erase(std::remove(plain.begin(), plain.end(), '['), plain.end());
        plain.erase(std::remove(plain.begin(), plain.end(), ']'), plain.end());
        while (!plain.empty() && plain.back() == ' ')
            plain.pop_back();
        if (!plain.empty())
            paras.push_back(plain);
        if (b == std::string::npos)
            return paras;
        a = b + 3;
    }
}

// Splits into lines of at most w, on spaces
std::vector<std::string> wrap_text(const std::string &s, int w) {
    std::vector<std::string> lines;
    w = (std::max)(w, 8);
    std::string cur;
    for (size_t i = 0; i < s.size();) {
        size_t j = s.find(' ', i);
        if (j == std::string::npos)
            j = s.size();
        std::string word = s.substr(i, j - i);
        i = j + 1;
        if (word.empty())
            continue;
        while ((int)word.size() > w) { // word longer than the line
            if (!cur.empty())
                lines.push_back(std::move(cur)), cur.clear();
            lines.push_back(word.substr(0, w));
            word = word.substr(w);
        }
        if (cur.empty())
            cur = word;
        else if ((int)(cur.size() + 1 + word.size()) <= w)
            cur += " " + word;
        else
            lines.push_back(std::move(cur)), cur = word;
    }
    if (!cur.empty())
        lines.push_back(cur);
    return lines;
}

// Colored box: each paragraph takes the most common color of the matching
// block of the original box (blocks split by an empty line)
bool rewrite_color_box(df::color_text_boxst *box, const std::vector<std::string> &paras, int width) {
    if (!box || box->line.empty() || paras.empty())
        return false;
    if (width <= 0)
        width = box->width > 0 ? box->width : 60;
    std::vector<int> block_color;
    int count[256] = {};
    bool any = false;
    auto flush = [&]() {
        if (any)
            block_color.push_back((int)(std::max_element(count, count + 256) - count));
        std::fill(count, count + 256, 0);
        any = false;
    };
    for (auto *l : box->line) {
        bool blank = true;
        for (int k = 0; k < 768 && l->text[k]; ++k)
            if (l->text[k] != ' ') {
                count[(uint8_t)l->color[k]]++;
                blank = false;
                any = true;
            }
        if (blank)
            flush();
    }
    flush();
    std::vector<std::pair<std::string, int>> lines;
    for (size_t p = 0; p < paras.size(); ++p) {
        int col = block_color.empty() ? 7 : block_color[(std::min)(p, block_color.size() - 1)];
        if (p > 0)
            lines.push_back({"", col});
        for (auto &l : wrap_text(paras[p], (std::min)(width, 768)))
            lines.push_back({l, col});
    }
    if (lines.size() == box->line.size()) { // already in place?
        bool same = true;
        for (size_t k = 0; k < lines.size() && same; ++k)
            same = lines[k].first == box->line[k]->text;
        if (same)
            return false;
    }
    while (box->line.size() < lines.size())
        box->line.push_back(new df::color_text_linest());
    while (box->line.size() > lines.size()) {
        delete box->line.back();
        box->line.pop_back();
    }
    for (size_t k = 0; k < lines.size(); ++k) {
        auto *l = box->line[k];
        memset(l->text, 0, sizeof l->text);
        memset(l->color, lines[k].second, sizeof l->color);
        memcpy(l->text, lines[k].first.data(), (std::min<size_t>)(lines[k].first.size(), 768));
    }
    return true;
}

// Plain box (list of lines)
void rewrite_curses_box(df::curses_text_boxst &box, const std::string &text, int width) {
    if (box.text.empty())
        return;
    if (width <= 0)
        for (auto *s : box.text)
            width = (std::max)(width, (int)s->size());
    auto lines = wrap_text(text, width);
    while (box.text.size() < lines.size())
        box.text.push_back(new std::string());
    while (box.text.size() > lines.size()) {
        delete box.text.back();
        box.text.pop_back();
    }
    for (size_t k = 0; k < lines.size(); ++k)
        *box.text[k] = lines[k];
}

} // namespace

// DF draws thoughts from the raw text (the boxes stay empty): we rewrite the
// raw text, and the box if it's filled
void update() {
    if (!llm::on() || !g_on || !df::global::game)
        return;
    auto &vs = df::global::game->main_interface.view_sheets;
    if (!vs.open)
        return;
    g_sex = 0;
    if (vs.active_sheet == df::view_sheet_type::UNIT)
        if (auto *u = df::unit::find(vs.active_id))
            g_sex = u->sex == df::pronoun_type::she ? 'f' : u->sex == df::pronoun_type::he ? 'm' : 0;
    llm::Untranslator un;
    bool built = false;
    auto one = [&](std::string &raw, std::string &out) {
        if (raw.empty() || g_written.count(raw))
            return false;
        if (!built && !g_seen.count(raw)) {
            un.build();
            built = true;
        }
        if (!translate_text(raw, un, out))
            return false;
        if (g_written.size() > 8000)
            g_written.clear();
        g_written.insert(out);
        raw = out;
        g_done++;
        return true;
    };
    auto boxes = [&](std::vector<std::string *> &raw, std::vector<df::color_text_boxst *> &box, int width) {
        for (size_t i = 0; i < raw.size(); ++i) {
            std::string out;
            if (raw[i] && one(*raw[i], out) && i < box.size() && box[i] && !box[i]->line.empty())
                rewrite_color_box(box[i], plain_paragraphs(out), width);
        }
    };
    boxes(vs.raw_thought_str, vs.thought_box, vs.thought_box_width);
    boxes(vs.thoughts_raw_memory_str, vs.thoughts_memory_box, vs.thoughts_memory_box_width);
    boxes(vs.personality_raw_str, vs.personality_box, vs.personality_width);
    boxes(vs.skill_description_raw_str, vs.skill_description_box, vs.skill_description_width);
    boxes(vs.kill_description_raw_str, vs.kill_description_box, vs.kill_description_width);
    boxes(vs.unit_health_raw_str, vs.unit_health_box, vs.unit_health_width);
    auto curses = [&](std::string &raw, df::curses_text_boxst &box, int width) {
        std::string out;
        if (one(raw, out))
            rewrite_curses_box(box, out, width);
    };
    curses(vs.raw_current_thought, vs.current_thought, vs.current_thought_width);
    curses(vs.raw_description, vs.description, 0); // items and artifacts
}

void set_enabled(bool on) { g_on = on; }
bool enabled() { return g_on; }

void status(DFHack::color_ostream &out) {
    out.print("trad: fiches {} ; {} textes vus, {} encadrés réécrits, {} laissés (balises)\n",
              g_on ? "traduites" : "non traduites", g_seen.size(), g_done.load(), g_skipped.load());
}

} // namespace trad::sheets
