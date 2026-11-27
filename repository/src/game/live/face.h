#pragma once
// Faces in lives (M19 V7, analysis/202611261829-m19-the-live/): each song's face timeline,
// live/<id>/<id>.pac/timeline.pac/scene_chara_<id>_00.btlb, a BTL file with one track per member slot. The slot is
// the member's number within the group (member % 10: µ's 1-9, Aqours 11-19 -> 1-9, Saint Snow 21-22 -> 1-2). Its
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
    int frame = 0, length = 0;  // 60 per second on the dance clock
    int preset = 0;             // s_facial_preset_datas id
    int blend = 0;              // frames to blend in (7-18)
    float weight = 1;
};
using FaceTracks = std::array<std::vector<FaceKey>, 10>;  // [slot 1-9]; [0] unused

// BTL: u32 track count at +4; from +0x18 16-byte track records (u32 1, slot, item count, item offset), the last one
// (-1, 1, 0, offset) giving the key area; items (u32 1 start / 0 end, key offset) from the end of the records; a key
// is (u32 frame, u32 length, u16 tag, u16 size, u32 0, payload). Tag 0x0A: (u32 preset, u16, u16 blend, f32 weight).
bool ParseFaceTimeline(std::span<const uint8_t> file, FaceTracks& out, std::string* error = nullptr);
bool LoadFaceTimeline(const Vfs& vfs, int song, FaceTracks& out, std::string* error = nullptr);

using FacePresets = std::map<int, std::vector<int>>;  // preset id -> facial clip numbers
bool LoadFacePresets(const Vfs& vfs, FacePresets& out, std::string* error = nullptr);

// The facial clips held at `frame`: those of every key in effect, later keys after earlier ones (later wins).
std::vector<int> FaceClipsAt(const std::vector<FaceKey>& keys, const FacePresets& presets, float frame);

}  // namespace live
}  // namespace sif
