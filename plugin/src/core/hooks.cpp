#include "hooks.h"

#include "df_version.h"
#include "fit.h"
#include "translator.h"

#include "ColorText.h"
#include "df/global_objects.h"
#include "df/graphic.h"

#include <MinHook.h>
#include <windows.h>

#include <atomic>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <vector>

using DFHack::color_ostream;

namespace trad::hooks {
namespace {

// ---- Drawing ---------------------------------------------------------------------------
using addst_fn = void(__fastcall *)(void *gps, const std::string *s, int just, int space);
using addst_flag_fn = void(__fastcall *)(void *gps, const std::string *s, int just, int space, int sflag);
addst_fn o_addst = nullptr, o_addst_top = nullptr;
addst_flag_fn o_addst_flag = nullptr;

std::atomic<int> g_trace_left{0};
std::mutex g_trace_mutex;
std::vector<std::string> g_trace;

std::atomic<DWORD> g_sim_tid{0}, g_draw_tid{0};
std::atomic<uint64_t> g_str_sim{0}, g_str_draw{0}, g_str_other{0};

void trace_call(const char *fn, const std::string *in, const std::string *out, int just, int space) {
    if (g_trace_left.load(std::memory_order_relaxed) <= 0 || g_trace_left.fetch_sub(1) <= 0)
        return;
    auto *g = df::global::gps;
    char buf[96];
    snprintf(buf, sizeof buf, "%s\tx=%d\ty=%d\tjust=%d\tspace=%d\tclip=%ld..%ld\t", fn, g ? g->screenx : -1,
             g ? g->screeny : -1, just, space, g ? g->clipx[0] : -1, g ? g->clipx[1] : -1);
    std::lock_guard<std::mutex> lk(g_trace_mutex);
    g_trace.push_back(buf + (in ? *in : std::string()) + "\t" + (out ? *out : std::string()));
}

void __fastcall h_addst(void *gps, const std::string *s, int just, int space) {
    g_draw_tid.store(GetCurrentThreadId(), std::memory_order_relaxed);
    const std::string *t = fit::fit_width(0, translator::translate_drawn(s), just);
    trace_call("addst", s, t, just, space);
    o_addst(gps, t, just, space);
}
void __fastcall h_addst_top(void *gps, const std::string *s, int just, int space) {
    const std::string *t = fit::fit_width(1, translator::translate_drawn(s), just);
    trace_call("top", s, t, just, space);
    o_addst_top(gps, t, just, space);
}
void __fastcall h_addst_flag(void *gps, const std::string *s, int just, int space, int sflag) {
    const std::string *t = fit::fit_width(0, translator::translate_drawn(s), just);
    trace_call("flag", s, t, just, space);
    o_addst_flag(gps, t, just, space, sflag);
}

// ---- Strings ---------------------------------------------------------------------------
// this, const char *src, size_t n -> this. The 4th register is passed on as is
using strn_fn = void *(__fastcall *)(void *self, const char *src, size_t n, void *r9);
strn_fn o_assign = nullptr, o_append = nullptr, o_ctor = nullptr;

void count_thread() {
    DWORD t = GetCurrentThreadId();
    (t == g_sim_tid ? g_str_sim : t == g_draw_tid ? g_str_draw : g_str_other).fetch_add(1, std::memory_order_relaxed);
}
void *__fastcall h_assign(void *self, const char *src, size_t n, void *r9) {
    count_thread();
    translator::translate_raw(src, n);
    return o_assign(self, src, n, r9);
}
void *__fastcall h_append(void *self, const char *src, size_t n, void *r9) {
    count_thread();
    translator::translate_raw(src, n);
    return o_append(self, src, n, r9);
}
void *__fastcall h_ctor(void *self, const char *src, size_t n, void *r9) {
    count_thread();
    translator::translate_raw(src, n);
    return o_ctor(self, src, n, r9);
}

// ---- Install ---------------------------------------------------------------------------
struct HookDef {
    uintptr_t rva;
    void *detour;
    void **orig;
    const char *name;
    bool strings; // "strings" family
    void *target;
};
HookDef g_hooks[] = {
    {df_version::kAddst, (void *)&h_addst, (void **)&o_addst, "addst", false, nullptr},
    {df_version::kAddstTop, (void *)&h_addst_top, (void **)&o_addst_top, "addst_top", false, nullptr},
    {df_version::kAddstFlag, (void *)&h_addst_flag, (void **)&o_addst_flag, "addst_flag", false, nullptr},
    {df_version::kStringAssign, (void *)&h_assign, (void **)&o_assign, "string_assign", true, nullptr},
    {df_version::kStringAppend, (void *)&h_append, (void **)&o_append, "string_append", true, nullptr},
    {df_version::kStringCtor, (void *)&h_ctor, (void **)&o_ctor, "string_ctor", true, nullptr},
};
bool g_installed = false;
bool g_strings_on = true;

bool check_binary(std::string &err) {
    auto base = reinterpret_cast<uint8_t *>(GetModuleHandleW(nullptr));
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER *>(base);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64 *>(base + dos->e_lfanew);
    if (nt->FileHeader.TimeDateStamp != df_version::kTimestamp) {
        char buf[200];
        snprintf(buf, sizeof buf, "version de DF inattendue (horodatage PE 0x%08X) : adresses valables pour %s",
                 (unsigned)nt->FileHeader.TimeDateStamp, df_version::kName);
        err = buf;
        return false;
    }
    for (auto &h : g_hooks)
        h.target = base + h.rva;
    return true;
}

// Turns the wanted hooks on / off in one go (MinHook suspends the threads)
MH_STATUS apply_state(bool draw, bool strings) {
    for (auto &h : g_hooks) {
        bool want = h.strings ? strings : draw;
        MH_STATUS s = want ? MH_QueueEnableHook(h.target) : MH_QueueDisableHook(h.target);
        if (s != MH_OK && s != MH_ERROR_ENABLED && s != MH_ERROR_DISABLED)
            return s;
    }
    return MH_ApplyQueued();
}

} // namespace

bool install(std::string &err) {
    if (g_installed)
        return true;
    if (!check_binary(err))
        return false;
    MH_STATUS s = MH_Initialize();
    if (s != MH_OK && s != MH_ERROR_ALREADY_INITIALIZED) {
        err = std::string("MH_Initialize: ") + MH_StatusToString(s);
        return false;
    }
    for (auto &h : g_hooks) {
        s = MH_CreateHook(h.target, h.detour, h.orig);
        if (s != MH_OK) {
            err = std::string("MH_CreateHook ") + h.name + ": " + MH_StatusToString(s);
            MH_Uninitialize();
            return false;
        }
    }
    s = apply_state(true, g_strings_on);
    if (s != MH_OK) {
        err = std::string("MH_ApplyQueued: ") + MH_StatusToString(s);
        MH_Uninitialize();
        return false;
    }
    g_installed = true;
    return true;
}

void uninstall() {
    if (!g_installed)
        return;
    pause();
    MH_Uninitialize();
    g_installed = false;
}

bool installed() { return g_installed; }

void pause() {
    if (!g_installed)
        return;
    MH_DisableHook(MH_ALL_HOOKS);
    // Let a call that's inside a hook finish before the tables or the DLL change
    Sleep(100);
}

void resume() {
    if (g_installed)
        apply_state(true, g_strings_on);
}

bool set_strings(bool on, std::string &err) {
    g_strings_on = on;
    if (!g_installed)
        return true;
    MH_STATUS s = apply_state(true, on);
    if (s != MH_OK) {
        err = MH_StatusToString(s);
        return false;
    }
    return true;
}

bool strings_on() { return g_strings_on; }

void trace(int n) { g_trace_left = n; }

void save_trace(color_ostream &out, const std::string &path) {
    std::lock_guard<std::mutex> lk(g_trace_mutex);
    std::ofstream f(path, std::ios::binary);
    for (auto &l : g_trace)
        f << l << '\n';
    out.print("trad: {} appels écrits dans {}\n", g_trace.size(), path);
    g_trace.clear();
}

void set_simulation_thread() { g_sim_tid = GetCurrentThreadId(); }

void status(color_ostream &out) {
    out.print("trad: hooks {}, chaînes {} ; par fil : simulation {}, dessin {}, autres {}\n",
              g_installed ? "posés" : "absents", g_strings_on ? "actives" : "coupées", g_str_sim.load(),
              g_str_draw.load(), g_str_other.load());
}

} // namespace trad::hooks
