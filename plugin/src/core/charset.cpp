#include "charset.h"

#include <fstream>
#include <unordered_map>

namespace trad::charset {
namespace {

const uint16_t kCp437[256] = {
    0x0000, 0x263A, 0x263B, 0x2665, 0x2666, 0x2663, 0x2660, 0x2022, 0x25D8, 0x25CB, 0x25D9, 0x2642, 0x2640, 0x266A,
    0x266B, 0x263C, 0x25BA, 0x25C4, 0x2195, 0x203C, 0x00B6, 0x00A7, 0x25AC, 0x21A8, 0x2191, 0x2193, 0x2192, 0x2190,
    0x221F, 0x2194, 0x25B2, 0x25BC, 0x0020, 0x0021, 0x0022, 0x0023, 0x0024, 0x0025, 0x0026, 0x0027, 0x0028, 0x0029,
    0x002A, 0x002B, 0x002C, 0x002D, 0x002E, 0x002F, 0x0030, 0x0031, 0x0032, 0x0033, 0x0034, 0x0035, 0x0036, 0x0037,
    0x0038, 0x0039, 0x003A, 0x003B, 0x003C, 0x003D, 0x003E, 0x003F, 0x0040, 0x0041, 0x0042, 0x0043, 0x0044, 0x0045,
    0x0046, 0x0047, 0x0048, 0x0049, 0x004A, 0x004B, 0x004C, 0x004D, 0x004E, 0x004F, 0x0050, 0x0051, 0x0052, 0x0053,
    0x0054, 0x0055, 0x0056, 0x0057, 0x0058, 0x0059, 0x005A, 0x005B, 0x005C, 0x005D, 0x005E, 0x005F, 0x0060, 0x0061,
    0x0062, 0x0063, 0x0064, 0x0065, 0x0066, 0x0067, 0x0068, 0x0069, 0x006A, 0x006B, 0x006C, 0x006D, 0x006E, 0x006F,
    0x0070, 0x0071, 0x0072, 0x0073, 0x0074, 0x0075, 0x0076, 0x0077, 0x0078, 0x0079, 0x007A, 0x007B, 0x007C, 0x007D,
    0x007E, 0x2302, 0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7, 0x00EA, 0x00EB, 0x00E8, 0x00EF,
    0x00EE, 0x00EC, 0x00C4, 0x00C5, 0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9, 0x00FF, 0x00D6,
    0x00DC, 0x00A2, 0x00A3, 0x00A5, 0x20A7, 0x0192, 0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1, 0x00AA, 0x00BA,
    0x00BF, 0x2310, 0x00AC, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB, 0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561,
    0x2562, 0x2556, 0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510, 0x2514, 0x2534, 0x252C, 0x251C,
    0x2500, 0x253C, 0x255E, 0x255F, 0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567, 0x2568, 0x2564,
    0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B, 0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
    0x03B1, 0x00DF, 0x0393, 0x03C0, 0x03A3, 0x03C3, 0x00B5, 0x03C4, 0x03A6, 0x0398, 0x03A9, 0x03B4, 0x221E, 0x03C6,
    0x03B5, 0x2229, 0x2261, 0x00B1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00F7, 0x2248, 0x00B0, 0x2219, 0x00B7, 0x221A,
    0x207F, 0x00B2, 0x25A0, 0x00A0};

// Letters with no slot: closest form (typographic punctuation, ligatures, thin spaces)
const std::pair<uint32_t, const char *> kFallback[] = {
    {0x0152, "OE"}, {0x0153, "oe"}, {0x0178, "Y"}, {0x2019, "'"}, {0x2018, "'"}, {0x201C, "\""},
    {0x201D, "\""}, {0x2026, "..."}, {0x2013, "-"}, {0x2014, "-"}, {0x202F, " "}, {0x2009, " "},
    {0x00A0, " "}, {0x00C1, "A"}, {0x00CD, "I"}, {0x00D3, "O"}, {0x00DA, "U"}, {0x00C0, "A"},
    {0x00C2, "A"}, {0x00C8, "E"}, {0x00CA, "E"}, {0x00CB, "E"}, {0x00CE, "I"}, {0x00CF, "I"},
    {0x00D4, "O"}, {0x00D9, "U"}, {0x00DB, "U"}};

struct Tables {
    uint32_t unicode[256];
    uint8_t up[256], down[256];
    std::unordered_map<uint32_t, uint8_t> reverse;
    std::vector<ExtraGlyph> extra;
};
Tables g_t;

uint32_t unicode_upper(uint32_t u) {
    if (u >= 'a' && u <= 'z')
        return u - 32;
    if (u >= 0xE0 && u <= 0xFE && u != 0xF7)
        return u - 0x20;
    if (u == 0xFF)
        return 0x178;
    if (u == 0x153)
        return 0x152;
    return u;
}

void build_tables() {
    for (int i = 0; i < 256; ++i)
        g_t.unicode[i] = i < 0x20 ? (uint32_t)i : kCp437[i];
    for (auto &g : g_t.extra)
        g_t.unicode[g.slot] = g.code;
    g_t.reverse.clear();
    for (int i = 255; i >= 0x20; --i)
        g_t.reverse[g_t.unicode[i]] = (uint8_t)i;
    for (auto &g : g_t.extra) // a language slot wins over the original CP437 symbol
        g_t.reverse[g.code] = g.slot;
    for (int i = 0; i < 256; ++i)
        g_t.up[i] = g_t.down[i] = (uint8_t)i;
    for (int i = 0x20; i < 256; ++i) {
        uint32_t u = g_t.unicode[i], U = unicode_upper(u);
        if (U == u)
            continue;
        auto it = g_t.reverse.find(U);
        if (it == g_t.reverse.end())
            continue;
        g_t.up[i] = it->second;
        g_t.down[it->second] = (uint8_t)i;
    }
}

uint32_t decode_utf8(const std::string &s, size_t &i) {
    unsigned char b = s[i];
    uint32_t c;
    int n;
    if (b < 0x80) { c = b; n = 1; }
    else if ((b >> 5) == 6) { c = b & 0x1F; n = 2; }
    else if ((b >> 4) == 14) { c = b & 0x0F; n = 3; }
    else { c = b & 0x07; n = 4; }
    if (i + n > s.size()) {
        i = s.size();
        return 0xFFFD;
    }
    for (int k = 1; k < n; ++k)
        c = (c << 6) | (s[i + k] & 0x3F);
    i += n;
    return c;
}

struct Init {
    Init() { build_tables(); }
} g_init;

} // namespace

bool load(const std::string &path, std::string &err) {
    g_t.extra.clear();
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        build_tables();
        err = "pas de cases ajoutées (" + path + ")";
        return false;
    }
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty() || line[0] == '#')
            continue;
        // slot <TAB> character <TAB> accent|ligature <TAB> letter1 <TAB> letter2
        std::vector<std::string> c;
        for (size_t a = 0;;) {
            size_t t = line.find('\t', a);
            c.push_back(line.substr(a, t == std::string::npos ? std::string::npos : t - a));
            if (t == std::string::npos)
                break;
            a = t + 1;
        }
        if (c.size() < 5)
            continue;
        ExtraGlyph g;
        g.slot = (uint8_t)std::stoul(c[0], nullptr, 16);
        size_t i = 0;
        g.code = decode_utf8(c[1], i);
        g.recipe = c[2] == "ligature" ? ExtraGlyph::Recipe::Ligature : ExtraGlyph::Recipe::Accent;
        i = 0;
        uint32_t a = decode_utf8(c[3], i);
        i = 0;
        uint32_t b = decode_utf8(c[4], i);
        g.base = a < 0x80 ? (uint8_t)a : 0;
        g.second = 0;
        // the second (accented) letter exists in CP437: look up its slot
        for (int k = 0x80; k < 256; ++k)
            if (kCp437[k] == b)
                g.second = (uint8_t)k;
        if (b < 0x80)
            g.second = (uint8_t)b;
        if (g.base && g.second)
            g_t.extra.push_back(g);
    }
    build_tables();
    return true;
}

const std::vector<ExtraGlyph> &extra_glyphs() { return g_t.extra; }

uint32_t to_unicode(uint8_t c) { return g_t.unicode[c]; }

uint8_t from_unicode(uint32_t code) {
    auto it = g_t.reverse.find(code);
    return it == g_t.reverse.end() ? 0 : it->second;
}

void put_utf8(std::string &o, uint32_t c) {
    if (c < 0x80) {
        o.push_back((char)c);
    } else if (c < 0x800) {
        o.push_back((char)(0xC0 | (c >> 6)));
        o.push_back((char)(0x80 | (c & 0x3F)));
    } else if (c < 0x10000) {
        o.push_back((char)(0xE0 | (c >> 12)));
        o.push_back((char)(0x80 | ((c >> 6) & 0x3F)));
        o.push_back((char)(0x80 | (c & 0x3F)));
    } else {
        o.push_back((char)(0xF0 | (c >> 18)));
        o.push_back((char)(0x80 | ((c >> 12) & 0x3F)));
        o.push_back((char)(0x80 | ((c >> 6) & 0x3F)));
        o.push_back((char)(0x80 | (c & 0x3F)));
    }
}

std::string to_utf8(const std::string &s) {
    std::string o;
    o.reserve(s.size() + 8);
    for (unsigned char ch : s)
        put_utf8(o, g_t.unicode[ch]);
    return o;
}

std::string from_utf8(const std::string &s) {
    std::string o;
    o.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        uint32_t c = decode_utf8(s, i);
        if (c < 0x80) {
            o.push_back((char)c);
            continue;
        }
        if (uint8_t b = from_unicode(c)) {
            o.push_back((char)b);
            continue;
        }
        const char *fb = "?";
        for (auto &[u, r] : kFallback)
            if (u == c)
                fb = r;
        o += fb;
    }
    return o;
}

uint8_t upper(uint8_t c) { return g_t.up[c]; }
uint8_t lower(uint8_t c) { return g_t.down[c]; }
bool is_upper(uint8_t c) { return g_t.down[c] != c; }
bool is_lower(uint8_t c) { return g_t.up[c] != c; }
bool is_letter(uint8_t c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 0x80; }

std::string lower(const std::string &s) {
    std::string r = s;
    for (auto &c : r)
        c = (char)lower((uint8_t)c);
    return r;
}

bool starts_with_vowel(const std::string &s) {
    if (s.empty())
        return false;
    uint32_t u = g_t.unicode[lower((uint8_t)s[0])];
    // base letter without accent ("é" -> "e"), for common latin letters
    static const std::pair<uint32_t, char> base[] = {
        {0xE0, 'a'}, {0xE1, 'a'}, {0xE2, 'a'}, {0xE4, 'a'}, {0xE5, 'a'}, {0xE6, 'a'}, {0xE8, 'e'}, {0xE9, 'e'},
        {0xEA, 'e'}, {0xEB, 'e'}, {0xEC, 'i'}, {0xED, 'i'}, {0xEE, 'i'}, {0xEF, 'i'}, {0xF2, 'o'}, {0xF3, 'o'},
        {0xF4, 'o'}, {0xF6, 'o'}, {0xF9, 'u'}, {0xFA, 'u'}, {0xFB, 'u'}, {0xFC, 'u'}, {0xFF, 'y'}, {0x153, 'o'}};
    char c = u < 0x80 ? (char)u : 0;
    for (auto &[k, v] : base)
        if (k == u)
            c = v;
    return c && strchr("aeiouyh", c) != nullptr;
}

} // namespace trad::charset
