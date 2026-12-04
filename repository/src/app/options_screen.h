#pragma once
// Options (ui2/60_option): the Sound and Game Settings pages, showing the settings the port has (volume; note speed
// and timing offset). Changes apply at once; the caller writes settings.ini afterwards.

#include <functional>
#include <string>

#include "engine/platform/settings.h"

struct SDL_Window;

namespace sif {

class AudioOutput;
class Renderer;
class Vfs;

// kPrepare: Prepare for the Live Show's Game Settings button (M25 T2; eboot FUN_00176620 focus 3 -> FUN_0012C9F0): the
// pop-up uil0060_Pop_LsOpt_layout00, the Options page's first five rows over Prepare, which `behind` draws.
enum class OptionsPage { kSound, kGame, kButtons, kPrepare };

// Sound and Game: Up/Down pick a row, Left/Right change it. Buttons (the 9-lane pad Button Controls,
// settings.controls.pad_lanes): Left/Right pick a slot, Up/Down change its button, T (pad Triangle) resets to the game's
// defaults. Enter or Esc leaves. False if the window was closed.
bool RunOptions(SDL_Window* window, Renderer& renderer, const Vfs& vfs, const std::string& lang, AudioOutput& audio,
                AppSettings& settings, OptionsPage page, long max_frames, const std::function<void()>& behind = {});

}
