#pragma once
// The Task List (ui2/50_event, layout uil0001_MisLayout00): the missions with their progress from the save.

#include <string>
#include <vector>

#include "game/dlc/dlc.h"
#include "game/live/song.h"
#include "game/mission/mission.h"
#include "game/save/save.h"

struct SDL_Window;

namespace sif {

class AudioOutput;
class Renderer;
class Vfs;

namespace profile {
struct Data;
}

struct MissionData {
    const mission::Missions* missions = nullptr;
    const std::vector<mission::Award>* accolades = nullptr;
    const std::vector<live::SongInfo>* songs = nullptr;  // titles for [p1], in the UI language
    save::SaveData* save = nullptr;  // claims change it; the caller writes it afterwards
    const dlc::Ownership* owned = nullptr;  // songs the user has no add-on for are left out
    const mission::Context* context = nullptr;  // the tables some mission kinds read, and the reward pictures (M15)
    const profile::Data* frames = nullptr;      // frame reward pictures (M15 Q5)
    AudioOutput* audio = nullptr;               // the member's greeting (M26 T5)
};

// Shows the Task List until Esc; Enter (pad Cross) claims a completed mission's reward. False if the window was closed.
bool RunMissions(SDL_Window* window, Renderer& renderer, const Vfs& vfs, const std::string& lang, const MissionData& data,
                 long max_frames);

}
