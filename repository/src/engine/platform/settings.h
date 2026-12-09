#pragma once
// SIF port settings (settings.ini in the data folder). The INI parser in settings.cpp is copied from pt-pc;
// the settings struct is SIF's own.

#include <filesystem>
#include <string>

namespace sif {

struct AppSettings {
    struct Display {
        int width = 1280;
        int height = 720;
        int fullscreen = 0;
        bool vsync = true;
    } display;
    struct Audio {
        float volume = 1.0f;
        std::string output_device;  // empty = system default
        int buffer_frames = 256;    // device buffer request; small for rhythm-game latency
    } audio;
    struct Game {
        std::string folder;  // the user's CUSA24620 dump; empty = ask / detect
        // the user's own add-ons (extracted folders with sce_sys/param.sfo, or .pkg files); empty = the "Extracted"
        // and "DLC" folders next to the dump, if there are any
        std::string dlc_folder;
        std::string language;  // en, cn, tw or jp (Options -> Change Language, M27); empty = en; --lang wins
    } game;
    struct Timing {
        int audio_offset_ms = 0;  // calibration: positive = notes later
        int input_offset_ms = 0;
    } timing;
    struct Play {
        // Rhythm Icon Speed 0-4: Slow, A Bit Slow, Normal, A Bit Fast, Fast; each chart's difficulty turns it into a
        // note travel time (s_CommonParam, live ScoreRules::approach_ms)
        int note_speed = 2;
        // Live Show Background Brightness 0-3: Dark, Medium Dark, Medium Bright, Bright (M26 T3: black over the
        // background at alpha 128 / 96 / 60 / none, s_CommonParam +0x1C4)
        int brightness = 3;
        bool button_marks = true;  // Rhythm Icon Button Display: the button marks on rhythm icons and indicators
        bool vibration = true;     // the pad vibrates on Bad and Miss (M26 T3)
    } play;
    struct Controls {
        std::string pad_lanes;  // the pad's 9-lane Button Controls, 10 button names; empty = the game's defaults
        // the 6-lane Button Controls of the home charts (BEGINNER/STANDARD, HYPER/ADVENTURE), 6 names; empty = defaults
        std::string pad_lanes_home_easy, pad_lanes_home_hard;
    } controls;
};

bool LoadAppSettings(const std::filesystem::path& path, AppSettings& out);
bool SaveAppSettings(const std::filesystem::path& path, const AppSettings& settings);

}
