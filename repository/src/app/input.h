#pragma once
// Gamepads as keyboard keys: every screen reads keys, so pad buttons are turned into the keys it already handles.

#include <SDL3/SDL.h>

#include <array>
#include <string>

namespace sif {

// Menu: D-pad = arrows, South (Cross) = Space (confirm), East (Circle) = Esc (back), Start = Return, West (Square) =
// Q (e.g. Favorite in the Photo Gallery), L2/R2 = Home/End (top menu: Toggle Mode, Switch Members; M13).
// Live: the lane buttons of the Button Controls (below); Start = Esc.
// View: View Live Show's camera (M12 P4): left stick = arrows (Move Camera), D-pad left/right = comma/period (Switch
// Members), Circle = P (Take Photo), Square = Q (Info ON/OFF), L1/R1 = Page Up/Down, L2/R2 = Home/End, Cross = Space,
// Start = Esc.
enum class PadLayout { Menu, Live, View };
void SetPadLayout(PadLayout layout);

// The 12 buttons the game's Button Controls offer, in the order of its icon atlas (ui2/60_option
// opt_ope_ingame_button00, 4 per row).
enum class PadButton { Up, Left, Down, Right, Triangle, Square, Cross, Circle, L1, L2, R1, R2, Count };
const char* PadButtonName(PadButton b);  // "L2", "SQUARE" ...

// The 9-lane (AC) Button Controls: 10 slots, left to right; slots 4 and 5 both play the centre lane.
constexpr int kPadSlots = 10;
constexpr std::array<int, kPadSlots> kLaneOfSlot = {0, 1, 2, 3, 4, 4, 5, 6, 7, 8};
using PadSlots = std::array<PadButton, kPadSlots>;
// The game's defaults, read off its own Button Controls screen (M7): L2 L1 Left Down Right Square Cross Circle R1 R2.
PadSlots DefaultPadSlots();
std::string PadSlotsToText(const PadSlots& slots);               // "L2 L1 LEFT ..."
bool PadSlotsFromText(const std::string& text, PadSlots& out);  // false (out unchanged) unless 10 known names
void SetPadSlots(const PadSlots& slots);
const PadSlots& CurrentPadSlots();  // the mapping SetPadSlots last set (the defaults before)

// The home charts' 6-lane Button Controls (M10 K4): 6 slots, left to right, for lanes 1 2 3 5 6 7 (live::kHomeLanes).
// The game keeps two of them, "BEGINNER, STANDARD" and "HYPER, ADVENTURE" (Control Settings, M7); both default to
// L1 Left Down Cross Circle R1 (its 6-lane form).
constexpr int kHomeSlots = 6;
constexpr std::array<int, kHomeSlots> kLaneOfHomeSlot = {1, 2, 3, 5, 6, 7};
using HomeSlots = std::array<PadButton, kHomeSlots>;
enum class HomeConfig { Easy, Hard };  // BEGINNER/STANDARD (variants 10, 11), HYPER/ADVENTURE (12, 13)
HomeSlots DefaultHomeSlots();
std::string HomeSlotsToText(const HomeSlots& slots);               // "L1 LEFT DOWN CROSS CIRCLE R1"
bool HomeSlotsFromText(const std::string& text, HomeSlots& out);  // false (out unchanged) unless 6 known names
void SetHomeSlots(HomeConfig config, const HomeSlots& slots);
const HomeSlots& CurrentHomeSlots(HomeConfig config);
// Which mapping the live's lane buttons use: the arcade slots (the default) or one home config. The live sets it for
// its chart and clears it when it ends.
void SetLiveHome(bool home, HomeConfig config = HomeConfig::Easy);

// SDL_PollEvent that also opens pads as they connect and delivers a mapped pad button as a key event (same
// timestamp, so live judgement timing is unchanged). L2/R2 (analog triggers in SDL) count as pressed past half way.
// Unmapped buttons arrive as pad events.
bool PollEvent(SDL_Event& e);

// Vibrates every open pad: `large` / `small` motor 0..1 (the game's scePadSetVibration values / 255) for `frames` at
// 60 per second (SDL_RumbleGamepad: low / high frequency motor). Logs it, so routes without a pad can check it.
void Rumble(float large, float small, int frames);

}
