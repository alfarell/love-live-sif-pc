#pragma once
// The menus' sound effects (M27; analysis/202612061803-m27-menu-sounds/202612061817-analysis.md). The game plays most
// of them from a key table per screen: when a screen asks for a key, that key's sound plays (FUN_0028ACC0 ...). The
// port does the same once, in PollEvent: every menu key press plays the game's default table entry (Key). A screen
// that acts otherwise, as the game's own code does, swaps that sound for its own (Replace) or adds one (Play).
// Each sound logs "sound: cue N" for the routes. The cues are sys.acb's lp5_se_NNN = 23000 + NNN.

#include <SDL3/SDL.h>

namespace sif {

class AudioOutput;
class Vfs;

namespace menu_sound {

enum Cue {
    kNone = 0,
    kStart = 23001,    // the title's "Press Any Key" (FUN_001B1110, with the title music fading out)
    kDecide = 23002,   // Enter
    kBack = 23003,     // Back
    kButton = 23004,   // another button that acts (□ ...)
    kOpen = 23005,     // a pop-up opens; an accepted action (a Task List claim)
    kClose = 23006,    // a pop-up closes; No
    kGroup = 23008,    // top menu L2 / R2 (lp5_se_008_1)
    kCursor = 23015,   // cursor and page moves
    kError = 23017,    // a refused Enter
    kLiveStart = 23020,
    kBooster = 23074,      // Prepare: □ uses a Wai-Wai! Booster
    kMemberBox = 23082,    // the member box opens
    kMemberClose = 23083,  // the member box: Back
};

void Init(const Vfs* vfs, AudioOutput* audio);  // without it every call is a no-op (unit tests, no audio)
void Key(SDL_Scancode key);  // the default sound of a menu key press (PollEvent calls it)
void Play(Cue cue);          // a screen's own sound, beside the key's
void Replace(Cue cue);       // cuts the sound of the key just pressed, then plays `cue` (kNone: silence)
void Mute(bool mute);        // no key sounds (the calibration, whose taps must stay silent)

}
}
