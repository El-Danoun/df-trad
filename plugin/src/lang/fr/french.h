// French grammar for the texts DF puts together
#pragma once

#include "../language.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace trad {

class French : public Language {
public:
    void load(DFHack::color_ostream &out) override;

    bool reorder_item_name(std::string &s) const override;
    bool fix_world_names(std::string &s) const override;
    bool fix_case(std::string &s) const override;
    std::string agree(const std::string &s, char sex) const override;
    void localize_link(std::vector<std::string> &words, std::vector<bool> &drop, char sex) const override;
    std::string profession(const std::string &prof, char sex) const override;

private:
    // Words of the DF language (words.tsv): noun genders, adjective feminines
    struct Words {
        std::unordered_map<std::string, char> gender;     // noun (lowercase) -> 'm' / 'f'
        std::unordered_map<std::string, std::string> fem; // masculine adjective -> feminine
        std::unordered_set<std::string> adj;              // adjectives, every form
    };
    // Item names: DF writes "[creature] [material] [item]", lists from order*.tsv
    struct ItemOrder {
        std::unordered_set<std::string> materials, creatures, de_nouns;
        std::unordered_map<std::string, std::string> post_adj; // every form -> "masculine\tfeminine"
        bool empty() const { return materials.empty(); }
    };

    bool reorder_core(std::string &core) const;
    bool postpose_adjective(std::vector<std::string> &w, std::string &core) const;

    std::shared_ptr<const Words> words_;
    std::shared_ptr<const ItemOrder> order_;
    std::shared_ptr<const std::unordered_map<std::string, std::string>> feminine_; // professions
};

} // namespace trad
