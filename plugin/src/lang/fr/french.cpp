#include "french.h"

#include "../../core/charset.h"
#include "../../core/dictionary.h"
#include "../../paths.h"

#include <cstring>

using DFHack::color_ostream;

namespace trad {
namespace {

bool is_word_char(unsigned char c) { return std::isalnum(c) || c >= 0x80 || c == '\''; }

// "Ombre-éternelle" -> "Ombre-Éternelle": capital on each part
std::string capitalize(const std::string &s) {
    if (s.empty())
        return s;
    std::string r = s;
    r[0] = (char)charset::upper((uint8_t)r[0]);
    for (size_t i = 1; i + 1 < r.size(); ++i)
        if (r[i] == '-')
            r[i + 1] = (char)charset::upper((uint8_t)r[i + 1]);
    return r;
}

std::string join(const std::vector<std::string> &w, size_t a, size_t b) {
    std::string s;
    for (size_t i = a; i < b; ++i) {
        if (i > a)
            s.push_back(' ');
        s += w[i];
    }
    return s;
}

// Length (in words) of the longest prefix of w[from..] found in set, 0 otherwise
size_t longest_in(const std::unordered_set<std::string> &set, const std::vector<std::string> &w, size_t from, size_t maxw) {
    for (size_t n = (std::min)(maxw, w.size() - from); n >= 1; --n)
        if (set.count(join(w, from, from + n)))
            return n;
    return 0;
}

std::string de(const std::string &next) { return charset::starts_with_vowel(next) ? "d'" : "de "; }

// Gender of a common noun from its ending (same rule as guess_gender in grammar.py)
char guess_gender(const std::string &noun) {
    static const char *fem_end[] = {"tion", "sion", "t\x82", "ure", "ance", "ence", "\x82" "e", "ie", "ade", "elle",
                                    "ette", "ise", "esse", "ine", "i\x8A" "re"};
    static const std::unordered_set<std::string> fem_eur = {"douleur", "peur", "fureur", "lueur", "chaleur", "couleur",
                                                            "fleur", "valeur", "vapeur", "odeur", "saveur"};
    std::string n = charset::lower(noun);
    auto ends = [&](const char *e) {
        size_t l = std::strlen(e);
        return n.size() >= l && n.compare(n.size() - l, l, e) == 0;
    };
    if (ends("eur"))
        return fem_eur.count(n) ? 'f' : 'm';
    for (const char *e : fem_end)
        if (ends(e))
            return 'f';
    return 'm';
}

} // namespace

// ---- Data ------------------------------------------------------------------------------
void French::load(color_ostream &out) {
    // words.tsv: WORD, noun, plural, adj_m, adj_f, gender, present, past participle, present participle
    bool ok = false;
    auto w = std::make_shared<Words>();
    for (auto &c : read_tsv(paths::data("words.tsv"), &ok)) {
        if (c.size() < 6)
            continue;
        if (!c[1].empty() && (c[5] == "m" || c[5] == "f"))
            w->gender.emplace(charset::lower(c[1]), c[5][0]);
        if (!c[3].empty()) {
            w->adj.insert(charset::lower(c[3]));
            if (!c[4].empty()) {
                w->fem.emplace(charset::lower(c[3]), charset::lower(c[4]));
                w->adj.insert(charset::lower(c[4]));
            }
        }
    }
    if (ok)
        out.print("trad: world names : {} nouns, {} adjectives\n", w->gender.size(), w->fem.size());
    words_ = std::move(w);

    // order_dyn.tsv (M materials, C creatures and plants, written by lua/raws.lua) and order.tsv
    // (D: items that take "de", X: words that aren't materials, A: adjectives put after the noun)
    auto o = std::make_shared<ItemOrder>();
    for (const char *f : {"order_dyn.tsv", "order.tsv"})
        for (auto &c : read_tsv(paths::data(f))) {
            if (c.size() < 2 || c[0].size() != 1)
                continue;
            if (c[0] == "M")
                o->materials.insert(c[1]);
            else if (c[0] == "C")
                o->creatures.insert(c[1]);
            else if (c[0] == "D")
                o->de_nouns.insert(c[1]);
            else if (c[0] == "A" && c.size() >= 3) {
                std::string forms = c[1] + "\t" + c[2];
                for (const std::string &f : {c[1], c[1] + "*e", c[2]})
                    o->post_adj.emplace(f, forms);
            }
            // X: word never taken for a material (read by lua/raws.lua)
        }
    order_ = std::move(o);

    auto fem = std::make_shared<std::unordered_map<std::string, std::string>>();
    for (auto &c : read_tsv(paths::data("feminine.tsv")))
        if (c.size() >= 2)
            fem->emplace(c[0], c[1]);
    feminine_ = std::move(fem);
}

// ---- Item name order -------------------------------------------------------------------
// "crapaud cuir" -> "cuir de crapaud", "schiste blocs" -> "blocs de schiste",
// "cèdre armoire" -> "armoire en cèdre"
bool French::reorder_core(std::string &core) const {
    const ItemOrder &o = *order_;
    if (core.size() < 3 || core.find_first_of(",.!?:;\"") != std::string::npos)
        return false;
    std::vector<std::string> w;
    for (size_t p = 0; p <= core.size();) {
        size_t q = core.find(' ', p);
        if (q == std::string::npos)
            q = core.size();
        if (q == p)
            return false; // double spaces: not an item name
        w.push_back(core.substr(p, q - p));
        p = q + 1;
    }
    if (w.size() < 2 || w.size() > 9)
        return false;
    if (postpose_adjective(w, core))
        return true;
    auto noun_with = [&](const std::string &noun, const std::string &mat) {
        return noun + (o.de_nouns.count(noun) ? " " + de(mat) : std::string(" en ")) + mat;
    };
    for (size_t c = (std::min<size_t>)(4, w.size() - 1); c >= 1; --c) { // [creature] [material] [item?]
        if (!o.creatures.count(join(w, 0, c)))
            continue;
        size_t m = longest_in(o.materials, w, c, 5);
        if (!m)
            continue;
        std::string cre = join(w, 0, c), mat = join(w, c, c + m);
        std::string matcre = mat + " " + de(cre) + cre;
        core = c + m == w.size() ? matcre : noun_with(join(w, c + m, w.size()), matcre);
        return true;
    }
    size_t m = longest_in(o.materials, w, 0, 5); // [material] [item]
    if (m && m < w.size()) {
        core = noun_with(join(w, m, w.size()), join(w, 0, m));
        return true;
    }
    return false;
}

// "mort*e aubergine" -> "aubergine morte": adjective put after a known creature, plant
// or material, agreed with the gender of the first word (the head noun in French)
bool French::postpose_adjective(std::vector<std::string> &w, std::string &core) const {
    const ItemOrder &o = *order_;
    auto a = o.post_adj.find(w[0]);
    if (a == o.post_adj.end())
        return false;
    std::vector<std::string> rest(w.begin() + 1, w.end());
    std::string noun = join(rest, 0, rest.size());
    if (!o.creatures.count(noun) && !o.materials.count(noun)) {
        std::string tmp = noun; // "mort*e lama laine": the rest needs ordering too
        if (!reorder_core(tmp))
            return false;
        noun = tmp;
    }
    size_t tab = a->second.find('\t');
    size_t sp = noun.find(' ');
    bool fem = guess_gender(noun.substr(0, sp)) == 'f';
    core = noun + " " + (fem ? a->second.substr(tab + 1) : a->second.substr(0, tab));
    return true;
}

// Strips DF's decorations around an item name (quality, foreign item, quantity),
// orders the core, then puts them back
bool French::reorder_item_name(std::string &s) const {
    if (!order_ || order_->empty() || s.size() < 3 || s.size() > 80)
        return false;
    std::string pre, suf, core = s;
    if (!core.empty() && core.back() == ']') { // trailing "[24]"
        size_t b = core.rfind(" [");
        if (b != std::string::npos && core.find_first_not_of("0123456789", b + 2) == core.size() - 1) {
            suf = core.substr(b);
            core.erase(b);
        }
    }
    for (int guard = 0; guard < 6 && core.size() >= 3; ++guard) {
        if (core.compare(0, 2, "x(") == 0 && core.compare(core.size() - 2, 2, ")x") == 0) {
            pre += "x(";
            suf.insert(0, ")x");
            core = core.substr(2, core.size() - 4);
            continue;
        }
        uint8_t a = core.front(), z = core.back();
        uint8_t want = a == '(' ? ')' : a == '{' ? '}' : a == '<' ? '>' : a;
        bool deco = a == '(' || a == '{' || a == '-' || a == '+' || a == '*' || a == 0xF0 || a == 0x0F || a == 0xAE;
        if (a == 0xAE)
            want = 0xAF; // « »
        if (!deco || z != want)
            break;
        pre.push_back((char)a);
        suf.insert(suf.begin(), (char)z);
        core = core.substr(1, core.size() - 2);
    }
    // List headers with a capital ("Schiste blocs [632]"): moved to the new first word
    bool cap = !core.empty() && core[0] >= 'A' && core[0] <= 'Z';
    if (cap)
        core[0] = (char)(core[0] - 'A' + 'a');
    if (!reorder_core(core))
        return false;
    if (cap && !core.empty() && core[0] >= 'a' && core[0] <= 'z')
        core[0] = (char)(core[0] - 'a' + 'A');
    s = pre + core + suf;
    return true;
}

// ---- World names -----------------------------------------------------------------------
// lua/world_words.lua puts the French forms of the language words in memory, and DF builds
// its names in English order: "Le Éternel-ombre", "le Royal Joyau". We fix the order and
// agreement: article from the noun's gender (elided), noun first, agreed adjectives after,
// each word with its capital: "L'Ombre Éternelle", "le Joyau Royal"
bool French::fix_world_names(std::string &s) const {
    const Words *l = words_.get();
    if (!l || !world_names_on || s.size() < 5)
        return false;
    bool changed = false;
    size_t pos = 0;
    while ((pos = s.find("e ", pos)) != std::string::npos) {
        size_t a = pos - 1; // « Le » / « le »
        if (pos == 0 || (s[a] != 'L' && s[a] != 'l') || (a > 0 && charset::is_letter((uint8_t)s[a - 1]))) {
            ++pos;
            continue;
        }
        // next words (space or hyphen) as long as they're adjectives or nouns
        size_t i = pos + 2, end = i;
        std::vector<std::string> ws;
        int noun = -1;
        while (i < s.size()) {
            size_t j = i;
            while (j < s.size() && (charset::is_letter((uint8_t)s[j]) || s[j] == '\''))
                ++j;
            if (j == i || (s[i] >= 'a' && s[i] <= 'z')) // sentence word ("le dragon"): not a name
                break;
            std::string w = charset::lower(s.substr(i, j - i));
            bool is_noun = l->gender.count(w) > 0, is_adj = l->adj.count(w) > 0;
            if (!is_noun && !is_adj)
                break;
            ws.push_back(w);
            end = j;
            if (is_noun)
                noun = (int)ws.size() - 1;
            if (j < s.size() && (s[j] == ' ' || s[j] == '-') && j + 1 < s.size() && charset::is_letter((uint8_t)s[j + 1]))
                i = j + 1;
            else
                break;
        }
        if (noun < 0) { // the noun has to close the group (English order: adjectives then noun)
            pos = end > pos ? end : pos + 1;
            continue;
        }
        ws.resize(noun + 1);
        size_t gend = pos + 2;
        for (size_t k = pos + 2, n = 0; n < ws.size(); ++n) { // real end of the kept group
            while (k < s.size() && (charset::is_letter((uint8_t)s[k]) || s[k] == '\''))
                ++k;
            gend = k++;
        }
        char g = l->gender.at(ws.back());
        std::string noun_word = capitalize(ws.back());
        bool upper = s[a] == 'L';
        std::string out = charset::starts_with_vowel(noun_word)
                              ? std::string(upper ? "L'" : "l'") + noun_word
                              : std::string(upper ? "L" : "l") + (g == 'f' ? "a " : "e ") + noun_word;
        for (size_t n = 0; n + 1 < ws.size(); ++n) {
            std::string adj = ws[n];
            if (g == 'f')
                if (auto it = l->fem.find(adj); it != l->fem.end())
                    adj = it->second;
            out += " " + capitalize(adj);
        }
        if (out != s.substr(a, gend - a)) {
            s.replace(a, gend - a, out);
            changed = true;
        }
        pos = a + out.size();
    }
    return changed;
}

// ---- Case ------------------------------------------------------------------------------
// DF capitalizes every word of some labels ("Tailleur De Pierre") and can't
// capitalize an accented letter ("élan Femelle")
bool French::fix_case(std::string &s) const {
    static const char *particles[] = {"De", "Du", "Des", "D'", "En", "Au", "Aux", "La", "Le", "Les", "L'",
                                      "Et", "Sur", "Pour", "Par", "Dans", "Avec", "Sans", "Un", "Une", "\xB7"};
    bool changed = false;
    // first accented letter left lowercase while the next words have their capital
    if (s.size() > 3 && (uint8_t)s[0] >= 0x80 && charset::is_lower((uint8_t)s[0])) {
        size_t sp = s.find(' ');
        if (sp != std::string::npos && sp + 1 < s.size() && charset::is_upper((uint8_t)s[sp + 1])) {
            s[0] = (char)charset::upper((uint8_t)s[0]);
            changed = true;
        }
    }
    // label all in Title Case with function words: lowercase the function words
    size_t words = 0, caps = 0;
    for (size_t i = 0; i < s.size(); ++i)
        if (i == 0 || s[i - 1] == ' ') {
            ++words;
            caps += charset::is_upper((uint8_t)s[i]) ? 1 : 0;
        }
    if (words < 2 || caps != words)
        return changed;
    for (size_t i = 1; i < s.size(); ++i) {
        if (s[i - 1] != ' ')
            continue;
        for (const char *p : particles) {
            size_t n = strlen(p);
            if (s.compare(i, n, p) != 0)
                continue;
            size_t e = i + n;
            bool apos = p[n - 1] == '\'';
            if (!apos && e < s.size() && s[e] != ' ')
                continue;
            s[i] = (char)charset::lower((uint8_t)s[i]);
            if (apos && e < s.size())
                s[e] = (char)charset::lower((uint8_t)s[e]);
            changed = true;
            break;
        }
    }
    return changed;
}

// ---- Agreement -------------------------------------------------------------------------
// dfint dictionary marks: "satisfait*e", "heureux*se", "la*e"
std::string French::agree(const std::string &s, char sex) const {
    if (sex != 'f' && sex != 'm')
        return s;
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '*' || o.empty() || !is_word_char(o.back())) {
            o.push_back(s[i]);
            continue;
        }
        size_t e = i + 1;
        while (e < s.size() && is_word_char(s[e]) && s[e] != '\'')
            ++e;
        std::string suf = s.substr(i + 1, e - i - 1);
        size_t w = o.size(); // word before the asterisk
        while (w > 0 && is_word_char(o[w - 1]))
            --w;
        std::string word = o.substr(w), lw = charset::lower(word);
        if (lw == "la" && suf == "e")
            o.replace(w, word.size(), sex == 'f' ? word : std::string(1, word[0] == 'L' ? 'L' : 'l') + "e");
        else if (sex == 'f') {
            if (!word.empty() && word.back() == 'x' && suf == "se")
                o.replace(o.size() - 1, 1, "se");
            else if (lw.size() > 1 && lw.compare(lw.size() - 2, 2, "if") == 0 && suf == "ve")
                o.replace(o.size() - 1, 1, "ve");
            else
                o += suf;
        }
        i = e - 1;
    }
    return o;
}

void French::localize_link(std::vector<std::string> &strs, std::vector<bool> &drop, char sex) const {
    static const std::unordered_map<std::string, std::pair<const char *, const char *>> words = {
        {"dwarf", {"nain", "naine"}},     {"elf", {"elfe", "elfe"}},         {"human", {"humain", "humaine"}},
        {"goblin", {"gobelin", "gobeline"}}, {"kobold", {"kobold", "kobolde"}}, {"the", {"le", "la"}},
    };
    for (auto &w : strs) {
        std::string core = w, tail;
        while (!core.empty() && std::ispunct((unsigned char)core.back()) && core.back() != '*') {
            tail.insert(tail.begin(), core.back());
            core.pop_back();
        }
        std::string low = charset::lower(core);
        if (low == "la*e" || low == "le*a") {
            core = sex == 'f' ? "la" : "le";
            if (w[0] == 'L')
                core[0] = 'L';
        } else if (auto it = words.find(low); it != words.end()) {
            core = sex == 'f' ? it->second.second : it->second.first;
            if (w[0] >= 'A' && w[0] <= 'Z')
                core[0] = (char)std::toupper((unsigned char)core[0]);
        } else if (core.find('*') != std::string::npos) {
            core = agree(core, sex ? sex : 'm');
        }
        w = core + tail;
    }
    size_t n = strs.size();
    if (n == 0)
        return;
    // English possessive left in the link ("Papos's", that the dictionary turns into "Papos et
    // fils"): the translation already says "de [N1]"
    if (n >= 3 && charset::lower(strs[n - 2]) == "et" && charset::lower(strs[n - 1]) == "fils")
        drop[n - 2] = drop[n - 1] = true;
    else if (n >= 2 && strs[n - 1] == "'s")
        drop[n - 1] = true;
    else if (strs[n - 1].size() > 2 && strs[n - 1].compare(strs[n - 1].size() - 2, 2, "'s") == 0)
        strs[n - 1].resize(strs[n - 1].size() - 2);
    for (size_t g = 0; g + 1 < n; ++g) { // "le humain" -> "l'humain"
        std::string l = charset::lower(strs[g]);
        if ((l == "le" || l == "la") && charset::starts_with_vowel(strs[g + 1])) {
            strs[g + 1] = std::string(strs[g][0] == 'L' ? "L'" : "l'") + strs[g + 1];
            drop[g] = true;
        }
    }
    // world names: order and agreement ("le Desséché", "L'Ombre Éternelle"), the whole name
    // in the first kept word (the link stays the same)
    std::string joined;
    size_t first = n;
    for (size_t g = 0; g < n; ++g)
        if (!drop[g]) {
            if (first == n)
                first = g;
            joined += (joined.empty() ? "" : " ") + strs[g];
        }
    if (first < n && fix_world_names(joined)) {
        strs[first] = joined;
        for (size_t g = first + 1; g < n; ++g)
            drop[g] = true;
    }
}

std::string French::profession(const std::string &prof, char sex) const {
    if (sex != 'f' || prof.empty() || !feminine_)
        return prof;
    std::string low = prof;
    low[0] = (char)charset::lower((uint8_t)low[0]);
    auto f = feminine_->find(low);
    if (f == feminine_->end())
        return prof;
    std::string fem = f->second;
    if (charset::is_upper((uint8_t)prof[0]))
        fem[0] = (char)charset::upper((uint8_t)fem[0]);
    return fem;
}

} // namespace trad
