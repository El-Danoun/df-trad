// Fix rules: regular expressions applied after the dictionary, for the
// phrasing that word by word assembly gives ("Milieu Hiver" -> "Mi-hiver")
// The language's rules.tsv file: "regex<TAB>replacement", in the language encoding
#pragma once

#include <memory>
#include <regex>
#include <string>
#include <vector>

namespace trad {

class Rules {
public:
    static std::shared_ptr<Rules> load(const std::string &path, std::string &err);

    // Applies every rule in order, returns true if the text changed
    bool apply(std::string &s) const;
    size_t size() const { return rules_.size(); }
    bool empty() const { return rules_.empty(); }

private:
    struct Rule {
        std::regex re;
        std::string rep;
    };
    std::vector<Rule> rules_;
};

} // namespace trad
