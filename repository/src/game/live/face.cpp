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

// Calls `key(slot, k)` for each key start of a BTL timeline (`k`: the key's offset in the file), slots 1-`max_slot`.
// Track records come first (16 bytes from +0x18), then every track's 8-byte items; the keys follow the items, so the
// key area is the header's total item count (+8) x 8 (true for all 518 song timelines; the last record's offset, used
// before, is only right when the last tracks are empty).
template <class F> bool ForEachKey(std::span<const uint8_t> f, int max_slot, std::string* error, F&& key) {
    uint32_t tracks = 0;
    if (f.size() < 0x18 || std::memcmp(f.data(), "BTL", 4) != 0 || !Get(f, 4, tracks) || tracks < 1 || tracks > 64) {
        return Fail(error, "not a BTL timeline");
    }
    const size_t items = 0x18 + 16 * size_t(tracks);
    uint32_t item_count = 0;
    if (!Get(f, 8, item_count) || item_count > f.size() / 8) return Fail(error, "bad item count");
    const size_t key_area = size_t(item_count) * 8;
    for (uint32_t t = 0; t < tracks; ++t) {
        int32_t slot = 0;
        uint32_t count = 0, offset = 0;
        const size_t r = 0x18 + 16 * size_t(t);
        if (!Get(f, r + 4, slot) || !Get(f, r + 8, count) || !Get(f, r + 12, offset)) return Fail(error, "bad track record");
        if (slot < 1 || slot > max_slot) continue;
        for (uint32_t i = 0; i < count; ++i) {
            uint32_t start = 0, k = 0;
            if (!Get(f, items + offset + 8 * size_t(i), start) || !Get(f, items + offset + 8 * size_t(i) + 4, k)) {
                return Fail(error, "bad track item");
            }
            if (start == 1 && !key(slot, items + size_t(key_area) + k)) return Fail(error, "bad key");
        }
    }
    return true;
}

bool ParseFaceTimeline(std::span<const uint8_t> f, FaceTracks& out, std::string* error, FocusFrames* focus,
                       GazeTracks* gaze) {
    out = {};
    if (focus) focus->fill(-1);
    if (gaze) *gaze = {};
    const bool ok = ForEachKey(f, 11, error, [&](int slot, size_t k) {
        uint32_t frame = 0, length = 0, preset = 0;
        uint16_t tag = 0, blend = 0;
        float weight = 1;
        if (!Get(f, k, frame) || !Get(f, k + 4, length) || !Get(f, k + 8, tag)) return false;
        if (tag == 0x31 && focus) (*focus)[size_t(slot)] = int(frame);
        if (tag == 0x15 && gaze) {  // (u8 kind, u8 flag, u8 direction, u8, u32 target slot)
            uint8_t kind = 0, flag = 0, direction = 0;
            uint32_t target = 0;
            if (!Get(f, k + 16, kind) || !Get(f, k + 17, flag) || !Get(f, k + 18, direction) || !Get(f, k + 20, target)) {
                return false;
            }
            (*gaze)[size_t(slot)].push_back({int(frame), int(length), int(kind), int(direction & 7), int(target), char(flag)});
        }
        if (tag != 0x0A) return true;  // other tags (0x11, 0x14, 0x16) are not decoded
        if (!Get(f, k + 16, preset) || !Get(f, k + 22, blend) || !Get(f, k + 24, weight)) return false;
        out[size_t(slot)].push_back({int(frame), int(length), int(preset), int(blend), weight});
        return true;
    });
    if (gaze) {
        for (auto& t : *gaze) std::sort(t.begin(), t.end(), [](const GazeKey& a, const GazeKey& b) { return a.frame < b.frame; });
    }
    return ok;
}

bool LoadEyeControl(const Vfs& vfs, int member, EyeControl& out, std::string* error) {
    char path[80];
    std::snprintf(path, sizeof(path), "chr/c%02d/c%02d.pac/data.pac/facial_data.bin", member, member);
    std::vector<uint8_t> file;
    std::vector<blbn::Symbol> symbols;
    if (!vfs.Read(path, file, error) || !blbn::Parse(file, symbols, error)) return false;
    const blbn::Symbol* s = blbn::Find(symbols, "s_eye_control_data");
    if (!s || s->data.size() < 32) return Fail(error, std::string(path) + ": no s_eye_control_data");
    std::memcpy(&out.max_a, s->data.data() + 16, 4);
    std::memcpy(&out.min_a, s->data.data() + 20, 4);
    std::memcpy(&out.b, s->data.data() + 24, 4);
    std::memcpy(&out.scale, s->data.data() + 28, 4);
    return true;
}

const GazeKey* GazeAt(const std::vector<GazeKey>& keys, float frame) {
    const GazeKey* at = nullptr;  // the last key started by `frame` (they run back to back)
    for (const GazeKey& g : keys) {
        if (float(g.frame) > frame) break;
        at = &g;
    }
    return at;
}

bool ParseLipSync(std::span<const uint8_t> f, LipTracks& out, std::string* error) {
    out = {};
    const bool ok = ForEachKey(f, 12, error, [&](int slot, size_t k) {
        uint32_t frame = 0, length = 0, mouth = 0;
        uint16_t tag = 0;
        if (!Get(f, k, frame) || !Get(f, k + 4, length) || !Get(f, k + 8, tag)) return false;
        if (tag != 0x05) return true;
        uint32_t text = 0;  // the romaji's offset, counted from this field
        if (!Get(f, k + 16, mouth) || !Get(f, k + 20, text)) return false;
        std::string romaji;
        for (size_t p = k + 20 + text; p < f.size() && f[p] && romaji.size() < 16; ++p) romaji += char(f[p]);
        if (mouth >= 1 && mouth <= 7) out[size_t(slot)].push_back({int(frame), int(length), int(mouth), romaji, slot});
        return true;
    });
    for (auto& t : out) std::sort(t.begin(), t.end(), [](const Syllable& a, const Syllable& b) { return a.frame < b.frame; });
    return ok;
}

bool LoadFaceTimeline(const Vfs& vfs, int song, FaceTracks& out, std::string* error, FocusFrames* focus, GazeTracks* gaze) {
    char path[96];
    std::snprintf(path, sizeof(path), "live/%04d/%04d.pac/timeline.pac/scene_chara_%04d_00.btlb", song, song, song);
    std::vector<uint8_t> file;
    return vfs.Read(path, file, error) && ParseFaceTimeline(file, out, error, focus, gaze);
}

bool LoadLipSync(const Vfs& vfs, int song, LipTracks& out, std::string* error) {
    char folder[64], prefix[32];
    std::snprintf(folder, sizeof(folder), "live/%04d/%04d.pac/timeline.pac", song, song);
    std::snprintf(prefix, sizeof(prefix), "score_%04d_lyrics", song);
    std::vector<pac::ArcEntry> entries;
    if (!vfs.List(folder, entries, error)) return false;
    for (const pac::ArcEntry& e : entries) {
        if (!e.name.starts_with(prefix)) continue;
        std::vector<uint8_t> file;
        return vfs.Read(std::string(folder) + "/" + e.name, file, error) && ParseLipSync(file, out, error);
    }
    return Fail(error, "no lip-sync file");
}

const Syllable* SyllableAt(const std::vector<Syllable>& syllables, float frame) {
    for (const Syllable& s : syllables) {
        if (float(s.frame) > frame) break;
        if (float(s.frame + s.length) > frame) return &s;
    }
    return nullptr;
}

MouthWeights MouthAt(const std::vector<Syllable>& syllables, float frame) {
    struct Fade {
        float from = 0, to = 0, start = 0, frames = 0;
        // the game's curve type 5 (eboot FUN_00023AE0): ease-out quadratic, 1 - (1 - p)^2
        float At(float f) const {
            if (frames <= 0) return to;
            const float p = std::clamp((f - start) / frames, 0.0f, 1.0f);
            return from + (to - from) * (1 - (1 - p) * (1 - p));
        }
    };
    std::array<Fade, 8> fades{};
    fades[0] = {1, 1, 0, 0};  // the closed default, held
    // the syllables' starts (clip 1-7) and ends (clip -1) up to `frame`; at the same frame an end comes first
    std::vector<std::pair<int, int>> events;
    for (const Syllable& s : syllables) {
        if (float(s.frame) > frame) break;
        events.push_back({s.frame, s.mouth});
        if (float(s.frame + s.length) <= frame) events.push_back({s.frame + s.length, -1});
    }
    std::stable_sort(events.begin(), events.end(), [](const auto& a, const auto& b) {
        return a.first != b.first ? a.first < b.first : a.second < b.second;
    });
    for (const auto& [at, clip] : events) {
        const float t = float(at);
        for (size_t k = 0; k < fades.size(); ++k) {
            const float now = fades[k].At(t);
            if (clip < 0) {  // the syllable ends: mouths out over 12, the default back over 16
                fades[k] = k == 0 ? Fade{now, 1, t, 16} : Fade{now, 0, t, 12};
            } else if (int(k) == clip) {  // its mouth: over 6 from where it is if still fading, else 0 -> 1 over 16
                fades[k] = now > 0 ? Fade{now, 1, t, 6} : Fade{0, 1, t, 16};
            } else {
                fades[k] = Fade{now, 0, t, 12};
            }
        }
    }
    MouthWeights out{};
    for (size_t k = 0; k < fades.size(); ++k) out[k] = fades[k].At(frame);
    return out;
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
