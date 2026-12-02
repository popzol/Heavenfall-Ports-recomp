// Heavenfall (B305): which pair of a controller's axes is its right stick, found from how they behave (plain C++17, no SDL,
// host-tested: app_native/tests/pad_layout_test.cpp).
//
// SDL makes the map of a controller it has no database entry for from the axes' order alone: the first two are the left
// stick, the next two the right stick, the two after them the triggers (SDL_CreateMappingForAndroidGamepad). Android lists
// the axes in the order of their numbers, and SDL's Android layer puts RX and RY before Z and RZ. A pad of the usual
// Xbox layout (right stick on RX / RY, triggers on Z / RZ) comes out right. A generic one (right stick on Z / RZ, the
// triggers on RX / RY, or those two present and doing nothing) comes out the other way round: the stick is read as the
// triggers and the triggers or nothing as the stick, so its right stick turns no camera and presses ZL and ZR.
//
// A stick rests at the middle of its travel and a trigger at one end, which tells them apart:
//  * the axes SDL calls the right stick rest at the low end together, the axes it calls the triggers rest in the
//    middle: the two pairs are exchanged (the triggers are then the first pair);
//  * the axes SDL calls the right stick never leave the middle, the others swing through both sides and come back to
//    the middle: the second pair is the stick and the first does nothing (no triggers: a dummy pair).
// The two checks are made on the pad that is played, a frame at a time, and only when the evidence holds for a while; a
// pad whose map is right never meets either (its right stick does not rest at an end, its triggers do).
#pragma once
#include <cstdlib>
#include <string>

namespace padlayout {

constexpr int kPinned = -29000;  // of 32767: an axis resting at the low end, as a trigger's does
constexpr int kLeftLow = -20000;  // an axis that has been above this has not been resting at the low end all along
constexpr int kCentered = 12000;  // an axis resting in the middle, as a stick's does
constexpr int kStatic = 3000;     // an axis that has not moved
constexpr int kSwing = 16000;     // an axis that has gone this far to both sides
constexpr int kHoldFrames = 20;   // how long the evidence has to hold

struct Watch {
    bool swapped = false;         // the pair SDL calls the triggers is the right stick
    bool triggers_on_q = false;   // ... and the pair SDL calls the right stick are the triggers (else there are none)

    // q: the axes SDL maps as the right stick (x, y); p: the axes it maps as the triggers (left, right); each frame
    void feed(int qx, int qy, int px, int py) {
        if (swapped) return;
        // (a stick gets to a corner through the middle; a pair of triggers rests there from the pad's first reading)
        q_left_low_ = q_left_low_ || (qx != 0 && qx > kLeftLow) || (qy != 0 && qy > kLeftLow);
        const bool q_low = qx <= kPinned && qy <= kPinned && !q_left_low_;
        const bool p_mid = std::abs(px) <= kCentered && std::abs(py) <= kCentered;
        if (q_low && p_mid) {
            if (++low_hold_ >= kHoldFrames) swapped = triggers_on_q = true;
            return;
        }
        low_hold_ = 0;
        q_moved_ = q_moved_ || std::abs(qx) > kStatic || std::abs(qy) > kStatic;
        if (q_moved_) return;
        swung_[0] = swung_[0] || update(0, px);
        swung_[1] = swung_[1] || update(1, py);
        if ((swung_[0] || swung_[1]) && p_mid) {
            if (++back_hold_ >= kHoldFrames) swapped = true;  // (the triggers: none)
        } else {
            back_hold_ = 0;
        }
    }

private:
    // An axis that has gone to both sides: not one that started at the low end, which is a trigger pulled (its first
    // reading is its rest; before the pad sends anything every axis reads 0)
    bool update(int i, int v) {
        if (!has_first_[i] && v != 0) has_first_[i] = true, first_[i] = v;
        if (v < lo_[i]) lo_[i] = v;
        if (v > hi_[i]) hi_[i] = v;
        return has_first_[i] && first_[i] > kPinned && lo_[i] <= -kSwing && hi_[i] >= kSwing;
    }
    int low_hold_ = 0, back_hold_ = 0;
    bool q_moved_ = false, q_left_low_ = false;
    bool swung_[2] = {false, false}, has_first_[2] = {false, false};
    int lo_[2] = {0, 0}, hi_[2] = {0, 0}, first_[2] = {0, 0};
};

// The map of a joystick SDL made none for, the one SDL would have made had it known its buttons: Android's gamepad keys as
// SDL numbers the buttons (a = 0 ... dpright = 14), and the axes by their order, only as many as the pad has (two: the left
// stick; four: the right stick too; six: the triggers). Hat directions are buttons already (SDL's Android layer). A pad
// that has no such keys leaves those buttons mute, as with SDL's own. Commas and line ends of the name would break the line.
inline std::string auto_mapping(const std::string& guid, const std::string& name, int naxes, const std::string& platform) {
    std::string clean = name.empty() ? "Controller" : name;
    for (char& c : clean)
        if (c == ',' || c == '\r' || c == '\n') c = ' ';
    std::string m = guid + "," + clean + ",a:b0,b:b1,x:b2,y:b3,back:b4,guide:b5,start:b6,leftstick:b7,rightstick:b8,"
                                         "leftshoulder:b9,rightshoulder:b10,dpup:b11,dpdown:b12,dpleft:b13,dpright:b14,";
    if (naxes >= 2) m += "leftx:a0,lefty:a1,";
    if (naxes >= 4) m += "rightx:a2,righty:a3,";
    if (naxes >= 6) m += "lefttrigger:a4,righttrigger:a5,";
    return m + "platform:" + platform + ",";
}

// What the pair that is a trigger reads as, 0 .. 32767, of an axis resting at the low end (SDL's own reading of a trigger)
inline int trigger_of(int axis) {
    const int v = (axis + 32768) / 2;
    return v < 0 ? 0 : v > 32767 ? 32767 : v;
}

}  // namespace padlayout
