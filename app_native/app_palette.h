// The app's colours, all in one place: Heavenfall's existing wine, bronze and gold palette (keeping all pal:: symbols
// upstream 1.2+ expects, without switching the UI to upstream's violet theme). The settings menu on PC keeps its own
// purple-and-gold overrides via heavenfall_palette.h (hf_palette::pc_or), while Android and all other overlays use
// these exact wine/bronze/gold values. What only says something stays as it was everywhere: on / online green, a
// warning's coral, an unread mark's red, the game's elements, rarities and sharpness, a chat channel's or a name's
// colour, and a player's own button pictures. The menu's Gold and Blue themes keep their colours.
#pragma once
#include "imgui.h"

namespace pal {
// c with its alpha set to a (0..255): pal::alpha(pal::PANEL, 230)
constexpr ImU32 alpha(ImU32 c, int a) { return (c & ~IM_COL32_A_MASK) | ((ImU32)a << IM_COL32_A_SHIFT); }
// its parts, for SDL's own drawing: SDL_SetRenderDrawColor(r, pal::red(c), pal::green(c), pal::blue(c), 255)
constexpr unsigned char red(ImU32 c) { return (unsigned char)((c >> IM_COL32_R_SHIFT) & 0xff); }
constexpr unsigned char green(ImU32 c) { return (unsigned char)((c >> IM_COL32_G_SHIFT) & 0xff); }
constexpr unsigned char blue(ImU32 c) { return (unsigned char)((c >> IM_COL32_B_SHIFT) & 0xff); }

// ---- base wine / bronze / gold
constexpr ImU32 ABYSS = IM_COL32(28, 12, 12, 255);      // deep wine
constexpr ImU32 SEA = IM_COL32(74, 34, 31, 255);        // mid wine
constexpr ImU32 TIDE = IM_COL32(108, 46, 46, 255);      // wine header band (PC launcher HEADER)
constexpr ImU32 GOLD = IM_COL32(222, 186, 96, 255);     // rules, rims' inner rings, titles, studs

// ---- windows: the menu, its pop-ups and notices, the counters, the town's, the keyboard's, the PC's screens
constexpr ImU32 PANEL = IM_COL32(50, 25, 24, 255);      // wine-dark window panel
constexpr ImU32 BAND = IM_COL32(74, 34, 31, 255);       // header band; the keyboard's main keys
constexpr ImU32 POPUP = IM_COL32(56, 28, 27, 255);      // pop-up over a window
constexpr ImU32 HELP = IM_COL32(62, 42, 30, 255);       // a row's help, opened under it
constexpr ImU32 DIVIDER = IM_COL32(96, 88, 88, 255);    // lines between a list's rows
constexpr ImU32 RULE_OUT = IM_COL32(176, 34, 30, 255);  // window frame outer rule (red)
constexpr ImU32 RULE_IN = IM_COL32(80, 142, 54, 255);   // window frame inner rule (moss green)

// ---- plates: the touch controls, the menu's buttons, the editor's tags
constexpr ImU32 PLATE = IM_COL32(28, 20, 15, 255);      // a control's face (DEEP)
constexpr ImU32 PLATE_LIT = IM_COL32(92, 62, 22, 255);  // held, pressed
constexpr ImU32 RIM = IM_COL32(112, 76, 34, 255);       // bronze rim
constexpr ImU32 FACE = IM_COL32(60, 43, 28, 255);       // menu pad's keys, d-pad arms
constexpr ImU32 FACE_LIT = IM_COL32(128, 88, 32, 255);  // pressed; both of a diagonal's
constexpr ImU32 WELL = IM_COL32(18, 12, 10, 255);       // dark well: text field, letter disc, switch off
constexpr ImU32 BUTTON = IM_COL32(96, 58, 34, 255);     // big button on a window (BRONZE)
constexpr ImU32 BUTTON_LIT = IM_COL32(150, 98, 46, 255);  // hovered/primary button (BRONZE_LIT)

// ---- the picked row, as the game's cursor: ochre to gold, a gold glow round it
constexpr ImU32 BAR_HI = IM_COL32(206, 158, 42, 255);
constexpr ImU32 BAR_MID = IM_COL32(150, 104, 30, 255);
constexpr ImU32 BAR_LO = IM_COL32(122, 82, 22, 255);
constexpr ImU32 GLOW = IM_COL32(255, 214, 92, 255);     // picked edge and mark, held control ring
constexpr ImU32 FOAM = IM_COL32(255, 236, 170, 255);    // pressed row wash (faint), lit tile edge
constexpr ImU32 SWITCH_ON = IM_COL32(58, 112, 40, 255); // switch slot when on
constexpr ImU32 KNOB_OFF = IM_COL32(128, 108, 92, 255); // switch stud when off

// ---- letters (cream)
constexpr ImU32 INK = IM_COL32(244, 232, 200, 255);     // main text (cream)
constexpr ImU32 INK_LIT = IM_COL32(255, 248, 225, 255); // on the picked row
constexpr ImU32 INK_DIM = IM_COL32(204, 186, 160, 255); // second line, value, note
constexpr ImU32 INK_FAINT = IM_COL32(150, 132, 108, 255);
constexpr ImU32 INK_OFF = IM_COL32(132, 112, 106, 255); // greyed: does nothing now
constexpr ImU32 SILHOUETTE = IM_COL32(96, 84, 72, 255); // weapon tree's "?" icons

// ---- what says something
constexpr ImU32 WARN = IM_COL32(255, 96, 72, 255);      // warning, error
constexpr ImU32 WARN_SOFT = IM_COL32(255, 150, 120, 255);
constexpr ImU32 GOOD = IM_COL32(132, 204, 96, 255);     // fine (FPS counter)
constexpr ImU32 BAD = IM_COL32(236, 84, 64, 255);       // not fine
constexpr ImU32 ONLINE = IM_COL32(132, 206, 98, 255);   // online, in a room, done
constexpr ImU32 BADGE = IM_COL32(176, 34, 30, 255);     // unread count disc
}  // namespace pal
