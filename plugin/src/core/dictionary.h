// Exact dictionary: English text -> translation, both in the language encoding
//
// TSV file ("English<TAB>translation", \t \n \\ escaped). Looked up for every
// string DF builds or draws: a prefilter on first byte and length skips the
// hashing for the vast majority of strings that aren't there
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace trad {

class Dictionary {
public:
    // "Title Case" variants (DF capitalizes every word of some labels
    // after translation) added if add_title_case: "Tailleur De Pierre" -> "Tailleur de pierre"
    static std::shared_ptr<Dictionary> load(const std::string &path, bool add_title_case, std::string &err);

    const std::string *find(const char *p, size_t n) const;
    const std::string *find(const std::string &s) const { return find(s.data(), s.size()); }
    size_t size() const { return entries_.size(); }

private:
    struct Hash {
        using is_transparent = void;
        size_t operator()(std::string_view s) const noexcept { return std::hash<std::string_view>{}(s); }
    };
    static size_t bucket(size_t n) { return n < 511 ? n : 511; }
    void finalize();

    std::vector<std::pair<std::string, std::string>> entries_; // stable storage
    std::unordered_map<std::string_view, const std::string *, Hash, std::equal_to<>> map_;
    uint64_t lenmask_[256][8] = {}; // lengths present (bit min(n,511)) per first byte
};

// Lines of a TSV file, without the trailing \r
std::vector<std::vector<std::string>> read_tsv(const std::string &path, bool *opened = nullptr);
std::string unescape(const std::string &s);
std::string escape_tsv(const std::string &s);

} // namespace trad
