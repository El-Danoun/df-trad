// What changes from one language to another and doesn't fit in a data file: the
// grammar applied to the texts DF puts together word by word
//
// The engine (dictionary, rules, LLM, sheets, Legends, DFHack windows) is shared. A
// new language works with just its data (langs/<code>/) and the base class, which
// doesn't touch anything, you derive Language when the grammar needs help (word order,
// agreement, articles). Every text in or out is in the language encoding (charset.h)
#pragma once

#include "ColorText.h"

#include <memory>
#include <string>
#include <vector>

namespace trad {

class Language {
public:
    virtual ~Language() = default;

    // Grammar data (word genders, feminine forms...), read again on each
    // activation. Nothing's required: a missing file leaves the function without effect
    virtual void load(DFHack::color_ostream &) {}

    // Fixes on drawing, in this order, after the dictionary: item name order
    // (before the rules), then world names and case (after). True if the text changed
    virtual bool reorder_item_name(std::string &) const { return false; }
    virtual bool fix_world_names(std::string &) const { return false; }
    virtual bool fix_case(std::string &) const { return false; }

    // Dictionary agreement marks ("heureux*se") resolved from the sex ('f', 'm', 0)
    virtual std::string agree(const std::string &s, char /*sex*/) const { return s; }

    // Words of a Legends link ("the dwarf Urist"): translated and agreed with the figure's
    // sex, drop marks the words to remove (elided article, possessive)
    virtual void localize_link(std::vector<std::string> & /*words*/, std::vector<bool> & /*drop*/, char /*sex*/) const {}

    // Profession agreed with the figure's sex ("Planteur" -> "Planteuse")
    virtual std::string profession(const std::string &prof, char /*sex*/) const { return prof; }

    // World names rewritten with the language grammar ("names on|off" command)
    bool world_names_on = true;
};

// Language for the given code: dedicated class if there is one, base class otherwise
std::unique_ptr<Language> make_language(const std::string &code);

} // namespace trad
