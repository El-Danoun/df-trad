// Letters added to the DF font, in memory
//
// The CP437 font of DF doesn't have every letter of a language (in French: À Â È Ê Ë Î Ï Ô
// Ù Û œ Œ). Like dfint, we put them in slots DF doesn't use (the language's
// glyphs.tsv). Nothing is written to the game files: each glyph is built from
// the ones of the loaded font (capital + accent of the accented lowercase, or two letters
// side by side), registered as a texture by DFHack, and the texpos table of each font
// (basic/small/large, top/bottom) is pointed at it. "font off" puts the tables back
#include "font.h"

#include "../core/charset.h"

#include "ColorText.h"
#include "df/enabler.h"
#include "df/global_objects.h"
#include "df/init.h"
#include "modules/DFSDL.h"
#include "modules/Textures.h"

#include <SDL_pixels.h>
#include <SDL_surface.h>

#include <algorithm>
#include <cstring>
#include <unordered_map>
#include <vector>

using DFHack::color_ostream;
using namespace DFHack;

namespace trad::font {
namespace {

struct FontPatch {
    long *table;
    uint8_t slot;
    long old_texpos;
    long new_texpos;
};
std::vector<FontPatch> g_patches;
std::vector<TexposHandle> g_handles;

struct Glyph {
    int w = 0, h = 0;
    std::vector<uint32_t> px; // RGBA32, row by row
    bool on(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h && (px[y * w + x] >> 24) > 0x40; }
};

// Pixels of a DF texture, converted to RGBA32
bool read_glyph(long texpos, Glyph &g) {
    auto &raws = df::global::enabler->textures.raws;
    if (texpos < 0 || (size_t)texpos >= raws.size() || !raws[texpos])
        return false;
    auto *src = (SDL_Surface *)raws[texpos];
    SDL_PixelFormat *fmt = DFSDL::DFSDL_AllocFormat(SDL_PIXELFORMAT_RGBA32);
    if (!fmt)
        return false;
    SDL_Surface *s = DFSDL::DFSDL_ConvertSurface(src, fmt, 0);
    if (!s)
        return false;
    g.w = s->w;
    g.h = s->h;
    g.px.resize((size_t)g.w * g.h);
    for (int y = 0; y < g.h; ++y)
        memcpy(&g.px[(size_t)y * g.w], (uint8_t *)s->pixels + (size_t)y * s->pitch, (size_t)g.w * 4);
    DFSDL::DFSDL_FreeSurface(s);
    return true;
}

int top_row(const Glyph &g) {
    for (int y = 0; y < g.h; ++y)
        for (int x = 0; x < g.w; ++x)
            if (g.on(x, y))
                return y;
    return g.h;
}
int bottom_row(const Glyph &g) {
    for (int y = g.h - 1; y >= 0; --y)
        for (int x = 0; x < g.w; ++x)
            if (g.on(x, y))
                return y;
    return -1;
}

// Capital + accent: the accent = pixels of the accented lowercase above the x
// height (top of the "o"). If there's not enough room, the capital goes down into the
// descender space, then the accent loses its top rows
bool compose_accent(const Glyph &cap, const Glyph &acc, const Glyph &low, Glyph &out) {
    if (cap.w != acc.w || cap.h != acc.h || cap.w != low.w || cap.h != low.h)
        return false;
    int lt = top_row(low);
    int a0 = cap.h, a1 = -1;
    for (int y = 0; y < lt; ++y)
        for (int x = 0; x < acc.w; ++x)
            if (acc.on(x, y)) {
                a0 = (std::min)(a0, y);
                a1 = (std::max)(a1, y);
            }
    if (a1 < 0)
        return false;
    int ah = a1 - a0 + 1;
    int ct = top_row(cap), cb = bottom_row(cap);
    int room_below = cap.h - 1 - cb;
    // Wanted layout: accent, an empty row, capital
    int need = ah + 1 - ct;
    int shift = (std::max)(0, (std::min)(need, room_below));
    int gap = 1;
    if (ah + gap > ct + shift)
        gap = 0;
    int cut = (std::max)(0, ah + gap - (ct + shift)); // accent rows dropped
    out.w = cap.w;
    out.h = cap.h;
    out.px.assign(cap.px.size(), 0);
    for (int y = 0; y < cap.h; ++y)
        for (int x = 0; x < cap.w; ++x)
            if (y + shift < cap.h)
                out.px[(size_t)(y + shift) * cap.w + x] = cap.px[(size_t)y * cap.w + x];
    int base = ct + shift - gap - ah; // first accent row in the glyph
    for (int y = a0 + cut; y <= a1; ++y)
        for (int x = 0; x < acc.w; ++x)
            if (acc.on(x, y)) {
                int ty = base + (y - a0);
                if (ty >= 0 && ty < out.h)
                    out.px[(size_t)ty * out.w + x] = acc.px[(size_t)y * acc.w + x];
            }
    return true;
}

// Ligature: left half of the first letter (up to its rightmost column minus
// one), then the second letter shifted to stick to it, all squeezed into the slot
bool compose_ligature(const Glyph &a, const Glyph &b, Glyph &out) {
    if (a.w != b.w || a.h != b.h)
        return false;
    auto cols = [](const Glyph &g, int &l, int &r) {
        l = g.w, r = -1;
        for (int x = 0; x < g.w; ++x)
            for (int y = 0; y < g.h; ++y)
                if (g.on(x, y)) {
                    l = (std::min)(l, x);
                    r = (std::max)(r, x);
                }
    };
    int al, ar, bl, br;
    cols(a, al, ar);
    cols(b, bl, br);
    if (ar < 0 || br < 0)
        return false;
    // From "a" we keep columns al..ar-1 (its right part is covered by the "e"),
    // then "b" from its second column, we squeeze if the total goes over the slot
    int wa = (std::max)(1, (ar - al)), wb = br - bl;
    int total = wa + wb;
    int start = (std::max)(0, (a.w - total) / 2);
    out.w = a.w;
    out.h = a.h;
    out.px.assign(a.px.size(), 0);
    auto put = [&](const Glyph &g, int sx, int dx) {
        if (dx < 0 || dx >= out.w)
            return;
        for (int y = 0; y < g.h; ++y)
            if (g.on(sx, y))
                out.px[(size_t)y * out.w + dx] = g.px[(size_t)y * g.w + sx];
    };
    int dx = start;
    for (int x = al; x < al + wa && dx < out.w; ++x)
        put(a, x, dx++);
    for (int x = bl + 1; x <= br && dx < out.w; ++x)
        put(b, x, dx++);
    return true;
}

bool patch_table(long *table, std::unordered_map<long, long> &made) {
    if (!table || table['A'] <= 0)
        return false;
    for (auto &ag : charset::extra_glyphs()) {
        long key = (table['A'] << 8) | ag.slot; // same font already done
        auto it = made.find(key);
        long tp = -1;
        if (it != made.end()) {
            tp = it->second;
        } else {
            Glyph out, a, b;
            bool ok = read_glyph(table[ag.base], a) && read_glyph(table[ag.second], b);
            if (ag.recipe == charset::ExtraGlyph::Recipe::Accent) {
                Glyph low;
                ok = ok && read_glyph(table['o'], low) && compose_accent(a, b, low, out);
            } else {
                ok = ok && compose_ligature(a, b, out);
            }
            if (!ok)
                continue;
            auto h = Textures::createTile(out.px, out.w, out.h, false);
            tp = Textures::getTexposByHandle(h);
            if (tp < 0)
                continue;
            g_handles.push_back(h);
            made[key] = tp;
        }
        g_patches.push_back({table, ag.slot, table[ag.slot], tp});
        table[ag.slot] = tp;
    }
    return true;
}

} // namespace

void off() {
    for (auto it = g_patches.rbegin(); it != g_patches.rend(); ++it)
        it->table[it->slot] = it->old_texpos;
    g_patches.clear();
    for (auto h : g_handles)
        Textures::deleteHandle(h);
    g_handles.clear();
}

int on() {
    off();
    auto &f = df::global::init->font;
    std::unordered_map<long, long> made;
    int n = 0;
    for (auto *t : {f.basic_font_texpos.data(), f.small_font_texpos.data(), f.large_font_texpos.data(),
                    f.basic_font_texpos_top.data(), f.small_font_texpos_top.data(), f.large_font_texpos_top.data(),
                    f.basic_font_texpos_bot.data(), f.small_font_texpos_bot.data(), f.large_font_texpos_bot.data()})
        n += patch_table(t, made) ? 1 : 0;
    return n;
}

// When the game starts (package: enable in dfhack*.init), the fonts may not be
// loaded yet, and DF reloads them when the window size or the settings change
// Checked from time to time from plugin_onupdate: we rebuild if our slots are gone
void check() {
    static int tick = 0;
    if (++tick < 600)
        return;
    tick = 0;
    auto &f = df::global::init->font;
    if (f.basic_font_texpos[(int)'A'] <= 0)
        return; // no font yet
    bool ok = !g_patches.empty();
    for (auto &p : g_patches)
        if (p.table[p.slot] != p.new_texpos) {
            ok = false;
            break;
        }
    if (ok)
        return;
    g_patches.clear(); // original values lost with the old font
    g_handles.clear();
    on();
}

// Text preview of a glyph (console), to check the composition
void dump(color_ostream &out, uint8_t ch) {
    auto &f = df::global::init->font;
    const char *names[] = {"basic", "small", "large"};
    long *tables[] = {f.basic_font_texpos.data(), f.small_font_texpos.data(), f.large_font_texpos.data()};
    for (int i = 0; i < 3; ++i) {
        Glyph g;
        if (!read_glyph(tables[i][ch], g))
            continue;
        out.print("{} 0x{:02X} ({}x{})\n", names[i], ch, g.w, g.h);
        for (int y = 0; y < g.h; ++y) {
            std::string row;
            for (int x = 0; x < g.w; ++x)
                row.push_back(g.on(x, y) ? '#' : '.');
            out.print("  {}\n", row);
        }
    }
}

} // namespace trad::font
