// See ft_fonts.h.
#include "ft_fonts.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#include FT_SYNTHESIS_H

#include <sys/stat.h>

#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <iterator>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>

namespace j2me {
bool hostFontMetrics(const std::string& face, int px, int style, int& height, int& ascent);
bool hostGlyph(const std::string& face, int px, int style, char16_t c, int height, int& advance, int& width,
               std::vector<std::uint8_t>& mask);
}

namespace j2mehost::fonts {
namespace {

constexpr int kBold = 1, kItalic = 2;  // javax.microedition.lcdui.Font STYLE_BOLD, STYLE_ITALIC

std::mutex g_lock;
FT_Library g_ft = nullptr;
bool g_ftFailed = false;
std::vector<std::string> g_dirs;
std::map<std::string, FT_Face> g_faces;     // by path ("" = could not open)
std::map<std::string, std::string> g_paths; // "face|bold" -> path

bool isFile(const std::string& path) {
    struct stat st;
    return !path.empty() && stat(path.c_str(), &st) == 0 && !(st.st_mode & S_IFDIR);
}

#if !defined(__vita__) && !defined(__APPLE__)
// fontconfig's best match for a family, through its command-line tool (no link-time dependency).
std::string fcMatch(const std::string& face, bool bold) {
    std::string pattern;
    for (char c : face) if (std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '-') pattern += c;
    const std::string cmd = "fc-match -f '%{file}' '" + pattern + (bold ? ":bold" : "") + "' 2>/dev/null";
    std::string out;
    if (FILE* p = popen(cmd.c_str(), "r")) {
        char buf[512];
        while (std::fgets(buf, sizeof buf, p)) out += buf;
        pclose(p);
    }
    return isFile(out) ? out : "";
}
#endif

// The file for a face, or "" (bold: the bold file, "" when only the regular one exists).
std::string findPath(const std::string& face, bool bold) {
    const std::string key = face + (bold ? "|b" : "|r");
    auto it = g_paths.find(key);
    if (it != g_paths.end()) return it->second;
    std::string found;
    if (const char* env = std::getenv(bold ? "J2ME_FONT_BOLD" : "J2ME_FONT")) if (isFile(env)) found = env;
    for (const auto& d : g_dirs) {
        if (!found.empty()) break;
        for (const char* name : bold ? std::initializer_list<const char*>{"font-bold.ttf", "font-bold.otf"}
                                     : std::initializer_list<const char*>{"font.ttf", "font.otf"})
            if (isFile(d + "/" + name)) { found = d + "/" + name; break; }
    }
#if defined(__APPLE__)
    const char* const roots[] = {"/System/Library/Fonts/Supplemental/", "/System/Library/Fonts/", "/Library/Fonts/"};
    for (const std::string& name : {face, std::string("Tahoma"), std::string("Arial"), std::string("Verdana")}) {
        for (const char* root : roots) {
            if (!found.empty()) break;
            const std::string base = std::string(root) + name;
            if (bold) {
                if (isFile(base + " Bold.ttf")) found = base + " Bold.ttf";
            } else if (isFile(base + ".ttf")) {
                found = base + ".ttf";
            }
        }
        if (!found.empty()) break;
    }
#elif !defined(__vita__)
    if (found.empty()) {
        found = fcMatch(face, bold);
        // fontconfig answers every query with something; a bold query that falls back to the regular
        // file is "no bold" (emboldened instead).
        if (bold && !found.empty() && found == fcMatch(face, false)) found.clear();
    }
    const char* const regular[] = {
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf", "/usr/share/fonts/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/liberation-sans/LiberationSans-Regular.ttf",
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf", "/usr/share/fonts/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/truetype/freefont/FreeSans.ttf"};
    const char* const boldFiles[] = {
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans-Bold.ttf", "/usr/share/fonts/dejavu/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
        "/usr/share/fonts/liberation-sans/LiberationSans-Bold.ttf",
        "/usr/share/fonts/truetype/noto/NotoSans-Bold.ttf", "/usr/share/fonts/noto/NotoSans-Bold.ttf",
        "/usr/share/fonts/truetype/freefont/FreeSansBold.ttf"};
    if (found.empty() && !bold) for (const char* p : regular) if (isFile(p)) { found = p; break; }
    if (found.empty() && bold) {
        // only the bold of the regular face found above, never a different family's
        const std::string reg = findPath(face, false);
        for (std::size_t i = 0; i < std::size(regular); ++i) if (reg == regular[i] && isFile(boldFiles[i])) found = boldFiles[i];
    }
#endif
    g_paths[key] = found;
    return found;
}

FT_Face openFace(const std::string& path) {
    if (path.empty()) return nullptr;
    auto it = g_faces.find(path);
    if (it != g_faces.end()) return it->second;
    FT_Face face = nullptr;
    if (!g_ft && !g_ftFailed) g_ftFailed = FT_Init_FreeType(&g_ft) != 0;
    if (g_ft && FT_New_Face(g_ft, path.c_str(), 0, &face) != 0) face = nullptr;
    if (face) FT_Select_Charmap(face, FT_ENCODING_UNICODE);
    g_faces[path] = face;
    return face;
}

// The face to draw a style with, and what must be synthesized.
struct Pick {
    FT_Face face = nullptr;
    bool embolden = false, slant = false;
};
Pick pick(const std::string& name, int style) {
    Pick p;
    if (style & kBold) p.face = openFace(findPath(name, true));
    if (!p.face) {
        p.face = openFace(findPath(name, false));
        p.embolden = (style & kBold) != 0;
    }
    p.slant = (style & kItalic) != 0;
    return p;
}

void metrics(FT_Face face, int& height, int& ascent) {
    const FT_Size_Metrics& m = face->size->metrics;
    ascent = static_cast<int>((m.ascender + 63) >> 6);
    const int descent = static_cast<int>((-m.descender + 63) >> 6);
    height = ascent + descent;
}

// Loads one character (rendered: mono or antialiased) with the synthesized style.
bool load(const Pick& p, FT_ULong c, bool mono) {
    const FT_Int32 flags = mono ? (FT_LOAD_TARGET_MONO | FT_LOAD_MONOCHROME) : FT_LOAD_TARGET_LIGHT;
    if (FT_Load_Char(p.face, c, flags) != 0) return false;
    FT_GlyphSlot slot = p.face->glyph;
    if (slot->format == FT_GLYPH_FORMAT_OUTLINE) {
        if (p.slant) FT_GlyphSlot_Oblique(slot);
        if (p.embolden) FT_GlyphSlot_Embolden(slot);
    }
    return FT_Render_Glyph(slot, mono ? FT_RENDER_MODE_MONO : FT_RENDER_MODE_NORMAL) == 0;
}

std::u32string decode(const std::string& s) {
    std::u32string out;
    for (std::size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        char32_t cp;
        int n;
        if (c < 0x80) { cp = c; n = 1; }
        else if ((c >> 5) == 6) { cp = c & 0x1f; n = 2; }
        else if ((c >> 4) == 14) { cp = c & 0x0f; n = 3; }
        else if ((c >> 3) == 30) { cp = c & 0x07; n = 4; }
        else { ++i; continue; }
        if (i + n > s.size()) break;
        for (int k = 1; k < n; ++k) cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3f);
        out.push_back(cp);
        i += n;
    }
    return out;
}

} // namespace

void addSearchDir(const std::string& dir) {
    std::lock_guard<std::mutex> l(g_lock);
    if (!dir.empty() && std::find(g_dirs.begin(), g_dirs.end(), dir) == g_dirs.end()) g_dirs.push_back(dir);
    g_paths.clear();
}

std::string describe() {
    std::lock_guard<std::mutex> l(g_lock);
    const std::string r = findPath("Tahoma", false), b = findPath("Tahoma", true);
    if (r.empty()) return "fonts: none found (text is blank; set J2ME_FONT or put a font.ttf beside the game)";
    return "fonts: " + r + (b.empty() ? " (bold synthesized)" : ", " + b);
}

bool renderText(const std::string& utf8, int px, std::vector<std::uint8_t>& alpha, int& w, int& h) {
    std::lock_guard<std::mutex> l(g_lock);
    Pick p = pick("Tahoma", 0);
    if (!p.face || px <= 0) return false;
    FT_Set_Pixel_Sizes(p.face, 0, static_cast<FT_UInt>(px));
    int ascent = 0;
    metrics(p.face, h, ascent);
    const std::u32string text = decode(utf8);
    w = 0;
    for (char32_t c : text) if (load(p, c, false)) w += static_cast<int>((p.face->glyph->advance.x + 32) >> 6);
    w = std::max(w, 1);
    alpha.assign(static_cast<std::size_t>(w) * h, 0);
    int x = 0;
    for (char32_t c : text) {
        if (!load(p, c, false)) continue;
        const FT_GlyphSlot g = p.face->glyph;
        const FT_Bitmap& bm = g->bitmap;
        for (int row = 0; row < static_cast<int>(bm.rows); ++row) {
            const int y = ascent - g->bitmap_top + row;
            if (y < 0 || y >= h) continue;
            for (int col = 0; col < static_cast<int>(bm.width); ++col) {
                const int xx = x + g->bitmap_left + col;
                if (xx < 0 || xx >= w) continue;
                std::uint8_t& dst = alpha[static_cast<std::size_t>(y) * w + xx];
                dst = std::max(dst, bm.buffer[row * bm.pitch + col]);
            }
        }
        x += static_cast<int>((g->advance.x + 32) >> 6);
    }
    return true;
}

} // namespace j2mehost::fonts

namespace j2me {
using namespace j2mehost::fonts;

bool hostFontMetrics(const std::string& face, int px, int style, int& height, int& ascent) {
    std::lock_guard<std::mutex> l(g_lock);
    Pick p = pick(face, style);
    if (!p.face || px <= 0) return false;
    FT_Set_Pixel_Sizes(p.face, 0, static_cast<FT_UInt>(px));
    metrics(p.face, height, ascent);
    return true;
}

bool hostGlyph(const std::string& face, int px, int style, char16_t c, int height, int& advance, int& width,
               std::vector<std::uint8_t>& mask) {
    std::lock_guard<std::mutex> l(g_lock);
    Pick p = pick(face, style);
    if (!p.face || px <= 0 || height <= 0) return false;
    FT_Set_Pixel_Sizes(p.face, 0, static_cast<FT_UInt>(px));
    int h = 0, ascent = 0;
    metrics(p.face, h, ascent);
    if (!load(p, c, true)) return false;
    const FT_GlyphSlot g = p.face->glyph;
    const FT_Bitmap& bm = g->bitmap;
    advance = static_cast<int>((g->advance.x + 32) >> 6);
    // italic and synthesized bold overhang the advance; keep the cells they touch (like the GDI path)
    width = std::max(advance, g->bitmap_left + static_cast<int>(bm.width));
    width = std::clamp(width, 0, advance + height / 2 + 1);
    mask.assign(static_cast<std::size_t>(width) * height, 0);
    for (int row = 0; row < static_cast<int>(bm.rows); ++row) {
        const int y = ascent - g->bitmap_top + row;
        if (y < 0 || y >= height) continue;
        const unsigned char* line = bm.buffer + row * bm.pitch;
        for (int col = 0; col < static_cast<int>(bm.width); ++col) {
            const int x = g->bitmap_left + col;
            if (x < 0 || x >= width) continue;
            const bool ink = bm.pixel_mode == FT_PIXEL_MODE_MONO ? (line[col >> 3] >> (7 - (col & 7))) & 1 : line[col] > 127;
            if (ink) mask[static_cast<std::size_t>(y) * width + x] = 1;
        }
    }
    return true;
}

} // namespace j2me
