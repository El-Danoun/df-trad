// Hooks installed in DF (MinHook), on functions of the executable:
// - drawing: graphicst::addst, top_addst and addst_flag, which DF uses to write a string
//   into the screen buffer
// - strings: std::string::assign(const char*, n), append(const char*, n) and the constructor
//   (const char*, n) compiled into DF. They see the literal pieces of the code go by
//   ("Year", "Mid-", announcement fragments) before they're put together: that's what translates
//   composed texts. Side effect: these texts can end up translated in the save
//
// The addresses only work for one DF version (df_version.h), the plugin refuses to
// install its hooks on another executable. Lives alongside other plugins that have their own
// MinHook (hd2d) as long as they don't hook the same functions
#pragma once

#include <string>

namespace DFHack {
class color_ostream;
}

namespace trad::hooks {

bool install(std::string &err);
void uninstall();
bool installed();

// Turns every hook off while the tables they read are replaced, then back on
void pause();
void resume();

// String hooks ("strings on|off"), drawing hooks stay installed
bool set_strings(bool on, std::string &err);
bool strings_on();

// Debug: records the next n draw calls (position, justification, width)
void trace(int n);
void save_trace(DFHack::color_ostream &out, const std::string &path);

// Simulation thread (plugin_onupdate), for the per-thread counters
void set_simulation_thread();
void status(DFHack::color_ostream &out);

} // namespace trad::hooks
