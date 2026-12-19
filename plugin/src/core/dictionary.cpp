#include "dictionary.h"

#include "charset.h"

#include <fstream>
#include <unordered_set>

namespace trad {

std::string unescape(const std::string &in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        char c = in[i];
        if (c == '\\' && i + 1 < in.size()) {
            char n = in[++i];
            out.push_back(n == 't' ? '\t' : n == 'n' ? '\n' : n);
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::string escape_tsv(const std::string &s) {
    std::string o;
    for (char c : s) {
        if (c == '\\') o += "\\\\";
        else if (c == '\t') o += "\\t";
        else if (c == '\n') o += "\\n";
        else o.push_back(c);
    }
    return o;
}

std::vector<std::vector<std::string>> read_tsv(const std::string &path, bool *opened) {
    std::vector<std::vector<std::string>> rows;
    std::ifstream f(path, std::ios::binary);
    if (opened)
        *opened = (bool)f;
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        std::vector<std::string> c;
        for (size_t a = 0;;) {
            size_t t = line.find('\t', a);
            c.push_back(line.substr(a, t == std::string::npos ? std::string::npos : t - a));
            if (t == std::string::npos)
                break;
            a = t + 1;
        }
        rows.push_back(std::move(c));
    }
    return rows;
}

namespace {
// What DF does: ASCII capital at the start of each word (after a space or an apostrophe)
std::string df_title(const std::string &v) {
    std::string o = v;
    for (size_t i = 0; i < o.size(); ++i)
        if ((i == 0 || o[i - 1] == ' ' || o[i - 1] == '\'') && o[i] >= 'a' && o[i] <= 'z')
            o[i] = (char)(o[i] - 32);
    return o;
}
} // namespace

std::shared_ptr<Dictionary> Dictionary::load(const std::string &path, bool add_title_case, std::string &err) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        err = "impossible d'ouvrir " + path;
        return nullptr;
    }
    auto d = std::make_shared<Dictionary>();
    d->entries_.reserve(32768);
    std::unordered_set<std::string> seen;
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        size_t tab = line.find('\t');
        if (tab == std::string::npos || tab < 2)
            continue;
        std::string k = unescape(line.substr(0, tab));
        if (!seen.insert(k).second)
            continue;
        d->entries_.emplace_back(std::move(k), unescape(line.substr(tab + 1)));
    }
    if (add_title_case) {
        size_t base = d->entries_.size();
        for (size_t i = 0; i < base; ++i) {
            const std::string &v = d->entries_[i].second;
            if (v.find(' ') == std::string::npos || v.size() > 60)
                continue;
            std::string t = df_title(v);
            if (t == v || seen.count(t))
                continue;
            std::string sentence = v;
            sentence[0] = (char)charset::upper((uint8_t)sentence[0]);
            seen.insert(t);
            d->entries_.emplace_back(std::move(t), std::move(sentence));
        }
    }
    d->finalize();
    return d;
}

void Dictionary::finalize() {
    map_.reserve(entries_.size() * 2);
    for (auto &e : entries_) {
        map_[e.first] = &e.second;
        size_t b = bucket(e.first.size());
        lenmask_[(uint8_t)e.first[0]][b >> 6] |= 1ull << (b & 63);
    }
}

const std::string *Dictionary::find(const char *p, size_t n) const {
    if (n < 2 || !p)
        return nullptr;
    size_t b = bucket(n);
    if (!(lenmask_[(uint8_t)p[0]][b >> 6] & (1ull << (b & 63))))
        return nullptr;
    auto it = map_.find(std::string_view(p, n));
    return it == map_.end() ? nullptr : it->second;
}

} // namespace trad
