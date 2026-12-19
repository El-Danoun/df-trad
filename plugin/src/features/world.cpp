#include "world.h"

#include "../core/hooks.h"
#include "../core/translator.h"
#include "../paths.h"

#include "Core.h"

using DFHack::color_ostream;

namespace trad::world {
namespace {

void run(color_ostream &out, const std::string &cmd) { DFHack::Core::getInstance().runCommand(out, cmd); }

void raws(color_ostream &out, const char *mode) {
    run(out, "lua -f " + paths::lua("raws.lua") + " " + mode + " " + paths::data(""));
}

void words(color_ostream &out, bool revert) {
    run(out, "lua -f " + paths::lua("world_words.lua") + " " + paths::data("words.tsv") + (revert ? " revert" : ""));
}

// raws.lua rewrites order_dyn.tsv from the loaded raws: the grammar reads it again
void reload_grammar(color_ostream &out) {
    hooks::pause();
    translator::language().load(out);
    translator::invalidate();
    hooks::resume();
}

} // namespace

void on_world_loaded(color_ostream &out) {
    // the scripts' saved state is about the old world: forget it
    raws(out, "forget");
    run(out, "lua -f " + paths::lua("world_words.lua") + " - forget");
    raws(out, "apply");
    reload_grammar(out);
    apply_words(out);
}

void refresh(color_ostream &out) {
    raws(out, "revert");
    raws(out, "apply");
    reload_grammar(out);
    words(out, true);
    apply_words(out);
}

void apply_words(color_ostream &out) {
    if (translator::language().world_names_on)
        words(out, false);
}

void set_names(color_ostream &out, bool on) {
    translator::language().world_names_on = on;
    words(out, !on);
    translator::invalidate();
}

} // namespace trad::world
