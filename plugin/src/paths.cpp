#include "paths.h"

#include <fstream>
#include <windows.h>

// Repo folders, set by CMake for the dev build
#ifndef TRAD_DATA_DIR
#define TRAD_DATA_DIR "build/data"
#endif
#ifndef TRAD_SOURCE_DIR
#define TRAD_SOURCE_DIR "."
#endif
#ifndef TRAD_TRACE_DIR
#define TRAD_TRACE_DIR "traces"
#endif
#ifndef TRAD_LLAMA_DIR
#define TRAD_LLAMA_DIR "llama"
#endif

namespace trad::paths {
namespace {
constexpr const char *kPkgDir = "hack/trad";

bool exists(const std::string &p) { return GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

std::string read_language() {
    std::ifstream f(std::string(kPkgDir) + "/language.txt");
    std::string code;
    if (f && std::getline(f, code)) {
        while (!code.empty() && (code.back() == '\r' || code.back() == ' '))
            code.pop_back();
        if (!code.empty())
            return code;
    }
    return "fr";
}

std::string &lang_ref() {
    static std::string code = read_language();
    return code;
}
} // namespace

bool installed() {
    static const bool yes = exists(std::string(kPkgDir) + "/lua");
    return yes;
}

const std::string &language() { return lang_ref(); }
void set_language(const std::string &code) { lang_ref() = code; }

std::string data(const std::string &name) {
    return std::string(installed() ? kPkgDir : TRAD_DATA_DIR) + "/" + language() + "/" + name;
}
std::string lua(const std::string &name) { return std::string(installed() ? kPkgDir : TRAD_SOURCE_DIR) + "/lua/" + name; }
std::string trace(const std::string &name) {
    std::string dir = installed() ? std::string(kPkgDir) + "/traces" : std::string(TRAD_TRACE_DIR);
    CreateDirectoryA(dir.c_str(), nullptr); // already there: no effect
    return dir + "/" + name;
}
std::string llama_dir() { return installed() ? std::string(kPkgDir) + "/llama" : std::string(TRAD_LLAMA_DIR); }

} // namespace trad::paths
