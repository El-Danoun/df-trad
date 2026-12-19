#include "language.h"

#include "fr/french.h"

namespace trad {

std::unique_ptr<Language> make_language(const std::string &code) {
    if (code == "fr")
        return std::make_unique<French>();
    return std::make_unique<Language>();
}

} // namespace trad
