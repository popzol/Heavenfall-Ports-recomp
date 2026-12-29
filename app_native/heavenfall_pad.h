// What Heavenfall's mod needs of the pad each time the app sends it to the game, the same on Android and on the PC (B907: the
// PC program had none of it, so its right stick turned the camera with the Radial Menu open). Called after SetHostTriggers.
#pragma once

#include "hooks.h"
#include "mh4n/host.h"
#include "yield_table.h"

// B187: with the game's Circle Pad Pro option off and Heavenfall on, the game starts its extra pad for the C-stick
// (yield_table.h); ZL stays the port's own (its target button) while the hunter is played and reaches the game in its menus
// (Heavenfall's Layered Gear's owned plate), ZR reaches the game (Heavenfall's wheel).
inline void hf_pad_to_game(mh4n::InputState& in, bool game_menu) {
    in.zl = Port::Yield::TriggerToGame(Port::Yield::Trigger::ZL, in.zl, Port::Hooks::ExtraPadForced(), game_menu);
    in.zr = Port::Yield::TriggerToGame(Port::Yield::Trigger::ZR, in.zr, Port::Hooks::ExtraPadForced(), game_menu);
}
