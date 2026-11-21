// Fonts for the SDL host through FreeType: the MIDP fonts (runtime/midp.h's hostFontMetrics and
// hostGlyph: monochrome, hinted, like the phones' bitmap fonts and the Windows host's
// non-antialiased GDI text) and the host's own overlay text (antialiased).
//
// The face the game asks for (fontConfigure, "Tahoma" by default) is looked up in this order:
//   1. $J2ME_FONT (a .ttf/.otf path; $J2ME_FONT_BOLD for bold)
//   2. font.ttf / font-bold.ttf in the directories given to addSearchDir (the game's folder, the
//      user folder; on the PS Vita app0:, where the VPK bundles one)
//   3. the system: on macOS /System/Library/Fonts and /Library/Fonts by name (Tahoma ships with
//      macOS), on Linux fontconfig (fc-match), then common DejaVu / Liberation / Noto paths
// A missing bold face is emboldened, italic is slanted.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace j2mehost::fonts {

void addSearchDir(const std::string& dir);
// Antialiased text for the host's overlay: an alpha mask (w x h, rows from the top). False when no
// font could be loaded.
bool renderText(const std::string& utf8, int px, std::vector<std::uint8_t>& alpha, int& w, int& h);
// What was loaded, for the log.
std::string describe();

} // namespace j2mehost::fonts
