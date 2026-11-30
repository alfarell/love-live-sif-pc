#pragma once
// Faces in lives (M19 V7, analysis/202611261829-m19-the-live/): each song's face timeline,
// live/<id>/<id>.pac/timeline.pac/scene_chara_<id>_00.btlb, a BTL file with one track per member slot. The slot is
// the member's number within the group (FaceSlot: µ's 1-9, Aqours 11-19 -> 1-9, Saint Snow 21-22 -> 10-11). Its
// face keys (tag 0x0A) name presets of common/common.pac/character_common.pac/facial_preset_datas.bin, each a set of
// facial clips (mot_NN_<name>_facial_<number>: brows, eyes, mouth).

#include <array>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <vector>

namespace sif {

class Vfs;

namespace live {

struct FaceKey {
    int frame = 0, length = 0;  // 60 per second on the chart's clock (live::FaceFrame), not the dance clock
    int preset = 0;             // s_facial_preset_datas id
    int blend = 0;              // 7-18; not a fade-in (eboot FUN_000B9B20 passes key +0x15, 0); the port fades out by it
    float speed = 1;            // its clips' play speed (entry +0x68, FUN_0002CF70), not a weight (M22 T6 part 5)
};
using FaceTracks = std::array<std::vector<FaceKey>, 12>;  // [slot 1-11]; [0] unused
constexpr int FaceSlot(int member) { return member > 20 ? member - 11 : member % 10; }

// BTL: u32 track count at +4; from +0x18 16-byte track records (u32 1, slot, item count, item offset); items
// (u32 1 start / 0 end, key offset) from the end of the records; the keys after all items (+8 = item count); a key
// is (u32 frame, u32 length, u16 tag, u16 size, u32 0, payload). Tag 0x0A: (u32 preset, u8 'd'/'e', u8 fade-in, u16 blend, f32 speed).
// Tag 0x31 (M20 F7): a slot's Finale Focus key (eboot 0xC2F60 takes it; 68 bytes: a small offset, the point at her,
// camera floats). `focus`, if given, gets each slot's key frame, -1 for none.
using FocusFrames = std::array<int, 12>;
// Tag 0x15 (M22 T5): her gaze, keys back to back through the song (eboot FUN_0009C050 case 0x15, the gaze component
// FUN_00029F80): kind 0 the camera, 1 the member in slot `target` (at `bone`: 0 her eyes' midpoint), 2 the direction
// `direction` 0-7 of a table in stage space (0 ahead, 2 and 6 the sides, 4 behind; slightly down). `flag` (+0x11) only
// sets how fast the eyes ease there (FUN_00029C80: 'e' 1.0, 'c' 0.08, else 0.34 per frame). At the key's end the gaze
// is switched off and the eyes ease back to rest (FUN_0009B7C0 -> FUN_00029C80(gaze, 0, 2, 0); M22 T6 part 7).
struct GazeKey {
    int frame = 0, length = 0;  // the chart's clock, as FaceKey
    int kind = 0, direction = 0, target = 0, bone = 0;
    char flag = 0;
};
using GazeTracks = std::array<std::vector<GazeKey>, 12>;  // [slot 1-11], sorted by frame
bool ParseFaceTimeline(std::span<const uint8_t> file, FaceTracks& out, std::string* error = nullptr,
                       FocusFrames* focus = nullptr, GazeTracks* gaze = nullptr);
bool LoadFaceTimeline(const Vfs& vfs, int song, FaceTracks& out, std::string* error = nullptr, FocusFrames* focus = nullptr,
                      GazeTracks* gaze = nullptr);
// The gaze key at `frame`, or null before the first one.
// The key in effect at `frame`, or null between keys (the eyes at rest)
const GazeKey* GazeAt(const std::vector<GazeKey>& keys, float frame);
// A member's eye limits (chr/cNN/cNN.pac/data.pac/facial_data.bin, s_eye_control_data: the two eye bone names, then
// these four floats; eboot FUN_00029AC0 copies them to the gaze component). The solver (FUN_0002A330) clamps one
// angle to [min_a, max_a] and the other to [-b, b], radians, and turns the eye by the clamped angles x `scale`.
struct EyeControl {
    float max_a = 0, min_a = 0, b = 0, scale = 0;
};
bool LoadEyeControl(const Vfs& vfs, int member, EyeControl& out, std::string* error = nullptr);

// The singing mouth (M21 W1, analysis/202611282329-m21-voice-and-faces/): the song's lip-sync file,
// timeline.pac/score_<id>_lyrics_<name>.btlb, a BTL whose tracks are vocal parts (slots 1-12). Each tag 0x05 key is one
// syllable: (u32 mouth 1-7 = facial clips a i i_small u e o n, u32 offset of its romaji).
struct Syllable {
    int frame = 0, length = 0;  // 60 per second on the music clock (frame 0 = audio time 0), not the dance clock
    int mouth = 0;             // facial clip 1-7
    std::string romaji;        // the sung syllable, from the file's string table ("ha", "i", ...)
    int part = 0;              // the track (slot) it came from
};
using LipTracks = std::array<std::vector<Syllable>, 13>;  // [slot 1-12], each sorted by frame; [0] unused
// A member's own part is her face slot + 1 (2-12); slot 1 is (hypothesis) the whole group singing together
constexpr int LipPart(int member) { return FaceSlot(member) + 1; }
bool ParseLipSync(std::span<const uint8_t> file, LipTracks& out, std::string* error = nullptr);
bool LoadLipSync(const Vfs& vfs, int song, LipTracks& out, std::string* error = nullptr);
// The mouth layer's weights at `frame`: [0] the closed default (clip 0), [1..7] the mouth clips. The game's mixer
// (eboot FUN_0002D090, M22 T2 part 2 and T6 part 4). A syllable's start: a new clip fades 0 -> 1 over 16 frames and
// every other mouth and the default fade to 0 over 12; if her clip is still there, it goes to 1 over 6 from where it
// is, or, when already at 1, dips to 0 over 6 and comes back over 6 (constants 0x5E4290, curve 6), and only the
// default fades out. Its end fades the mouths to 0 over 12 and the default back to 1 over 16. A fade to 0 already
// running is not restarted. Curve 5 eases out, 1 - (1 - p)^2; 6 eases in and out (FUN_00023AE0); 60 frames a second
using MouthWeights = std::array<float, 8>;
MouthWeights MouthAt(const std::vector<Syllable>& syllables, float frame);
// The syllable sung at `frame`, or null between syllables (the lyrics debug overlay, M22 T1).
const Syllable* SyllableAt(const std::vector<Syllable>& syllables, float frame);
// The lip-sync frame at a music time (M22 T2): the game plays the lyrics on the chart's clock (music time minus the
// chart's lead-in, Chart::lead_in_ms), 180 ms ahead of the face timeline (eboot FUN_0009B330: t + 0xB4 ms).
// The face timeline gets the same chart time without the lead (M22: its mouth poses fall between the member's sung
// lines, and its Finale Focus keys just after the last note, on this clock and on no other).
constexpr double kLipLeadMs = 180;
constexpr float FaceFrame(double music_ms, double lead_in_ms) { return float((music_ms - lead_in_ms) * 0.06); }
constexpr float LipFrame(double music_ms, double lead_in_ms) { return FaceFrame(music_ms + kLipLeadMs, lead_in_ms); }
// The facial clips of the mouth layer (layer 0 of s_facial_anim_datas, M20 F1): 0-7, 10, 11, 300-303.
constexpr bool IsMouthClip(int clip) { return (clip >= 0 && clip <= 7) || clip == 10 || clip == 11 || (clip >= 300 && clip <= 303); }

struct FaceClip {
    int clip = 0;     // facial clip number (mot_NN_<name>_facial_<number>)
    float weight = 1;
    float start = 0;  // FaceClipsAt: its key's start on the face clock (far back for a key at the song's start)
    float speed = 1;  // FaceClipsAt: its key's play speed
    bool operator==(const FaceClip&) const = default;
};
using FacePresets = std::map<int, std::vector<FaceClip>>;  // preset id -> its clips at their preset weights
bool LoadFacePresets(const Vfs& vfs, FacePresets& out, std::string* error = nullptr);

// The facial clips at `frame`, to layer in this order over the default face: every key in effect, each at its preset
// weight, in full from its start (the live starts a key's clips with a 0-frame fade-in, eboot FUN_000B9B20 ->
// FUN_0002C660), each clip played from the key's start at the key's speed. Over its last FaceKey::blend frames a key
// fades out, eased (1 - (1 - p)^2), and is gone at its end (the user's PS4 pictures; the game's code is not traced). A key at the song's start (frame <= 0) is in
// full from the live's start, as the PS4 opens on it (the user's check, M22 T6 part 4; how the game does it is not traced).
std::vector<FaceClip> FaceClipsAt(const std::vector<FaceKey>& keys, const FacePresets& presets, float frame);

}  // namespace live
}  // namespace sif
