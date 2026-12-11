#pragma once
// The menus' sound effects (M27; analysis/202612061803-m27-menu-sounds/202612061817-analysis.md). The game plays most
// of them from a key table per screen: when a screen asks for a key, that key's sound plays (FUN_0028ACC0 ...). The
// port does the same once, in PollEvent (Key): each screen sets its table (Scope, M28 T2: the game's table with the
// keys the port screen does not use left silent; analysis/202612092340-m28-sound-leftovers/202612092354-analysis.md),
// and a pop-up lays its own over it while open (Overlay). A screen that acts otherwise, as the game's own code does,
// swaps that sound for its own (Replace) or adds one (Play). Each sound logs "sound: cue N" for the routes. The cues
// are sys.acb's lp5_se_NNN = 23000 + NNN.

#include <SDL3/SDL.h>

namespace sif {

class AudioOutput;
class Vfs;

namespace menu_sound {

enum Cue {
    kNone = 0,
    kStart = 23001,        // the title's "Press Any Key" (FUN_001B1110, with the title music fading out)
    kDecide = 23002,       // Enter
    kBack = 23003,         // Back
    kButton = 23004,       // another button that acts (□ ...)
    kOpen = 23005,         // a pop-up opens; an accepted action (a Task List claim)
    kClose = 23006,        // a pop-up closes; No
    kWheel = 23007,        // top menu: the wheel moves
    kList = 23009,         // top menu: the list moves
    kListEnter = 23010,    // top menu: an entry chosen (lp5_se_010_1)
    kMode = 23013,         // L2 "Toggle Mode"
    kOrder = 23014,        // Task List □ "Change Order"
    kCursor = 23015,       // cursor and page moves
    kPage = 23016,         // Task List Left / Right (5 rows)
    kError = 23017,        // a refused Enter
    kLiveStart = 23020,
    kResultIn = 23030,     // the result's score window comes in (0x1632A0)
    kFullCombo = 23031,    // the result's FULL COMBO mark (0x161440, the live's flag bit 1)
    kAllPerfect = 23032,   // the result's ALL PERFECT mark (bit 0)
    kNewRecord = 23033,    // a result NEW mark (0x163850)
    kItemNew = 23039,      // Items Obtained: an item comes in (a new or unchanged skill card, a badge, a booster)
    kKeyMaterial = 23044,  // Items Obtained: a key material comes in (0x165460)
    kRewards = 23045,      // Items Obtained: loops while the standard materials come in (0x1655E0)
    kItemMax = 23046,      // Items Obtained: a skill card reaches its max level
    kGauge = 23047,        // Items Obtained: loops while the Friendship gauge fills (0x162870)
    kLevelUp = 23048,      // Items Obtained: the gauge passes a Friendship level (0x162480)
    kBadge = 23079,        // the score page's step 5: the birthday event plate comes in (0x160900; M30 T1 B)
    kResultOpen = 23084,   // the result's score page is built (0x15CDE0)
    kArrival = 23088,      // the top menu: the member arrives after her splash, + her class (0x5F4220: 23088-23090)
    kItemLevel = 23095,    // Items Obtained: a skill card levels up
    kMedleyEnd = 23096,    // the medley end screen is in (FUN_001588E0)
    kResultNext = 23091,   // Enter leaves the result's score page (FUN_0015E2E0)
    kDay = 23100,          // the top menu: the room turns day (FUN_001B94C0 state 0)
    kVolume = 23021,       // Options: the volume sample as it changes (0x127310's code; its Left / Right are silent)
    kSet = 23008,          // Filter / Sort OK, medley Edit Slot's OK (0x59E0 in FUN_001954E0, FUN_001804E0)
    kToggle = 23075,       // Filter / Sort: a button chosen (0x5A23)
    kInsert = 23065,       // medley slot editing: R2 Insert (0x17EA40's table)
    kDelete = 23066,       // medley slot editing: L2 Delete
    kSe067 = 23067,        // R1: Skill Card Selection's Remove, medley slot editing's Clear
    kBooster = 23074,      // Prepare: □ uses a Wai-Wai! Booster
    kTab = 23078,          // L1 / R1 tab or group pages (Task List, collections, the member box)
    kMemberBox = 23082,    // the member box opens
    kMemberClose = 23083,  // the member box: Back
};

// A screen's key sounds in the port's keys (the game's FUN_0028AC40 table): arrows, Enter (Space / Return), Back
// (Esc / Backspace), L1 / R1 (PageUp / PageDown), L2 / R2 (Home / End; Tab is L2 on the collections), □ (Q), △ (T).
// A key left out is silent: a screen lists only the keys it uses. kDefault is the game's default table (0x5FCBA0) as
// M27 played it on every screen; screens without a table of their own still use it.
struct Table {
    Cue up_down = kNone, left_right = kNone, enter = kNone, back = kNone;
    Cue l1 = kNone, r1 = kNone, l2 = kNone, r2 = kNone, square = kNone, triangle = kNone;
};
inline constexpr Table kDefault{.up_down = kCursor, .left_right = kCursor, .enter = kDecide, .back = kBack,
                                .l1 = kCursor, .r1 = kCursor, .l2 = kCursor, .r2 = kCursor, .square = kButton};

// Sets a screen's table until the scope ends (then the one before it); Use switches it for a step of the screen.
class Scope {
public:
    explicit Scope(const Table& table);
    ~Scope();
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
    void Use(const Table& table);

private:
    const Table* before_;
};
void Overlay(const Table* table);  // a pop-up's table while it is open; nullptr when it closes

// The result's rank cue (0x166D90: 0x5F0970 by the rank, D C B A S SS SSS -> se038 se038 se038 se037 se036 se035 se034;
// hypothesis: its index is the port's rank order)
Cue RankCue(int rank);
// The top menu's cue on entering (FUN_001B94C0 state 0, asm 0x1BA464): day is 6:00-17:59 (hypothesis: the menu's byte
// +0x130 is the local hour); against the save's "it was night" flag (S+0x575): turning night plays the member's cue
// (0x5F433C[0x5F41D0[member index]]: se099 or se098), turning day se100; kNone when nothing changed
Cue DayNight(bool was_night, int hour, int member_index);
// The top menu's cue as the member arrives after her loading splash (FUN_001B8FB0 state 6): se088 / se089 / se090 by
// her class (0x5F4220[0x5F41D0[member index]]); kNone for an unknown index
Cue Arrival(int member_index);

void Init(const Vfs* vfs, AudioOutput* audio);  // without it every call is a no-op (unit tests, no audio)
Cue CueOf(SDL_Scancode key);  // the sound the current table gives a key (kNone: silent)
void Key(SDL_Scancode key);  // plays CueOf(key) (PollEvent calls it)
int Play(Cue cue);           // a screen's own sound, beside the key's; its stream (for Stop), or -1
// A looping cue (sys.acb Length -1: se045, se047) for at least `seconds`, cut by Stop. shortcut: the sound is queued
// whole, back to back, not looped at the wave's own loop points
int Loop(Cue cue, double seconds);
void Stop(int stream);       // cuts a Play / Loop stream (-1: nothing)
void Replace(Cue cue);       // cuts the sound of the key just pressed, then plays `cue` (kNone: silence)
void Mute(bool mute);        // no key sounds (the calibration, whose taps must stay silent)

}
}
