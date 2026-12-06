// Armored Core For Answer - System menu additions. See acfa_menu_patch.cpp.

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// Makes sure the game's cache folder holds a copy of the System menu bundle
// (bind\us\lang\us\menu\systemsetting.000/.001/.002) with a QUIT TO DESKTOP
// button added below QUIT GAME. The game looks in its cache before the game
// folder, so the game folder is only read.
//
// <game_root> is the extracted game; <title_cache> is the host folder mounted
// as cache:. Does nothing if the patched copy is already there. Returns false
// (and leaves the cache without a System menu bundle, so the game uses its
// own) if the bundle is missing or is not laid out as expected.
bool AcfaInstallSystemMenuPatch(const std::filesystem::path& game_root,
                               const std::filesystem::path& title_cache);

// The game's own text font (bind\us\app.000/.001, font\acfa_e1 ...): a 256x256 glyph atlas (alpha) and the glyph table. Loaded from the
// game folder given to AcfaInstallSystemMenuPatch; nothing of it is kept in the source tree.
struct AcfaFontGlyph {
  uint32_t cp = 0;
  float u0 = 0, v0 = 0, u1 = 0, v1 = 0;  // atlas coordinates (0..1)
  int bearing = 0, width = 0, advance = 0;  // pixels
};
struct AcfaFontData {
  int w = 0, h = 0, cell = 0;       // atlas size, glyph cell height in pixels
  std::vector<uint8_t> alpha;       // w * h
  std::vector<AcfaFontGlyph> glyphs;
};
// The game folder, for the font (also set by AcfaInstallSystemMenuPatch).
void AcfaSetGameRoot(const std::filesystem::path& game_root);
// name: "acfa_e1" ... "acfa_e7". False if the game folder is not known or the files are not laid out as expected.
bool AcfaLoadGameFont(const std::string& name, AcfaFontData& out);
