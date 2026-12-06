// Heavenfall (B434): the game's letters from a pack made on the game's update.
//
// The update (1.1) changed one texture of the whole game: the text font's page (glyphs moved, one added). Heavenfall
// ships the base game's page, so a pack that has only the update's picture of it gives the mod's letters no HD
// picture. The set's mod carries a map (hd_font.json at its root, written by Heavenfall's set build: numbers only):
// the page's size, the names of both pages in both namings and, for each glyph with ink, its cell in the update's page
// and in the mod's. Where a pack has the update's picture and none for the mod's page, the loader gives the mod's page
// the update's file with the map applied after decoding (ApplyHdRecut): a transparent picture of the file's size with
// each glyph's cell copied from its cell in the update's, scaled as the file is. Nothing is written to the player's
// folder; a pack with its own picture of the mod's page keeps it.
//
//   MH4N_HD_RECUT=<file>   the map (the app: <mod>/hd_font.json when the set has it)
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "mh4n/types.h"

namespace mh4n::gpu::native::hf {

struct HdRecut {
    struct Rect {
        u32 from_x = 0, from_y = 0, to_x = 0, to_y = 0, width = 0, height = 0;  // texels of the page, rows from the top
    };
    u32 width = 0, height = 0;           // the page's own size, in texels
    u64 source[2] = {}, target[2] = {};  // the update's page's names and the mod's (old hash, new hash)
    std::vector<Rect> rects;
};

// The map in `text` (hd_font.json: "format" heavenfall.hd_font, "version" 1); nullopt and the reason in `error` when it is
// not one, or a rectangle is outside the page.
std::optional<HdRecut> ParseHdRecut(const std::string& text, std::string& error);
// The map MH4N_HD_RECUT names, read once (nullopt without one; a file that is not one is logged)
std::optional<HdRecut> ReadHdRecut();

// `rgba` (upright RGBA8, `width` x `height`: a picture of the update's page at any scale) becomes the mod's page's picture.
void ApplyHdRecut(const HdRecut& recut, std::vector<u8>& rgba, u32 width, u32 height);

}  // namespace mh4n::gpu::native::hf
