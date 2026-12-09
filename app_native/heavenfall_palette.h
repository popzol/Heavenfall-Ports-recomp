// The settings' Heavenfall look on the PC: dark purple with gold, after the Heavenfall installer's own theme (VIOLET, VIOLET_DARK,
// GOLD, TEXT and MUTED are its colours). Every colour of it is here; settings_panel.cpp picks them with pc_or(), so the Android app
// (which defines __ANDROID__) keeps the colours it always had. Buttons are not in this list: their colours are left as they were.
#pragma once

#include "imgui.h"

namespace hf_palette {

#ifdef __ANDROID__
constexpr bool kPurple = false;  // (Android: the settings keep their wine and bronze)
#else
constexpr bool kPurple = true;  // (the PC: the settings in purple and gold)
#endif

// What the settings draw with: the Android colour on Android, the PC's (this file's) everywhere else
constexpr ImU32 pc_or(ImU32 android, ImU32 pc) { return kPurple ? pc : android; }

// The installer's colours
constexpr ImU32 VIOLET = IM_COL32(138, 95, 176, 255);       // #8a5fb0 installer violet: the frame's outer rule, hovered and picked fills
constexpr ImU32 VIOLET_DARK = IM_COL32(74, 53, 96, 255);    // #4a3560 installer dark violet: lines between rows, separators, scrollbars
constexpr ImU32 GOLD = IM_COL32(216, 168, 24, 255);         // #d8a818 installer gold: rules, stud edges, checkmarks, slider grabs, bars
constexpr ImU32 TEXT = IM_COL32(238, 234, 219, 255);        // #eeeadb installer text: row titles, window text
constexpr ImU32 MUTED = IM_COL32(161, 153, 171, 255);       // #a199ab installer muted text: values, hints, dim ink

// Backgrounds, darkest to lightest (dark purple)
constexpr ImU32 INSET = IM_COL32(12, 7, 20, 235);           // #0c0714 chat fields, gauge slots and switch slots: a near-black purple
constexpr ImU32 PANEL = IM_COL32(28, 17, 40, 252);          // #1c1128 the settings window and the notice boxes
constexpr ImU32 PLATE = IM_COL32(30, 19, 43, 235);          // #1e132b the touch controls' plates and the unpicked rows
constexpr ImU32 POPUP = IM_COL32(36, 23, 52, 250);          // #241734 the choice list's window
constexpr ImU32 BOX = IM_COL32(46, 31, 66, 240);            // #2e1f42 the help boxes
constexpr ImU32 BAND = IM_COL32(58, 36, 84, 255);           // #3a2454 the title band and the tab strip's marks

// Lines and picked fills
constexpr ImU32 BORDER = IM_COL32(12, 6, 20, 255);          // #0c0614 the window's outline
constexpr ImU32 EDGE = IM_COL32(106, 76, 138, 255);         // #6a4c8a plate and box edges
constexpr ImU32 PICK_LIT = IM_COL32(108, 70, 148, 245);     // #6c4694 picked row and tab, top (cream text and the gold edge both read at 5:1 or more)
constexpr ImU32 PICK_DEEP = IM_COL32(80, 52, 112, 235);     // #503470 picked row and tab, bottom
constexpr ImU32 HELD = IM_COL32(88, 58, 120, 255);          // #583a78 a plate while it is pressed

// Gold and ink
constexpr ImU32 GOLD_BRIGHT = IM_COL32(255, 214, 74, 255);  // #ffd64a the cursor: a picked row's edge and diamond, the current choice
constexpr ImU32 GOLD_DEEP = IM_COL32(96, 72, 10, 255);      // #60480a a switch's slot while it is on
constexpr ImU32 GOLD_BAR = IM_COL32(216, 168, 24, 240);     // #d8a818 the top of a gauge's gold fill
constexpr ImU32 INK_OFF = IM_COL32(143, 132, 153, 255);     // #8f8499 text of a row that does nothing now
constexpr ImU32 KNOB_OFF = IM_COL32(122, 108, 140, 255);    // #7a6c8c a switch's stud while it is off
constexpr ImU32 KNOB_MARK = IM_COL32(50, 38, 66, 255);      // #322642 the diamond on a switch's stud while it is off
constexpr ImU32 WARN = IM_COL32(255, 112, 88, 255);         // #ff7058 text of something wrong (warm, readable on the purple)

// The window's frame rules (Hunter look): outer rule violet, inner rule gold, as the game's red and green ones were
constexpr ImU32 RULE_OUTER = VIOLET;
constexpr ImU32 RULE_INNER = GOLD;

// The ImGui widgets inside the settings windows (checkboxes, sliders, headers, tabs, separators, scrollbars, title bars, frames).
// Buttons are NOT here: Button, ButtonHovered and ButtonActive keep the colours they have.
struct WidgetColour {
    ImGuiCol idx;
    ImU32 colour;
};
constexpr WidgetColour kWidgets[] = {
    {ImGuiCol_TextDisabled, INK_OFF},
    {ImGuiCol_PopupBg, POPUP},
    {ImGuiCol_FrameBg, IM_COL32(40, 27, 58, 255)},           // #281b3a an input's or slot's face
    {ImGuiCol_FrameBgHovered, IM_COL32(58, 40, 82, 255)},    // #3a2852
    {ImGuiCol_FrameBgActive, IM_COL32(74, 53, 96, 255)},     // #4a3560
    {ImGuiCol_TitleBg, BAND},
    {ImGuiCol_TitleBgActive, BAND},
    {ImGuiCol_TitleBgCollapsed, PANEL},
    {ImGuiCol_ScrollbarBg, INSET},
    {ImGuiCol_ScrollbarGrab, VIOLET_DARK},
    {ImGuiCol_ScrollbarGrabHovered, EDGE},
    {ImGuiCol_ScrollbarGrabActive, VIOLET},
    {ImGuiCol_CheckMark, GOLD},
    {ImGuiCol_SliderGrab, GOLD},
    {ImGuiCol_SliderGrabActive, GOLD_BRIGHT},
    {ImGuiCol_Header, PICK_DEEP},
    {ImGuiCol_HeaderHovered, PICK_LIT},
    {ImGuiCol_HeaderActive, VIOLET},
    {ImGuiCol_Separator, VIOLET_DARK},
    {ImGuiCol_SeparatorHovered, VIOLET},
    {ImGuiCol_SeparatorActive, GOLD},
    {ImGuiCol_ResizeGrip, VIOLET_DARK},
    {ImGuiCol_ResizeGripHovered, VIOLET},
    {ImGuiCol_ResizeGripActive, GOLD},
    {ImGuiCol_Tab, BAND},
    {ImGuiCol_TabHovered, PICK_LIT},
    {ImGuiCol_TabSelected, PICK_DEEP},
    {ImGuiCol_TabSelectedOverline, GOLD},
    {ImGuiCol_TabDimmed, PANEL},
    {ImGuiCol_TabDimmedSelected, BAND},
    {ImGuiCol_TabDimmedSelectedOverline, VIOLET_DARK},
    {ImGuiCol_NavCursor, GOLD_BRIGHT},
};
constexpr int kWidgetCount = (int)(sizeof kWidgets / sizeof kWidgets[0]);

// Pushes the widgets' colours (none on Android); returns how many, to pop with ImGui::PopStyleColor
inline int push_widgets() {
    if (!kPurple) return 0;
    for (const WidgetColour& w : kWidgets) ImGui::PushStyleColor(w.idx, w.colour);
    return kWidgetCount;
}

}  // namespace hf_palette
