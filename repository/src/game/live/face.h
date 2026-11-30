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
    int blend = 0;              // frames to blend in (7-18)
    float weight = 1;
};
using FaceTracks = std::array<std::vector<FaceKey>, 12>;  // [slot 1-11]; [0] unused
constexpr int FaceSlot(int member) { return member > 20 ? member - 11 : member % 10; }

// BTL: u32 track count at +4; from +0x18 16-byte track records (u32 1, slot, item count, item offset); items
// (u32 1 start / 0 end, key offset) from the end of the records; the keys after all items (+8 = item count); a key
// is (u32 frame, u32 length, u16 tag, u16 size, u32 0, payload). Tag 0x0A: (u32 preset, u16, u16 blend, f32 weight).
// Tag 0x31 (M20 F7): a slot's Finale Focus key (eboot 0xC2F60 takes it; 68 bytes: a small offset, the point at her,
// camera floats). `focus`, if given, gets each slot's key frame, -1 for none.
using FocusFrames = std::array<int, 12>;
// Tag 0x15 (M22 T5): her gaze, keys back to back through the song (eboot FUN_0009C050 case 0x15, the gaze component
// FUN_00029F80): kind 0 the camera, 1 the member in slot `target`, 2 the direction `direction` 0-7 of a table around her
// head (0 ahead, 2 and 6 the sides, 4 behind; slightly down). `flag` is +0x11, 'd' or 'e' (not decoded).
struct GazeKey {
    int frame = 0, length = 0;  // the chart's clock, as FaceKey
    int kind = 0, direction = 0, target = 0;
    char flag = 0;
};
using GazeTracks = std::array<std::vector<GazeKey>, 12>;  // [slot 1-11], sorted by frame
bool ParseFaceTimeline(std::span<const uint8_t> file, FaceTracks& out, std::string* error = nullptr,
                       FocusFrames* focus = nullptr, GazeTracks* gaze = nullptr);
bool LoadFaceTimeline(const Vfs& vfs, int song, FaceTracks& out, std::string* error = nullptr, FocusFrames* focus = nullptr,
                      GazeTracks* gaze = nullptr);
// The gaze key at `frame`, or null before the first one.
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
// (eboot FUN_0002D090, M22 T2 part 2): a syllable's start fades every other mouth and the default to 0 over 12 frames
// and its own clip to 1 over 16 (over 6, from where it is, if that clip is still fading); its end fades the mouths
// to 0 over 12 and the default back to 1 over 16. Every fade eases out (curve type 5: 1 - (1 - p)^2, FUN_00023AE0);
// frames are 60 per second (the face update's step, FUN_0002B890)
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
    bool operator==(const FaceClip&) const = default;
};
using FacePresets = std::map<int, std::vector<FaceClip>>;  // preset id -> its clips at their preset weights
bool LoadFacePresets(const Vfs& vfs, FacePresets& out, std::string* error = nullptr);

// The facial clips at `frame`, to layer in this order over the default face: every key in effect, each at its preset
// weight x key weight x its blend-in (0 -> 1 over FaceKey::blend frames from its start). A key stays at full weight
// past its end while the next key, starting by then, blends in over it.
std::vector<FaceClip> FaceClipsAt(const std::vector<FaceKey>& keys, const FacePresets& presets, float frame);

// Blinks (clip 100, layer 1 of s_facial_anim_datas): the weight of the blink clip's frame at `frame` for slot `slot`,
// or < 0 between blinks. shortcut: every 4 s, slots offset by 0.7 s; the game's blink timer is not traced (F1 found
// only that the facial controller runs in lives too), so read it from 0x2B890 if blinks look off.
constexpr int kBlinkClip = 100;
float BlinkFrameAt(int slot, float frame);

}  // namespace live
}  // namespace sif
