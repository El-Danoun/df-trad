#include "prompts.h"

#include <fstream>
#include <map>

namespace trad::llm::prompts {
namespace {
std::map<std::string, std::string> g_prompts;

void trim_newlines(std::string &s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r'))
        s.pop_back();
    while (!s.empty() && s.front() == '\n')
        s.erase(s.begin());
}
} // namespace

bool load(const std::string &path, std::string &err) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        err = "impossible d'ouvrir " + path;
        return false;
    }
    std::map<std::string, std::string> p;
    std::string line, name;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.size() > 2 && line.front() == '[' && line.back() == ']' && line.find(' ') == std::string::npos) {
            name = line.substr(1, line.size() - 2);
            p[name];
            continue;
        }
        if (!name.empty() && !(line.size() >= 1 && line[0] == '#' && p[name].empty()))
            p[name] += line + "\n";
    }
    for (auto &[k, v] : p)
        trim_newlines(v);
    g_prompts = std::move(p);
    return true;
}

const std::string &get(const std::string &name) {
    static const std::string empty;
    auto it = g_prompts.find(name);
    return it == g_prompts.end() ? empty : it->second;
}

} // namespace trad::llm::prompts
