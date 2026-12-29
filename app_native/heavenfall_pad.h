// What Heavenfall's mod needs of the pad each time the app sends it to the game, the same on Android and on the PC (B907: the
// PC program had none of it, so its right stick turned the camera with the Radial Menu open). Called after SetHostTriggers.
#pragma once

#include "heavenfall_modset.h"
#include "hooks.h"
#include "mh4n/host.h"
#include "yield_table.h"

// B187: with the game's Circle Pad Pro option off and Heavenfall on, the game starts its extra pad for the C-stick
// (yield_table.h); ZL stays the port's own (its target button) while the hunter is played and reaches the game in its menus
// (Heavenfall's Layered Gear's owned plate), ZR reaches the game (Heavenfall's wheel). The stick reaches the game from the
// next frame while a menu is open (Edit Slots) or while L is held with Heavenfall's Radial Menu enabled for the
// character in play (the Camera choice Port's)
inline void hf_pad_to_game(mh4n::InputState& in) {
    const bool game_menu = Port::Hooks::CurrentGameState().menu == 1;
    in.zl = Port::Yield::TriggerToGame(Port::Yield::Trigger::ZL, in.zl, Port::Hooks::ExtraPadForced(), game_menu);
    in.zr = Port::Yield::TriggerToGame(Port::Yield::Trigger::ZR, in.zr, Port::Hooks::ExtraPadForced(), game_menu);
    Port::Yield::SetStickToGame(Port::Yield::StickToGameNow(game_menu, (in.buttons & mh4n::kPadL) != 0, hfms::live_wheel_enabled()));
}
