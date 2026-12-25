// Armored Core For Answer - System menu additions. See acfa_menu_patch.cpp.

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// A file of the game folder that is to be read from somewhere else.
struct AcfaFileRedirect {
  std::string guest_path;           // "game:\\bind\\lang\\us\\menu.bnd"
  std::filesystem::path host_file;  // the copy to read instead
};

// Makes, in the cache folder, copies of the game's archives with the port's
// menu additions:
//   bind\scene.bnd                  the System menu's script gets VIDEO OPTIONS
//   bind\lang\<language>\menu.bnd   the System menu gets the rows VIDEO OPTIONS
//                                   and QUIT TO DESKTOP (QUIT GAME becomes QUIT
//                                   TO TITLE) and the VIDEO OPTIONS dialog; the
//                                   rows of ONLINE's two lists of rooms get a
//                                   place for the host's ping (acfa_online.cpp)
// Returns which game files to read from those copies; the caller swaps them
// in. The game folder on disk is only read. An archive that is not laid out as
// expected is left out (and logged), and the game then shows its own menu.
// *video_options_out tells whether VIDEO OPTIONS made it in.
//
// <game_root> is the extracted game; <title_cache> is the host folder mounted
// as cache:. Menu archives made by an earlier launch are reused.
std::vector<AcfaFileRedirect> AcfaInstallSystemMenuPatch(const std::filesystem::path& game_root,
                                                         const std::filesystem::path& title_cache,
                                                         bool* video_options_out);

// The game's own text font (bind\boot.bnd, Font\e1 ...): its glyph pages stacked into one picture (alpha) and the glyph table. Loaded
// from the game folder given to AcfaInstallSystemMenuPatch; nothing of it is kept in the source tree.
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
// name: "e1" ... "e9". False if the game folder is not known or the files are not laid out as expected.
bool AcfaLoadGameFont(const std::string& name, AcfaFontData& out);
