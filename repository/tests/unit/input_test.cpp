// Pad buttons as keys (src/app/input.cpp), driven by an SDL virtual gamepad: no hardware needed.
#include <SDL3/SDL.h>

#include <cstdio>
#include <string>

#include "app/input.h"
#include "app/menu_sound.h"

static int failures = 0;
static void Check(bool ok, const std::string& what) {
    if (!ok) {
        ++failures;
        std::printf("FAIL: %s\n", what.c_str());
    }
}

// Polls (through PollEvent) until a key event arrives or ~1 s passes; SDL_SCANCODE_UNKNOWN if none.
static SDL_Scancode NextKey(bool& down) {
    for (int i = 0; i < 100; ++i) {
        SDL_UpdateJoysticks();
        SDL_Event e;
        while (sif::PollEvent(e)) {
            if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) {
                down = e.type == SDL_EVENT_KEY_DOWN;
                return e.key.scancode;
            }
        }
        SDL_Delay(10);
    }
    return SDL_SCANCODE_UNKNOWN;
}

static void Press(SDL_Joystick* joy, SDL_GamepadButton b, SDL_Scancode want, const char* what) {
    bool down = false;
    SDL_SetJoystickVirtualButton(joy, b, true);
    const SDL_Scancode k = NextKey(down);
    Check(k == want && down, std::string(what) + ": press gives key " + std::to_string(int(k)));
    SDL_SetJoystickVirtualButton(joy, b, false);
    const SDL_Scancode k2 = NextKey(down);
    Check(k2 == want && !down, std::string(what) + ": release gives key-up " + std::to_string(int(k2)));
}

// M28 T2: the key-sound tables (app/menu_sound): the default, a screen's own (a key it leaves out is silent), a step's
// switch, a pop-up's overlay, and the screen's end restoring the one before
static void KeyTables() {
    namespace ms = sif::menu_sound;
    Check(ms::CueOf(SDL_SCANCODE_HOME) == ms::kCursor && ms::CueOf(SDL_SCANCODE_RETURN) == ms::kDecide,
          "default table: L2 se015, Enter se002");
    static constexpr ms::Table screen{.left_right = ms::kWheel, .enter = ms::kListEnter, .l2 = ms::kMode};
    static constexpr ms::Table step{.enter = ms::kDecide};
    static constexpr ms::Table popup{.back = ms::kClose};
    {
        ms::Scope keys(screen);
        Check(ms::CueOf(SDL_SCANCODE_LEFT) == ms::kWheel && ms::CueOf(SDL_SCANCODE_HOME) == ms::kMode,
              "a screen's table: its own sounds");
        Check(ms::CueOf(SDL_SCANCODE_UP) == ms::kNone && ms::CueOf(SDL_SCANCODE_Q) == ms::kNone,
              "a screen's table: keys it leaves out are silent");
        ms::Overlay(&popup);
        Check(ms::CueOf(SDL_SCANCODE_ESCAPE) == ms::kClose && ms::CueOf(SDL_SCANCODE_LEFT) == ms::kNone,
              "a pop-up's overlay wins while open");
        ms::Overlay(nullptr);
        keys.Use(step);
        Check(ms::CueOf(SDL_SCANCODE_LEFT) == ms::kNone && ms::CueOf(SDL_SCANCODE_SPACE) == ms::kDecide,
              "a step switches the table");
        ms::Overlay(&popup);  // left open when the screen ends
    }
    Check(ms::CueOf(SDL_SCANCODE_UP) == ms::kCursor && ms::CueOf(SDL_SCANCODE_ESCAPE) == ms::kBack,
          "the screen's end: the default again, the overlay gone");
    // M28 T3: the result's rank cue and the top menu's day / night cue
    Check(ms::RankCue(0) == 23038 && ms::RankCue(3) == 23037 && ms::RankCue(6) == 23034 && ms::RankCue(7) == ms::kNone,
          "rank cues: D se038, A se037, SSS se034");
    Check(ms::DayNight(false, 12, 0) == ms::kNone && ms::DayNight(true, 3, 0) == ms::kNone, "day / night: no change");
    Check(ms::DayNight(true, 6, 0) == ms::kDay && ms::DayNight(false, 18, 0) == 23098 &&
              ms::DayNight(false, 5, 1) == 23099,
          "day / night: 6:00 turns day (se100); 18:00 and 5:00 turn night by the member's class (se098 / se099)");
    // M29 T2: the arrival cue after the member splash, by class (0x5F4220)
    Check(ms::Arrival(0) == 23089 && ms::Arrival(1) == 23088 && ms::Arrival(5) == 23090 && ms::Arrival(20) == ms::kNone,
          "arrival: class 1 se089, class 0 se088, class 2 se090");
}

int main() {
    KeyTables();
    if (!SDL_Init(SDL_INIT_GAMEPAD)) {
        std::printf("SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.name = "sif test pad";
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    SDL_Joystick* joy = SDL_OpenJoystick(id);
    Check(id != 0 && joy, "virtual gamepad attached");
    bool down = false;
    NextKey(down);  // lets PollEvent see the "added" events and open the gamepad
    Press(joy, SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_SCANCODE_LEFT, "menu D-pad left");
    Press(joy, SDL_GAMEPAD_BUTTON_SOUTH, SDL_SCANCODE_SPACE, "menu Cross");
    sif::SetPadLayout(sif::PadLayout::Live);
    // the game's defaults: L2 L1 Left Down (Right or Square) Cross Circle R1 R2
    Press(joy, SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_SCANCODE_D, "live lane 2 (Left)");
    Press(joy, SDL_GAMEPAD_BUTTON_WEST, SDL_SCANCODE_SPACE, "live lane 4 (Square)");
    Press(joy, SDL_GAMEPAD_BUTTON_SOUTH, SDL_SCANCODE_J, "live lane 5 (Cross)");
    Press(joy, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_SCANCODE_L, "live lane 7 (R1)");
    SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MAX);
    SDL_Scancode k = NextKey(down);
    Check(k == SDL_SCANCODE_SEMICOLON && down, "live lane 8: R2 pulled gives ; " + std::to_string(int(k)));
    SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0);
    k = NextKey(down);
    Check(k == SDL_SCANCODE_SEMICOLON && !down, "live lane 8: R2 released gives ; up");
    // a remap: Triangle on lane 0
    sif::PadSlots slots = sif::DefaultPadSlots();
    slots[0] = sif::PadButton::Triangle;
    sif::SetPadSlots(slots);
    Press(joy, SDL_GAMEPAD_BUTTON_NORTH, SDL_SCANCODE_A, "remapped lane 0 (Triangle)");
    sif::PadSlots back{};
    Check(sif::PadSlotsFromText(sif::PadSlotsToText(slots), back) && back == slots, "slots text round trip");
    Check(sif::PadSlotsToText(sif::DefaultPadSlots()) == "L2 L1 LEFT DOWN RIGHT SQUARE CROSS CIRCLE R1 R2", "default text");
    Check(!sif::PadSlotsFromText("L2 L1", back) && back == slots, "short text refused");
    // M10 K4: the home charts' 6-lane mapping (lanes 1 2 3 5 6 7); the HYPER/ADVENTURE one remapped L1 -> L2
    Check(sif::HomeSlotsToText(sif::DefaultHomeSlots()) == "L1 LEFT DOWN CROSS CIRCLE R1", "6-lane default text");
    sif::HomeSlots hard = sif::DefaultHomeSlots();
    hard[0] = sif::PadButton::L2;
    sif::SetHomeSlots(sif::HomeConfig::Hard, hard);
    sif::HomeSlots hard_back{};
    Check(sif::HomeSlotsFromText(sif::HomeSlotsToText(hard), hard_back) && hard_back == hard, "6-lane text round trip");
    Check(!sif::HomeSlotsFromText("L1 LEFT DOWN CROSS CIRCLE R1 R2", hard_back) && hard_back == hard, "7 names refused");
    sif::SetLiveHome(true, sif::HomeConfig::Easy);
    Press(joy, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_SCANCODE_S, "home easy: L1 plays lane 1");
    Press(joy, SDL_GAMEPAD_BUTTON_EAST, SDL_SCANCODE_K, "home easy: Circle plays lane 6");
    sif::SetLiveHome(true, sif::HomeConfig::Hard);
    SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MAX);
    k = NextKey(down);
    Check(k == SDL_SCANCODE_S && down, "home hard: L2 (remapped) plays lane 1");
    SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 0);
    NextKey(down);
    sif::SetLiveHome(false);
    Press(joy, SDL_GAMEPAD_BUTTON_EAST, SDL_SCANCODE_K, "arcade again: Circle plays lane 6");
    SDL_Quit();
    std::printf("%s\n", failures ? "input_test FAILED" : "input_test ok");
    return failures ? 1 : 0;
}
