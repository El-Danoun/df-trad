// trad: Dwarf Fortress translated live, in game
//
// DFHack entry point: console commands and plugin lifecycle. The work is
// done by the modules:
//  core/      hooks in DF, dictionary, rules, label width, encoding
//  lang/      grammar specific to each language (lang/fr for French)
//  llm/       generated texts translated by a local LLM (llama-server)
//  features/  announcements, sheets, Legends, DFHack windows, font, loaded world
//
// DFHack console:
//  enable trad                    installs the hooks, loads the language (hack/trad/language.txt)
//  trad [status]                  state and counters
//  trad lang <code>               switches language (data in hack/trad/<code>/)
//  trad reload [dictionary]       reads the language data again
//  trad llm on|off|status         generated texts translated by the local LLM
//  trad sheets|legends on|off     sheets, Legends mode (with the LLM)
//  trad ui on|off|reload|save [f] DFHack windows
//  trad names on|off|reload       world names translated
//  trad strings on|off            string hooks (composed texts)
//  trad font on|off|dump <hex>    letters added to the font
//  trad test <text>               translates a text as if it was drawn
//   trad fit on|off, overflow save [f], misses on|off|clear|save [f], trace <n>|save [f]
//  disable trad                   removes everything
#include "PluginManager.h"
#include "PluginLua.h"

#include "core/charset.h"
#include "core/fit.h"
#include "core/hooks.h"
#include "core/translator.h"
#include "features/dfhack_ui.h"
#include "features/font.h"
#include "features/legends.h"
#include "features/reports.h"
#include "features/sheets.h"
#include "features/world.h"
#include "llm/llm.h"
#include "paths.h"

#include "df/enabler.h"
#include "df/gamest.h"
#include "df/graphic.h"
#include "df/init.h"
#include "df/global_objects.h"
#include "df/world.h"

#include <fstream>

using namespace DFHack;

DFHACK_PLUGIN("trad");
DFHACK_PLUGIN_IS_ENABLED(is_enabled);
REQUIRE_GLOBAL(world);
REQUIRE_GLOBAL(gps);
REQUIRE_GLOBAL(init);
REQUIRE_GLOBAL(enabler);
REQUIRE_GLOBAL(game);

namespace {

using namespace trad;

// Reads all the language data again, hooks off while the tables are replaced
bool load_language(color_ostream &out, const std::string &dict_path = "") {
    hooks::pause();
    bool ok = translator::load(out, dict_path);
    if (ok)
        fit::load(out);
    hooks::resume();
    if (!ok)
        return false;
    dfhack_ui::load(out);
    if (is_enabled) {
        font::on();
        if (Core::getInstance().isWorldLoaded())
            trad::world::refresh(out);
    }
    return true;
}

bool on_off(const std::vector<std::string> &p, bool &value) {
    if (p.size() < 2 || (p[1] != "on" && p[1] != "off"))
        return false;
    value = p[1] == "on";
    return true;
}

std::string arg_or(const std::vector<std::string> &p, size_t i, const std::string &def) {
    return p.size() > i ? p[i] : def;
}

void print_status(color_ostream &out) {
    auto s = translator::stats();
    out.print("trad: langue {}, dictionnaire {} entrées ({})\n", paths::language(),
              translator::dictionary() ? translator::dictionary()->size() : 0, translator::dictionary_path());
    out.print("trad: dessin {} appels / {} remplacés ; chaînes {} appels / {} remplacées ; {} corrigées par la "
              "grammaire, {} noms d'objets remis dans l'ordre\n",
              s.draw_calls, s.draw_hits, s.string_calls, s.string_hits, s.polished, s.reorders);
    hooks::status(out);
    fit::status(out);
    llm::status(out);
    sheets::status(out);
    legends::status(out);
    dfhack_ui::status(out);
}

command_result do_command(color_ostream &out, std::vector<std::string> &p) {
    const std::string cmd = p.empty() ? "status" : p[0];
    bool v = false;
    if (cmd == "status") {
        print_status(out);
    } else if (cmd == "lang" && p.size() > 1) {
        std::string old = paths::language();
        paths::set_language(p[1]);
        if (!load_language(out)) {
            paths::set_language(old);
            load_language(out);
            return CR_FAILURE;
        }
    } else if (cmd == "reload") {
        return load_language(out, arg_or(p, 1, "")) ? CR_OK : CR_FAILURE;
    } else if (cmd == "llm") {
        std::string sub = arg_or(p, 1, "status");
        if (sub == "on") {
            if (!llm::start(out))
                return CR_FAILURE;
            reports::rescan(); // picks up the latest announcements with the model
        } else if (sub == "off") {
            llm::stop(true);
            out.print("trad: LLM coupé, serveur arrêté s'il avait été lancé par le plugin\n");
        } else if (sub == "status") {
            llm::status(out);
        } else {
            return CR_WRONG_USAGE;
        }
    } else if (cmd == "sheets") {
        if (on_off(p, v))
            sheets::set_enabled(v);
        sheets::status(out);
    } else if (cmd == "legends") {
        if (on_off(p, v))
            legends::set_enabled(v);
        legends::status(out);
    } else if (cmd == "ui") {
        std::string sub = arg_or(p, 1, "status");
        if (on_off(p, v))
            dfhack_ui::set_enabled(v);
        else if (sub == "reload")
            dfhack_ui::load(out);
        else if (sub == "save")
            dfhack_ui::save_misses(out, arg_or(p, 2, paths::trace("ui_manquants.txt")));
        else if (sub != "status")
            return CR_WRONG_USAGE;
        dfhack_ui::status(out);
    } else if (cmd == "names") {
        std::string sub = arg_or(p, 1, "status");
        if (on_off(p, v))
            trad::world::set_names(out, v);
        else if (sub == "reload")
            load_language(out);
        else if (sub != "status")
            return CR_WRONG_USAGE;
        out.print("trad: noms du monde {}\n", translator::language().world_names_on ? "traduits" : "d'origine");
    } else if (cmd == "strings" && on_off(p, v)) {
        std::string err;
        if (!hooks::set_strings(v, err)) {
            out.printerr("trad: {}\n", err);
            return CR_FAILURE;
        }
        out.print("trad: hooks de chaînes {}\n", v ? "actifs" : "coupés");
    } else if (cmd == "font") {
        std::string sub = arg_or(p, 1, "on");
        if (sub == "on")
            out.print("trad: {} polices complétées\n", font::on());
        else if (sub == "off")
            font::off();
        else if (sub == "dump" && p.size() > 2)
            font::dump(out, (uint8_t)std::stoul(p[2], nullptr, 16));
        else
            return CR_WRONG_USAGE;
    } else if (cmd == "test" && p.size() > 1) {
        // translates a text as if it was drawn: "trad test x(lama laine gant)x"
        std::string text = p[1];
        for (size_t i = 2; i < p.size(); ++i)
            text += " " + p[i];
        std::string s = charset::from_utf8(text);
        out.print("{}\n", charset::to_utf8(*translator::translate_drawn(&s)));
    } else if (cmd == "fit" && on_off(p, v)) {
        fit::set_enabled(v);
        fit::status(out);
    } else if (cmd == "overflow" && arg_or(p, 1, "") == "save") {
        fit::save_overflows(out, arg_or(p, 2, paths::trace("debordements.txt")));
    } else if (cmd == "trace" && p.size() > 1) {
        if (p[1] == "save")
            hooks::save_trace(out, arg_or(p, 2, paths::trace("trace.txt")));
        else
            hooks::trace(std::stoi(p[1]));
    } else if (cmd == "misses" && p.size() > 1) {
        if (on_off(p, v)) {
            translator::record_misses(v);
        } else if (p[1] == "clear") {
            translator::clear_misses();
        } else if (p[1] == "save") {
            std::string path = arg_or(p, 2, paths::trace("manquants.txt"));
            auto m = translator::misses();
            std::ofstream f(path, std::ios::binary);
            for (auto &s : m)
                f << s << '\n';
            out.print("trad: {} chaînes écrites dans {}\n", m.size(), path);
        } else {
            return CR_WRONG_USAGE;
        }
    } else {
        return CR_WRONG_USAGE;
    }
    return CR_OK;
}

} // namespace

DFhackCExport command_result plugin_init(color_ostream &out, std::vector<PluginCommand> &commands) {
    commands.push_back(PluginCommand("trad", "Traduction de DF, en direct.", do_command, false, false,
                                     "trad [status|lang <code>|reload|llm on|off|sheets on|off|legends on|off|"
                                     "ui on|off|reload|save|names on|off|strings on|off|font on|off|fit on|off|"
                                     "overflow save|misses on|off|clear|save|trace <n>|save|test <texte>]\n"
                                     "Activer d'abord le plugin : enable trad\n"));
    return CR_OK;
}

DFhackCExport command_result plugin_enable(color_ostream &out, bool enable) {
    if (enable == is_enabled)
        return CR_OK;
    if (enable) {
        if (!translator::dictionary() && !translator::load(out))
            return CR_FAILURE;
        fit::load(out);
        std::string err;
        if (!hooks::install(err)) {
            out.printerr("trad: impossible de poser les hooks : {}\n", err);
            return CR_FAILURE;
        }
        is_enabled = true;
        out.print("trad: traduction active ({} polices complétées)\n", font::on());
        dfhack_ui::load(out);
        dfhack_ui::wrap(out);
        if (Core::getInstance().isWorldLoaded())
            trad::world::refresh(out);
        return CR_OK;
    }
    dfhack_ui::unwrap(out);
    llm::stop(false);
    hooks::uninstall();
    font::off();
    is_enabled = false;
    out.print("trad: traduction coupée\n");
    return CR_OK;
}

DFhackCExport command_result plugin_onstatechange(color_ostream &out, state_change_event event) {
    if (is_enabled && event == SC_WORLD_LOADED) {
        reports::rescan();
        trad::world::on_world_loaded(out);
    }
    return CR_OK;
}

DFhackCExport command_result plugin_onupdate(color_ostream &out) {
    if (!is_enabled)
        return CR_OK;
    hooks::set_simulation_thread();
    font::check();
    llm::update();
    reports::update();
    sheets::update();
    legends::update();
    translator::clear_substitutions(); // this frame's replacements, not useful afterwards
    return CR_OK;
}

DFhackCExport command_result plugin_shutdown(color_ostream &out) {
    if (is_enabled)
        dfhack_ui::unwrap(out);
    llm::stop(true);
    hooks::uninstall();
    font::off();
    is_enabled = false;
    return CR_OK;
}

using trad::dfhack_ui::ui_gen;
using trad::dfhack_ui::ui_tr;
DFHACK_PLUGIN_LUA_COMMANDS{
    DFHACK_LUA_COMMAND(ui_tr),
    DFHACK_LUA_COMMAND(ui_gen),
    DFHACK_LUA_END,
};

// Translation for other plugins (hd2d ImGui windows...), in UTF-8:
//   auto tr = (const char *(*)(const char *))GetProcAddress(GetModuleHandleA("trad.plug.dll"), "trad_tr_utf8");
//   ImGui::Button(tr ? tr("Settings") : "Settings");
extern "C" __declspec(dllexport) const char *trad_tr_utf8(const char *s) { return trad::dfhack_ui::translate_utf8(s); }
