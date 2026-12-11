#pragma once
// Everything one live (song play) needs from the dump: the playable chart, the judgement windows and the music.

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "engine/audio/decode.h"
#include "engine/fs/vfs.h"
#include "game/live/chart.h"
#include "game/live/judge.h"

namespace sif::save {
struct SaveData;
}

namespace sif::live {

// variant: 00-04 = ac_easy, ac_normal, ac_hard, ac_extreme, ac_challenge; 10-13 = cs_basic .. cs_master
// (difficulty names from the eboot strings; the order matches the difficulty index 0-8 in s_live_datas).
struct Song {
    int id = 0, variant = 0;
    std::string chart_name, title;
    Chart chart;
    WindowSet windows;
    ScoreRules rules;
    float dance_start_frame = 0;  // motion/camera frame (60 fps) at audio time 0 (s_music_datas +0x104)
    int group = 0;                // s_music_datas +0x10: 0 mu's, 1 Aqours, 2 Saint Snow
    int monitor = 0;              // s_music_datas +0x124: the stage screens' movie, movie/monitor_NNN.usm (0 = none)
};

bool LoadSong(const Vfs& vfs, int id, int variant, Song& out, std::string* error = nullptr);
bool LoadWindows(const Vfs& vfs, WindowSet& out, std::string* error = nullptr);
// Score multiplier and hold-tick values for one chart (s_live_datas in live_datas.bin, s_CommonParam in live_params.bin).
bool LoadScoreRules(const Vfs& vfs, int id, int variant, ScoreRules& out, std::string* error = nullptr);
// The song's s_music_datas values: the dance/camera clock (frame = audio ms / 1000 x 60 + dance_start_frame) and
// its group.
bool LoadMusicRecord(const Vfs& vfs, int id, Song& out, std::string* error = nullptr);
// The movie the stage screens play for a song (`monitor` = Song::monitor) on stage folder `stage_model` (stNNN):
// movie/monitor_NNN.usm, or movie/monitor_NNN_b.usm on stages whose s_stage_datas byte +0x2F is set (stage 6: its
// 1920 x 120 strip). Empty when the song has none. Eboot 0xBD4C0; analysis/202611091206-m8-video-and-polish/.
std::string MonitorMoviePath(const Vfs& vfs, int monitor, int stage_model);

// One playable song for the song select: s_music_datas order, only songs whose live/NNNN package is in the dump.
struct SongInfo {
    int id = 0;
    std::string title;           // s_music_datas title in the UI language (+0x48 + 8 x language)
    std::string credits;         // lyricist, composer, arranger lines (+0xD0, +0x90, +0xB0 + 8 x language)
    std::array<int, 9> stars{};  // star level per difficulty index (s_live_datas +0x18; 0 = no chart)
    int group = 0;               // s_music_datas +0x10: 0 mu's, 1 Aqours, 2 Saint Snow
    int unit = -1;               // +0x14: 0 mu's, 1 Printemps, 2 BiBi, 3 lily white, 4 Aqours, 5 mu's solo, 6 Aqours
                                 // solo, 7 CYaRon!, 8 AZALEA, 9 Guilty Kiss, 10 Saint Snow, -1 mixed (from the titles)
    std::vector<int> members;    // +0x18 count, +0x1C slots: member ids (1-9 mu's, 11-19 Aqours, 21-22 Saint Snow)
};
// `language`: 0 Japanese, 1 English, 2 simplified Chinese, 3 traditional Chinese (the order of the title pointers).
bool LoadSongList(const Vfs& vfs, int language, std::vector<SongInfo>& out, std::string* error = nullptr);

struct StageInfo {
    int id = 0;        // s_stage_datas +0x00; thumbnail ui/ui_stage_thumbnail.pac stage_NNN
    int model = 0;     // +0x04: the stage folder stage/stNNN.pac
    std::string name;  // +0x08 + 8 x language
    int group = 0;       // +0x28: 0 mu's, 1 Aqours (the 3xx variants, group 2, are left out)
    bool locked = false;  // +0x2E: locked in a new save (µ's 4-19, Aqours 101 and 105-112; M30 T1 C)
};
// The selectable stages in the game's order (stage_common.pac/stage_datas.bin), those whose folder is in the dump;
// the 3xx records (variants reusing the 1xx models; Hypothesis: the stage_gimmick_ thumbnails) are left out.
bool LoadStageList(const Vfs& vfs, int language, std::vector<StageInfo>& out, std::string* error = nullptr);
// After a live on stage folder `played` ("stNNN"; M30 T4, eboot FUN_0007CF30): the first stage after it in the
// game's order, of its group, that the save still locks is opened. Returns its id, 0 if none.
int UnlockNextStage(save::SaveData& save, const std::vector<StageInfo>& stages, const std::string& played);

// The song list's Filter / Sort (M31 T3; eboot FUN_0018A960 the list, FUN_001954E0 the pop-up, FUN_00189AC0 the bar;
// the save word S+0x558FC, save::SaveData::song_sort). Bit 1 Alphabetical Order (else Default Order); the filters:
// bit 2 Songs for Nine, 3 Solo Songs, 4-6 Printemps / lily white / BiBi, 7-9 CYaRon! / AZALEA / Guilty Kiss, 10 + n
// the member of index n (MemberIndex); bit 30 Obtained Songs First.
namespace sort {
constexpr uint32_t kAlphabetical = 1u << 1, kNine = 1u << 2, kSolo = 1u << 3, kObtainedFirst = 1u << 30;
// The `mode`'s filter bits (0 µ's 0x7FC7C, 1 Aqours with Saint Snow 0x3FF8038C), its subunit and member bits
uint32_t Filters(int mode);
uint32_t Units(int mode);
uint32_t Members(int mode);
// µ's 1-9 -> 0-8, Aqours 11-19 -> 9-17, Saint Snow 21-22 -> 18-19 (FUN_0001E5A0; -1 others)
int MemberIndex(int member);
// No filter of the mode set, or any set one matches: 9 singers, 1 singer, the subunit, or one of the singers
bool Passes(const SongInfo& song, uint32_t bits, int mode);
// Keeps the songs that pass, in the default order (the list's) or by title (bit 1). shortcut: the title's byte order
// (case folded); the game sorts by its own key (FUN_0018DC60), not traced. Obtained Songs First changes nothing here:
// the lists hold owned songs only
void Apply(std::vector<SongInfo>& songs, uint32_t bits, int mode);
}  // namespace sort

// Live Show Medley's interval shots (M29 T3; FUN_000B2C80, analysis/202612101223-m29-rewards-medley-and-faces/
// 202612101257-analysis.md B3): s_stage_datas +0x44, five shots of 13 floats in the game's Y-up world: the eye (3), the
// target (3), the field of view in degrees, then the eye's and the target's drift over the interval (3 + 3, in the
// shot's camera axes: right, up, back). M16's s_medleyIntervalCameraAnimParams is loaded but never read by the game.
struct IntervalShot {
    std::array<float, 3> eye{}, target{};
    float fov_deg = 15;
    std::array<float, 3> eye_drift{}, target_drift{};
};
// The five shots of the stage whose folder is stNNN (`stage_model`; the 3xx variants are skipped); false if none.
bool LoadIntervalShots(const Vfs& vfs, int stage_model, std::array<IntervalShot, 5>& out, std::string* error = nullptr);

struct DressInfo {
    int id = 0;        // s_dress_datas +0x00: chr/cNN/dNNN/dNNN.pac, thumbnail ui/ui_dress_thumbnail.pac dress_thumb_NNNN
    std::string name;  // +0x08 + 8 x language
};
// The costumes in the game's order (common/dress.pac/dress_data.bin, 192-byte records after an empty first one).
bool LoadDressList(const Vfs& vfs, int language, std::vector<DressInfo>& out, std::string* error = nullptr);
// The costumes every member of `song` has a model for: d000 (the school uniform; not in the costume table, named
// "School Uniform" by the port) first, then the table's in its order.
std::vector<DressInfo> CostumesFor(const Vfs& vfs, const SongInfo& song, const std::vector<DressInfo>& dresses);
// The default costume ("dNNN", "" if none): the one named like the song (English names), else the first of
// CostumesFor. The song select's costume step starts from this rule; every member wears the chosen one; a member's own
// special colour of it (Create/Change Costumes, LiveOptions::wear) wins in the live
std::string PickCostume(const Vfs& vfs, const SongInfo& song, const std::vector<DressInfo>& english_dresses);
std::string CostumeFolder(int id);  // 4 -> "d004"
// Music: the music.acb cue whose CueId equals the song id.
bool LoadSongMusic(const Vfs& vfs, Song& song, cri::Pcm& out, std::string* error = nullptr);

}
