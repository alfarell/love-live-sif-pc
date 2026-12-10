#pragma once
// Live screens: one song played on 9 lanes over the 3D stage with the members dancing (M5), and an input-offset
// calibration.

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "game/live/judge.h"

struct SDL_Window;

namespace sif {

class AudioOutput;
class Renderer;
class Vfs;
struct AppSettings;

struct LiveOptions {
    int song = 10;
    int variant = 4;          // 00-04 ac_easy..ac_challenge, 10-13 cs_basic..cs_master
    bool autoplay = false;
    int note_speed = 2;       // Rhythm Icon Speed 0-4 (Slow .. Fast): picks the chart's travel time (ScoreRules)
    int brightness = 3;       // Live Show Background Brightness 0-3 (Dark .. Bright), AppSettings::Play
    bool button_marks = true; // Rhythm Icon Button Display
    bool vibration = true;    // rumble on Bad and Miss
    double approach_ms = 0;   // > 0: this note travel time instead (--approach, for tests)
    // shortcut: the song's stage is not traced (analysis/202611011121-m5-live-presentation/); chosen here, default the
    // live hall. The line-up is the members who have a dance file for the song
    std::string stage = "st017";
    std::string costume;  // "dNNN": chr/cNN/dNNN/dNNN.pac for each member who has it; "" = the base model
    std::map<int, std::string> wear;  // member -> "dNNN_vC" special colour of `costume` she wears (Create/Change
                                      // Costumes); wins over `costume` when the member has that model
    // Finale Focus (M20 F7): the played member when her member card is HR, i.e. she wears her special colour (the
    // card's +8 = 2, eboot 0x8EB0E); 0 = none
    int focus_member = 0;
    int played = 0;  // the played member (save::Current): her finale line (M21 W3); 0 = none
    int member = 0;  // only chr/cNN (1-9 µ's, 11-19 Aqours, 21-22 Saint Snow); 0 = every member who dances the song
    long max_frames = -1;
    std::string lang = "en";  // UI language of the in-game HUD (ui2/90_ingame_<lang>): en, cn, tw or "" (Japanese)
    std::vector<live::Skill> skills;  // the played member's set skill cards (M11 S5; LiveSkills in skill_screen.h)
    // View Live Show (M12 P4): the stage, members and camera only; no notes, judging or score. The HUD is the camera's
    // (ui2/90_ingame uil0002_LiveView00); the live ends with the music
    bool view = false;
    // Live Show Medley (M16 R4), with `view`: the medley HUD (uil0004_MedleyMode00: L1/R1 Previous/Next song, Info
    // ON/OFF, the song name); no camera modes or photos. L1 / R1 (Page Up / Down) end the song for the previous / next
    // one where `medley_prev` / `medley_next` allow it (LiveResult::skip). `medley_title`: the 5 s title band between
    // songs (uil0003_LiveTitle00) over the interval camera before the music starts
    bool medley = false;
    bool medley_prev = false, medley_next = false;
    bool medley_title = false;
    // the interval's shot, 0-4 of the stage's five (s_stage_datas +0x44; M29 T3); -1 = none (M16's beach shot)
    int medley_shot = -1;
    // --lyrics-debug (M22 T1): each singer's current syllable on screen and in the log; [ and ] shift the lip clock by
    // one frame, backslash resets it
    bool lyrics_debug = false;
};

struct LiveResult;

// Returns 0 when the song ends or the window is closed, 1 on a load error. `result` (optional) gets the counts.
int RunLive(SDL_Window* window, Renderer& renderer, AudioOutput& audio, const Vfs& vfs, const AppSettings& settings,
            const LiveOptions& options, LiveResult* result = nullptr);

// Plays a click track and measures the mean tap offset; stores it in settings.timing.audio_offset_ms.
// Returns true if a value was measured.
bool RunCalibration(SDL_Window* window, Renderer& renderer, AudioOutput& audio, AppSettings& settings, long max_frames);

}
