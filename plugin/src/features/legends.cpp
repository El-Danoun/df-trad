// These texts are lists of words (df::markup_text_boxst::word), each with its position, its
// color, maybe a link (figure, site, artifact...) and layout flags. We
// glue each paragraph back together, replace the links with [N#] markers, get it translated,
// then rebuild the word list and its layout at the frame width. Links stay
// clickable: they're the original words, put back in place of their marker
#include "legends.h"

#include "../core/charset.h"
#include "../core/translator.h"
#include "../llm/llm.h"
#include "../llm/prompts.h"

#include "ColorText.h"
#include "df/historical_figure.h"
#include "df/legend_pagest.h"
#include "df/markup_text_boxst.h"
#include "df/markup_text_link_type.h"
#include "df/markup_text_linkst.h"
#include "df/markup_text_wordst.h"
#include "df/viewscreen_legendsst.h"
#include "modules/Gui.h"

#include <algorithm>
#include <atomic>
#include <unordered_map>
#include <unordered_set>

using DFHack::virtual_cast;

namespace trad::legends {
namespace {

std::atomic<bool> g_on{true};
std::atomic<uint64_t> g_pages{0}, g_paras{0};

constexpr uint32_t kNewLine = 0x1, kBlankLine = 0x2, kIndent = 0x4;

struct Paragraph {
    uint32_t flags = 0;                                       // flags of the first word
    std::string key;                                          // template (LLM cache key)
    std::vector<std::vector<df::markup_text_wordst *>> links; // words of each [N#] marker
    llm::Wait wait;                                           // marker names (link text)
    uint8_t r = 255, g = 255, b = 255;                        // color of plain text
    std::vector<df::markup_text_wordst *> orig;               // original words (if no translation)
};

// Frame already done: word count and first word after the rewrite
std::unordered_map<const void *, std::pair<size_t, const void *>> g_done;

std::string user_message(const std::string &key) {
    return llm::prompts::get("legends") + "\n\n" + charset::to_utf8(key);
}

bool split_paragraphs(df::markup_text_boxst &box, const llm::Untranslator &un, std::vector<Paragraph> &paras) {
    std::string text;
    Paragraph cur;
    int colored = 0;
    auto flush = [&]() {
        if (text.empty())
            return;
        cur.key = un.ready() ? un.apply(text) : text;
        paras.push_back(std::move(cur));
        cur = Paragraph{};
        text.clear();
        colored = 0;
    };
    for (size_t i = 0; i < box.word.size(); ++i) {
        auto *w = box.word[i];
        if (!w)
            return false;
        if (i > 0 && (w->flags.whole & (kNewLine | kBlankLine)))
            flush();
        if (text.empty())
            cur.flags |= w->flags.whole; // an empty word can carry the paragraph break
        cur.orig.push_back(w);
        if (w->str.empty() && w->link_index < 0)
            continue;
        if (w->link_index < 0) {
            if (colored++ == 0)
                cur.r = w->red, cur.g = w->green, cur.b = w->blue;
            text += (text.empty() ? "" : " ") + w->str;
            continue;
        }
        // consecutive words of the same link = a single name
        std::vector<df::markup_text_wordst *> grp{w};
        std::string name = w->str;
        while (i + 1 < box.word.size() && box.word[i + 1] && box.word[i + 1]->link_index == w->link_index &&
               !(box.word[i + 1]->flags.whole & (kNewLine | kBlankLine))) {
            ++i;
            grp.push_back(box.word[i]);
            cur.orig.push_back(box.word[i]);
            name += " " + box.word[i]->str;
        }
        // punctuation glued to the last word of the link ("Urist,"): outside the marker
        std::string tail;
        auto &last = grp.back()->str;
        if (!last.empty() && std::ispunct((unsigned char)last.back()) && last.back() != '\'' && name.size() > 1) {
            tail.insert(tail.begin(), last.back());
            name.pop_back();
        }
        // same name already in the paragraph: same marker
        size_t idx = std::find(cur.wait.names.begin(), cur.wait.names.end(), name) - cur.wait.names.begin();
        if (idx == cur.wait.names.size()) {
            cur.links.push_back(std::move(grp));
            cur.wait.names.push_back(name);
        }
        cur.wait.multi = true;
        text += (text.empty() ? "" : " ") + std::string("[N") + std::to_string(idx + 1) + "]" + tail;
    }
    flush();
    return true;
}

// Layout: words placed left to right, line break at the frame width
void layout_words(df::markup_text_boxst &box) {
    int width = box.current_width > 8 ? box.current_width : 60;
    int x = 0, y = 0;
    bool first = true;
    for (auto *w : box.word) {
        int len = (int)w->str.size();
        if (!first && (w->flags.whole & kBlankLine))
            y += 2, x = 0;
        else if (!first && (w->flags.whole & kNewLine))
            y += 1, x = 0;
        if (x == 0 && (w->flags.whole & kIndent))
            x = 2;
        if (x > 0 && x + 1 + len > width)
            y += 1, x = 0;
        else if (x > 0)
            x += 1; // space
        w->px = x;
        w->py = y;
        x += len;
        first = false;
    }
    box.max_y = y;
}

// Sex of a link's figure ('f', 'm', 0)
char link_sex(df::markup_text_boxst &box, int idx) {
    if (idx < 0 || idx >= (int)box.link.size() || !box.link[idx])
        return 0;
    auto *l = box.link[idx];
    if (l->type != df::markup_text_link_type::HIST_FIG)
        return 0;
    auto *hf = df::historical_figure::find(l->id);
    if (!hf)
        return 0;
    return hf->sex == df::pronoun_type::she ? 'f' : hf->sex == df::pronoun_type::he ? 'm' : 0;
}

// Paragraph keys of a frame. Computed the first time the frame is seen, while the hook
// replacements (that let us go back to English) are still known
bool paragraphs_of(df::markup_text_boxst &box, std::vector<Paragraph> &paras) {
    struct Seen {
        size_t n;
        const void *first;
        std::vector<std::string> keys;
    };
    static std::unordered_map<const void *, Seen> seen;
    auto sv = seen.find(&box);
    if (sv != seen.end() && sv->second.n == box.word.size() && sv->second.first == box.word.front()) {
        llm::Untranslator none;
        if (!split_paragraphs(box, none, paras) || paras.size() != sv->second.keys.size())
            return false;
        for (size_t k = 0; k < paras.size(); ++k)
            paras[k].key = sv->second.keys[k];
        return true;
    }
    llm::Untranslator un;
    un.build();
    if (!split_paragraphs(box, un, paras))
        return false;
    if (seen.size() > 200)
        seen.clear();
    Seen e{box.word.size(), box.word.front(), {}};
    for (auto &p : paras)
        e.keys.push_back(p.key);
    seen[&box] = std::move(e);
    return true;
}

// Words of a link name in the translation: original words (clickable), in the language
void place_link(df::markup_text_boxst &box, std::vector<df::markup_text_wordst *> &grp, const std::string &tail,
                uint32_t flags, bool &first, std::unordered_map<df::markup_text_wordst *, std::string> &original,
                std::unordered_set<df::markup_text_wordst *> &kept, std::vector<df::markup_text_wordst *> &words) {
    std::vector<std::string> strs;
    for (auto *w : grp)
        strs.push_back(original.count(w) ? original[w] : w->str);
    std::vector<bool> drop(grp.size(), false);
    translator::language().localize_link(strs, drop, link_sex(box, grp[0]->link_index));
    size_t last = grp.size() - 1;
    while (last > 0 && drop[last])
        --last;
    for (size_t g = 0; g < grp.size(); ++g) {
        if (drop[g])
            continue;
        auto *w = grp[g];
        if (kept.count(w)) { // name used twice: copy
            auto *c = new df::markup_text_wordst();
            *c = *w;
            w = c;
        }
        kept.insert(w);
        std::string t = strs[g];
        if (g == last) { // original punctuation removed, the translation's one added
            while (!t.empty() && std::ispunct((unsigned char)t.back()) && t.back() != '\'')
                t.pop_back();
            t += tail;
        }
        w->str = t;
        w->flags.whole = first ? flags : 0;
        first = false;
        words.push_back(w);
    }
}

// Returns true if the frame was rewritten
bool translate_box(df::markup_text_boxst &box) {
    if (box.word.empty())
        return false;
    auto done = g_done.find(&box);
    if (done != g_done.end() && done->second.first == box.word.size() && done->second.second == box.word.front())
        return false;
    std::vector<Paragraph> paras;
    if (!paragraphs_of(box, paras))
        return false;
    static std::unordered_set<std::string> asked; // keys already asked for
    if (asked.size() > 20000)
        asked.clear();
    bool all = true;
    std::vector<std::string> tr(paras.size());
    for (size_t k = 0; k < paras.size(); ++k) {
        auto &p = paras[k];
        if (p.key.size() > 1500 || p.key.find_first_of("abcdefghijklmnopqrstuvwxyz") == std::string::npos) {
            p.key.clear(); // too long or no letters: original words
            continue;
        }
        const std::string *c = llm::cached(p.key);
        if (c && llm::fill_template(*c, p.wait, tr[k]))
            continue;
        if (asked.count(p.key) && !llm::pending(p.key)) { // refused or failed: original words
            tr[k].clear();
            p.key.clear();
            continue;
        }
        all = false;
        asked.insert(p.key);
        llm::request(p.key, user_message(p.key), p.wait);
    }
    if (!all)
        return false;
    // New word list (original texts recorded: a name used twice is handled again)
    std::unordered_map<df::markup_text_wordst *, std::string> original;
    for (auto *w : box.word)
        original[w] = w->str;
    std::vector<df::markup_text_wordst *> words;
    std::unordered_set<df::markup_text_wordst *> kept;
    for (size_t k = 0; k < paras.size(); ++k) {
        auto &p = paras[k];
        if (p.key.empty() && tr[k].empty()) { // no translation: original paragraph
            for (auto *w : p.orig) {
                kept.insert(w);
                words.push_back(w);
            }
            continue;
        }
        // tr[k] has the names put back by fill_template: we find each name to put
        // the original link words back in its place
        const std::string &s = tr[k];
        bool first = true;
        for (size_t i = 0; i < s.size();) {
            while (i < s.size() && s[i] == ' ')
                ++i;
            if (i >= s.size())
                break;
            int hit = -1;
            for (size_t n = 0; n < p.wait.names.size() && hit < 0; ++n)
                if (!p.wait.names[n].empty() && s.compare(i, p.wait.names[n].size(), p.wait.names[n]) == 0)
                    hit = (int)n;
            size_t start = hit >= 0 ? i + p.wait.names[hit].size() : i;
            size_t sp = s.find(' ', start);
            size_t end = sp == std::string::npos ? s.size() : sp;
            if (hit >= 0) {
                place_link(box, p.links[hit], s.substr(start, end - start), p.flags, first, original, kept, words);
            } else {
                auto *w = new df::markup_text_wordst();
                w->str = s.substr(i, end - i);
                w->red = p.r, w->green = p.g, w->blue = p.b;
                w->link_index = -1;
                w->flags.whole = first ? p.flags : 0;
                words.push_back(w);
                first = false;
            }
            i = end;
        }
    }
    for (auto *w : box.word)
        if (!kept.count(w))
            delete w;
    box.word = std::move(words);
    layout_words(box);
    std::vector<std::string> placed;
    for (auto *w : box.word)
        if (w->link_index < 0)
            placed.push_back(w->str);
    translator::protect_words(placed);
    g_done[&box] = {box.word.size(), box.word.empty() ? nullptr : box.word.front()};
    g_paras += paras.size();
    return true;
}

} // namespace

void update() {
    if (!llm::on() || !g_on)
        return;
    auto *ls = virtual_cast<df::viewscreen_legendsst>(DFHack::Gui::getCurViewscreen(true));
    if (!ls || ls->page.empty())
        return;
    int i = ls->active_page_index;
    if (i < 0 || i >= (int)ls->page.size() || !ls->page[i])
        return;
    if (translate_box(ls->page[i]->text_box))
        g_pages++;
}

void set_enabled(bool on) { g_on = on; }
bool enabled() { return g_on; }

void status(DFHack::color_ostream &out) {
    out.print("trad: Légendes {} ; {} pages réécrites, {} paragraphes\n", g_on ? "traduites" : "non traduites",
              g_pages.load(), g_paras.load());
}

} // namespace trad::legends
