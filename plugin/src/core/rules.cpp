#include "rules.h"

#include <fstream>

namespace trad {

std::shared_ptr<Rules> Rules::load(const std::string &path, std::string &err) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        err = "impossible d'ouvrir " + path;
        return nullptr;
    }
    auto rules = std::make_shared<Rules>();
    std::string line;
    int n = 0;
    while (std::getline(f, line)) {
        ++n;
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        size_t tab = line.find('\t');
        if (tab == std::string::npos)
            continue;
        try {
            rules->rules_.push_back(
                {std::regex(line.substr(0, tab), std::regex::ECMAScript | std::regex::optimize), line.substr(tab + 1)});
        } catch (const std::regex_error &e) {
            err = path + ":" + std::to_string(n) + ": " + e.what();
            return nullptr;
        }
    }
    return rules;
}

bool Rules::apply(std::string &s) const {
    bool changed = false;
    for (auto &r : rules_) {
        if (!std::regex_search(s, r.re))
            continue;
        s = std::regex_replace(s, r.re, r.rep);
        changed = true;
    }
    return changed;
}

} // namespace trad
