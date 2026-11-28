#include "game/live/face.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "engine/formats/blbn.h"
#include "engine/fs/vfs.h"

namespace sif::live {
namespace {

template <class T> bool Get(std::span<const uint8_t> d, size_t off, T& v) {
    if (off + sizeof(T) > d.size()) return false;
    std::memcpy(&v, d.data() + off, sizeof(T));
    return true;
}

bool Fail(std::string* error, const std::string& what) {
    if (error) *error = what;
    return false;
}

}  // namespace

bool ParseFaceTimeline(std::span<const uint8_t> f, FaceTracks& out, std::string* error, FocusFrames* focus) {
    out = {};
    if (focus) focus->fill(-1);
    uint32_t tracks = 0;
    if (f.size() < 0x18 || std::memcmp(f.data(), "BTL", 4) != 0 || !Get(f, 4, tracks) || tracks < 1 || tracks > 64) {
        return Fail(error, "not a BTL face timeline");
    }
    const size_t items = 0x18 + 16 * size_t(tracks);
    uint32_t key_area = 0;
    if (!Get(f, items - 4, key_area)) return Fail(error, "truncated track records");
    for (uint32_t t = 0; t + 1 < tracks; ++t) {
        int32_t slot = 0;
        uint32_t count = 0, offset = 0;
        const size_t r = 0x18 + 16 * size_t(t);
        if (!Get(f, r + 4, slot) || !Get(f, r + 8, count) || !Get(f, r + 12, offset)) return Fail(error, "bad track record");
        if (slot < 1 || slot > 9) continue;
        for (uint32_t i = 0; i < count; ++i) {
            uint32_t start = 0, key = 0;
            if (!Get(f, items + offset + 8 * size_t(i), start) || !Get(f, items + offset + 8 * size_t(i) + 4, key)) {
                return Fail(error, "bad track item");
            }
            if (start != 1) continue;
            const size_t k = items + size_t(key_area) + key;
            uint32_t frame = 0, length = 0, preset = 0;
            uint16_t tag = 0, blend = 0;
            float weight = 1;
            if (!Get(f, k, frame) || !Get(f, k + 4, length) || !Get(f, k + 8, tag)) return Fail(error, "bad key");
            if (tag == 0x31 && focus) (*focus)[size_t(slot)] = int(frame);
            if (tag != 0x0A) continue;  // other tags (0x11, 0x14-0x16) are not decoded
            if (!Get(f, k + 16, preset) || !Get(f, k + 22, blend) || !Get(f, k + 24, weight)) return Fail(error, "bad face key");
            out[size_t(slot)].push_back({int(frame), int(length), int(preset), int(blend), weight});
        }
    }
    return true;
}

bool LoadFaceTimeline(const Vfs& vfs, int song, FaceTracks& out, std::string* error, FocusFrames* focus) {
    char path[96];
    std::snprintf(path, sizeof(path), "live/%04d/%04d.pac/timeline.pac/scene_chara_%04d_00.btlb", song, song, song);
    std::vector<uint8_t> file;
    return vfs.Read(path, file, error) && ParseFaceTimeline(file, out, error, focus);
}

bool LoadFacePresets(const Vfs& vfs, FacePresets& out, std::string* error) {
    out.clear();
    std::vector<uint8_t> file;
    std::vector<blbn::Symbol> symbols;
    if (!vfs.Read("common/common.pac/character_common.pac/facial_preset_datas.bin", file, error) ||
        !blbn::Parse(file, symbols, error)) {
        return false;
    }
    const blbn::Symbol* s = blbn::Find(symbols, "s_facial_preset_datas");
    if (!s) return Fail(error, "no s_facial_preset_datas");
    // 72-byte rows: i32 id, i32 count, then up to 8 (i32 facial clip number, f32 weight)
    for (size_t r = 0; r + 72 <= s->data.size(); r += 72) {
        int32_t id = 0, count = 0;
        Get(s->data, r, id), Get(s->data, r + 4, count);
        if (count < 0 || count > 8) continue;
        std::vector<FaceClip>& clips = out[id];
        for (int k = 0; k < count; ++k) {
            FaceClip clip;
            Get(s->data, r + 8 + 8 * size_t(k), clip.clip), Get(s->data, r + 12 + 8 * size_t(k), clip.weight);
            clips.push_back(clip);
        }
    }
    return !out.empty() || Fail(error, "no facial presets");
}

std::vector<FaceClip> FaceClipsAt(const std::vector<FaceKey>& keys, const FacePresets& presets, float frame) {
    std::vector<FaceClip> clips;
    for (size_t i = 0; i < keys.size(); ++i) {
        const FaceKey& k = keys[i];
        int end = k.frame + k.length;
        if (i + 1 < keys.size() && keys[i + 1].frame <= end) end = std::max(end, keys[i + 1].frame + keys[i + 1].blend);
        if (frame < float(k.frame) || frame >= float(end)) continue;
        const auto it = presets.find(k.preset);
        if (it == presets.end()) continue;
        const float in = k.blend > 0 ? std::min(1.0f, (frame - float(k.frame)) / float(k.blend)) : 1.0f;
        for (FaceClip c : it->second) clips.push_back({c.clip, c.weight * k.weight * in});
    }
    return clips;
}

float BlinkFrameAt(int slot, float frame) {
    constexpr float kPeriod = 240, kLength = 10;  // frames at 60 per second; the blink clip is 10 frames
    const float t = std::fmod(frame + 42.0f * float(slot), kPeriod);
    return t < kLength ? t : -1;
}

}  // namespace sif::live
