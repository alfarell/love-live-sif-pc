#pragma once
// The result screen (ui2/95_result, layout uil0001_ResultTop00) for one finished live.

#include <array>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "game/card/card.h"
#include "game/costume/costume.h"
#include "game/friendship/friendship.h"
#include "game/mission/mission.h"
#include "game/save/save.h"

struct SDL_Window;

namespace sif {

class AudioOutput;
class Renderer;
class Vfs;

struct LiveResult {
    int song = -1, variant = 0;
    std::array<int, 5> counts{};  // Perfect, Great, Good, Bad, Miss
    int max_combo = 0;
    double score = 0;
    bool finished = false;  // the song played to its end (not quit); a viewed live: the music ended
    bool closed = false;    // the window was closed
    double clear_rate = 0;  // score / maximum score
    int rank = 0;           // 0 D, 1 C, 2 B, 3 A, 4 S, 5 SS, 6 SSS (the result atlas's order)
    bool full_combo = false;  // no combo break (live::Judge::full_combo: a Good a skill keeps does not break it)
    std::string costume;    // the costume worn, "dNNN" ("" = the base model)
    // the played member and her special colour: her 3D figure on the result and End the Live Show (M31 T2; 0 = none)
    int member = 0;
    bool special = false;
    int skip = 0;           // Live Show Medley: -1 L1 (previous song), +1 R1 (next song), 0 otherwise
    double played_ms = 0;   // a viewed live: how far the music played
    // what the live gave (filled after the live, shown on the Items Obtained page)
    struct Skill {
        int card = 0, level_before = 0, level = 0;  // level_before 0 = a new card
    };
    std::vector<Skill> skills;                     // skill card drops (M11 S6)
    bool booster = false;                          // Drop Support gave a Wai-Wai! Booster (pool 1; M30 T2)
    std::vector<int> badges;                       // badges for the Friendship levels gained (pool 2; M30 T2)
    // the pop-ups after Items Obtained (M30 T4): the stage this live unlocked (state 5, FUN_0007CF30) and the chart
    // variant it opened (state 6, FUN_000A68D0: 13 ADVENTURE after an A on HYPER); 0 = none
    int unlocked_stage = 0, unlocked_chart = 0;
    // the item row's order (eboot FUN_000a68d0): the skill cards, the booster, the badges
    int Rows() const { return int(skills.size()) + (booster ? 1 : 0) + int(badges.size()); }
    std::vector<std::pair<int, int>> materials;    // costume materials: item id, amount
    // Friendship (M14 F4): the played member's points before the live and the gain (member 0 = none)
    struct Friendship {
        int member = 0, before = 0, gained = 0;
    };
    Friendship friendship;
    // the played member's birthday event while it runs (M14 F6; M30 T3): this live's points, her total after it and the
    // goal (member 0 = no event running)
    struct Birthday {
        int member = 0, gained = 0, points = 0, goal = 1000;
    };
    Birthday birthday;
    // View Live Show (M12 P4c): the photos taken, RGBA8 at the window's size (saved by the caller)
    struct Photo {
        std::vector<uint8_t> rgba;
        uint32_t width = 0, height = 0;
        int camera_member = 0;  // the member the Member camera was on (M15: mission kind 33); 0 = another camera
    };
    std::vector<Photo> photos;
    std::map<int, double> camera_seconds;  // member -> seconds in the Member camera on her (M15: mission kind 26)
    int finale_focus = 0;                  // the member whose Finale Focus launched (0 = none; FinaleFocusCnt, M24)
};

// The tables the Items Obtained page needs (card names and pictures, material icons, owned totals); null = not shown.
struct ResultItems {
    const card::Data* cards = nullptr;
    const costume::Data* costumes = nullptr;
    const save::SaveData* save = nullptr;  // after the live's gains
    const friendship::Tables* friendship = nullptr;  // M14: the Friendship panel's levels
    AudioOutput* audio = nullptr;                    // M29: her voice lines on the page (none without)
    const std::vector<mission::Award>* badges = nullptr;  // M30: the badge rows' names and plates
};

// View Live Show's "End the Live Show" (M12 P4d; shadPS4 work/m12/shad2/v12-v13): the song, stage and member card,
// "Photos taken this time: n", the focused photo large and the five as thumbnails. Left/Right pick a photo, Square (Q)
// marks it as a favourite, Enter or Space ends. `favourites` gets one flag per photo; false if the window was closed.
// `stage`: the stage folder ("st017"); `member_card`: the played member's card id (its R picture is shown).
// With `next`, Enter or Space opens "What will you do next?" (see RunResult) instead of ending.
bool RunLiveViewEnd(SDL_Window* window, Renderer& renderer, const Vfs& vfs, const std::string& lang, const LiveResult& r,
                    const std::string& stage, int member_card, long max_frames, std::vector<bool>& favourites,
                    int* next = nullptr);

// Shows the result until a key or pad button (or `max_frames`); false if the window was closed. `news`: which
// bests this play improved (the "NEW" marks). With `items`, a key first turns to the Items Obtained page (the skill
// cards and materials the live gave); Left/Right pick the card shown there, any other key ends.
// With `next` (M17 T4; shadPS4 work/m12/shad/v19), the last key opens "What will you do next?": Close the Window (574)
// closes the box (the next key opens it again), Play Live Show Again (564), Return to Song Selection (565), Return to
// Main Menu (566); `next` gets 1, 2 or 3.
enum Next { kNextAgain = 1, kNextSelect = 2, kNextMenu = 3 };
bool RunResult(SDL_Window* window, Renderer& renderer, const Vfs& vfs, const std::string& lang, const LiveResult& result,
               long max_frames, const save::NewBests& news = {}, const ResultItems* items = nullptr, int* next = nullptr);

}
