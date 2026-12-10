// Heavenfall: the mod's own HD pictures in the player's texture packs, written by the app itself, so that a Beta the
// program (or the Android app) mounted by itself has them as the PC installer gives them (Heavenfall's
// core/install/hd_textures.py adapt_pack; its docs/install/hd_textures.md, "After the program updates the mod").
//
// A texture the mod makes (the item wheel, the damage numbers, the weapon tree's marks, the item marks, the D-pad hint)
// has no picture in any pack: an HD pack names each picture after a hash of the game's texture. The set's mod carries
// romfs/heavenfall_hd.json (Heavenfall's hd_textures.write_app_file, made with the sets): for each texture of the mod's
// own that has a ready-made picture, its size, pixel format and names in both namings, the picture (a PNG, base64)
// and, for one drawn beside a game texture, that texture's width and names (each language's own); and `keep`, the
// names of the copies only the installer makes (the letters re-cut, a game texture the mod draws into repainted).
//
// Refresh, at each start before the renderer reads the packs (the packs' folder: MH4N_TEXTURE_PACKS), gives each pack
// (the folder itself when it holds tex1_ files or a pack.json, else each folder in it: the renderer's rule,
// gpu/native/hd_textures.cpp) its heavenfall_hd/ folder, as the installer does:
//  * a pack with no picture of its own (a tex1_<w>x<h>_<hash>_<format>.png, our folder left out) gets none, and loses
//    ours;
//  * each texture whose picture the pack does not have itself gets ours, named in the pack's naming (pack.json
//    use_new_hash), stored the way up the pack stores its own (flip_png_files), as big as the pack draws (the middle
//    ratio of its first 64 pictures); one drawn beside a game texture only when the pack has that texture's picture,
//    and at its scale (a language whose HUD atlas the pack lacks keeps the 1x glyph beside its 1x HUD);
//  * a copy newer than the map (and than the pack's picture it was scaled by) is kept: the map is new after each update;
//  * our other names (tex1_*.png and *.tmp) not in `keep` are removed, and the folder once empty. The pack's own files
//    are never written.
// What cannot be read or written is noted and left out: nothing here stops the game. The resize is the installer's,
// byte for byte (hd_textures.resize).
#pragma once

#include <string>
#include <vector>

namespace hfhd {

inline constexpr const char* kMapFile = "romfs/heavenfall_hd.json";  // in the mod's folder
inline constexpr const char* kFolder = "heavenfall_hd";               // ours, inside each pack

struct Outcome {
    bool map = false;  // the mod has a map this program reads
    int packs = 0, written = 0, kept = 0, removed = 0, left_out = 0;
    std::vector<std::string> notes;  // what was left out, and why
    std::string Line() const;        // the log's line
};

// The packs under `root` given the pictures `mod_dir`'s map lists. Without a map or a packs' folder nothing is done.
Outcome Refresh(const std::string& mod_dir, const std::string& root);

// (the tests') The installer's resize of an RGBA picture: shrunk by averaging areas, enlarged smoothly, colours
// weighted by alpha
std::vector<unsigned char> Resize(const std::vector<unsigned char>& rgba, int width, int height, int new_width,
                                  int new_height);

}  // namespace hfhd
