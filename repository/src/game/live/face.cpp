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
                       GazeTracks* gaze, SpanTracks* gaze_scale, SpanTracks* blinks_off, FocusKeys* focus_keys) {
    out = {};
    if (focus_keys) *focus_keys = {};
    if (focus) focus->fill(-1);
    if (gaze) *gaze = {};
    if (gaze_scale) *gaze_scale = {};
    if (blinks_off) *blinks_off = {};
    const bool ok = ForEachKey(f, 11, error, [&](int slot, size_t k) {
        uint32_t frame = 0, length = 0, preset = 0;
        uint16_t tag = 0, blend = 0;
        float speed = 1;
        if (!Get(f, k, frame) || !Get(f, k + 4, length) || !Get(f, k + 8, tag)) return false;
        if (tag == 0x31 && focus) (*focus)[size_t(slot)] = int(frame);
        if (tag == 0x31 && focus_keys) {
            FocusKey& fk = (*focus_keys)[size_t(slot)];
            fk.frame = int(frame);
            for (int i = 0; i < 3; ++i) {
                if (!Get(f, k + 16 + 4 * size_t(i), fk.offset[size_t(i)]) || !Get(f, k + 28 + 4 * size_t(i), fk.eye[size_t(i)])) return false;
            }
            if (!Get(f, k + 40, fk.fov) || !Get(f, k + 44, fk.roll)) return false;
            for (size_t i = 0; i < fk.also.size(); ++i) {
                if (!Get(f, k + 72 + i, fk.also[i])) return false;
            }
        }
        if (tag == 0x15 && gaze) {  // (u8 kind, u8 flag, u8 direction, u8 bone, u32 target slot)
            uint8_t kind = 0, flag = 0, direction = 0, bone = 0;
            uint32_t target = 0;
            if (!Get(f, k + 16, kind) || !Get(f, k + 17, flag) || !Get(f, k + 18, direction) || !Get(f, k + 19, bone) ||
                !Get(f, k + 20, target)) {
                return false;
            }
            (*gaze)[size_t(slot)].push_back(
                {int(frame), int(length), int(kind), int(direction & 7), int(target), bone < 3 ? int(bone) : 0, char(flag)});
        }
        if (tag == 0x16 && gaze_scale) {  // (u32 percent, u8 letter)
            uint32_t percent = 0;
            uint8_t letter = 0;
            if (!Get(f, k + 16, percent) || !Get(f, k + 20, letter)) return false;
            (*gaze_scale)[size_t(slot)].push_back({int(frame), int(length), int(percent), char(letter)});
        }
        if (tag == 0x14 && blinks_off) (*blinks_off)[size_t(slot)].push_back({int(frame), int(length)});
        // tag 0x11 starts facial clip 1400 (FUN_000B9CB0 -> FUN_0002C4E0), which no member has: nothing shows (M22 T8)
        if (tag != 0x0A) return true;
        uint8_t letter = 0, fade = 0;
        if (!Get(f, k + 16, preset) || !Get(f, k + 20, letter) || !Get(f, k + 21, fade) || !Get(f, k + 22, blend) ||
            !Get(f, k + 24, speed)) {
            return false;
        }
        out[size_t(slot)].push_back({int(frame), int(length), int(preset), int(blend), speed, int(fade), letter == 'e'});
        return true;
    });
    if (gaze) {
        for (auto& t : *gaze) std::sort(t.begin(), t.end(), [](const GazeKey& a, const GazeKey& b) { return a.frame < b.frame; });
    }
    for (SpanTracks* spans : {gaze_scale, blinks_off}) {
        if (!spans) continue;
        for (auto& t : *spans) std::sort(t.begin(), t.end(), [](const SpanKey& a, const SpanKey& b) { return a.frame < b.frame; });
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
    const GazeKey* at = nullptr;  // the last key started by `frame`, if it hasn't ended
    for (const GazeKey& g : keys) {
        if (float(g.frame) > frame) break;
        at = &g;
    }
    return at && frame < float(at->frame + at->length) - kKeyEndLead ? at : nullptr;
}

const SpanKey* SpanAt(const std::vector<SpanKey>& keys, float frame) {
    const SpanKey* at = nullptr;
    for (const SpanKey& k : keys) {
        if (float(k.frame) > frame) break;
        if (frame < float(k.frame + k.length) - kKeyEndLead) at = &k;
    }
    return at;
}

float Xorshift128::Next() {
    const uint32_t t = x ^ (x << 11);
    x = y, y = z, z = w;
    w = w ^ (w >> 19) ^ t ^ (t >> 8);
    return float(w >> 16) / 65536.0f;
}

void Blinker::Step(float frames, bool on, Xorshift128& random) {
    constexpr float kMin = 60, kMax = 300, kClipFrames = 10;
    if (!on) {
        timer = 0, since = -1;
        return;
    }
    if (since >= 0 && (since += frames) * 0.8f >= kClipFrames) since = -1;
    timer += frames;
    if (timer < interval) return;
    // shortcut: the timer restarts from 0 (whether the game keeps the overshoot is not traced; under a frame)
    timer = 0, since = 0;
    interval = std::clamp(kMin + (kMin + kMax) / 2 - interval + (kMax - kMin) * random.Next(), kMin, kMax);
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

bool LoadFaceTimeline(const Vfs& vfs, int song, FaceTracks& out, std::string* error, FocusFrames* focus, GazeTracks* gaze,
                      SpanTracks* gaze_scale, SpanTracks* blinks_off, FocusKeys* focus_keys) {
    char path[96];
    std::snprintf(path, sizeof(path), "live/%04d/%04d.pac/timeline.pac/scene_chara_%04d_00.btlb", song, song, song);
    std::vector<uint8_t> file;
    return vfs.Read(path, file, error) && ParseFaceTimeline(file, out, error, focus, gaze, gaze_scale, blinks_off, focus_keys);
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
        bool dip = false;  // to 0 over `frames`, then back to 1 over 6 frames (curve 6)
        float At(float f) const {
            const auto p = [&](float s, float n) { return n <= 0 ? 1.0f : std::clamp((f - s) / n, 0.0f, 1.0f); };
            if (dip && f >= start + frames) {
                const float q = p(start + frames, 6);
                return q < 0.5f ? 2 * q * q : 1 - 2 * (1 - q) * (1 - q);
            }
            const float q = p(start, frames);
            return (dip ? from + (0 - from) * (1 - (1 - q) * (1 - q)) : from + (to - from) * (1 - (1 - q) * (1 - q)));
        }
        bool FadingOut() const { return !dip && to == 0; }  // the game's state 2 (or gone)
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
    const auto fade_out = [](Fade& f, float t, float frames) {
        if (!f.FadingOut()) f = Fade{f.At(t), 0, t, frames};
    };
    for (const auto& [at, clip] : events) {
        const float t = float(at);
        if (clip < 0) {  // the end: the mouths out over 12, the default back over 16
            for (size_t k = 1; k < fades.size(); ++k) fade_out(fades[k], t, 12);
            fades[0] = Fade{fades[0].At(t), 1, t, 16};
            continue;
        }
        if (clip <= 0 || size_t(clip) >= fades.size()) continue;
        Fade& own = fades[size_t(clip)];
        const float now = own.At(t);
        if (now > 0 || !own.FadingOut()) {  // her clip is still there
            own = now >= 1 ? Fade{now, 0, t, 6, true} : Fade{now, 1, t, 6};
            fade_out(fades[0], t, 12);
        } else {
            own = Fade{0, 1, t, 16};
            for (size_t k = 0; k < fades.size(); ++k) {
                if (int(k) != clip) fade_out(fades[k], t, 12);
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
    struct Entry {  // one per clip, as the face's (FUN_0002C660 reuses a clip's entry)
        float from = 0, to = 0, at = 0, frames = 0, start = 0, speed = 1, order = 0;
        float Weight(float f) const {
            const float p = frames <= 0 ? 1.0f : std::clamp((f - at) / frames, 0.0f, 1.0f);
            return from + (to - from) * (1 - (1 - p) * (1 - p));
        }
    };
    struct Event {
        float at;
        bool end;
        const FaceKey* key;
    };
    std::vector<Event> events;
    for (const FaceKey& k : keys) {
        const float start = k.frame <= 0 ? -1e6f : float(k.frame), end = float(k.frame + k.length) - kKeyEndLead;
        if (start <= frame) events.push_back({start, false, &k});
        if (end <= frame) events.push_back({end, true, &k});
    }
    // in time order; at the same time an end comes first, then the starts in the timeline's order
    std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b) {
        return a.at != b.at ? a.at < b.at : a.end > b.end;
    });
    std::map<int, Entry> entries;
    float order = 0;
    for (const Event& e : events) {
        const auto it = presets.find(e.key->preset);
        if (it == presets.end()) continue;
        for (const FaceClip& c : it->second) {
            Entry& x = entries[c.clip];
            const float now = x.Weight(e.at);
            if (e.end) {
                x = {now, 0, e.at, float(e.key->blend), x.start, x.speed, x.order};
            } else {
                const bool at_once = e.key->hold || e.key->fade <= 0 || e.key->frame <= 0;
                const float start = e.key->hold || e.key->frame <= 0 ? -1e6f : float(e.key->frame);
                x = {now, c.weight, e.at, at_once ? 0.0f : float(e.key->fade), start, e.key->speed, ++order};
            }
        }
    }
    std::vector<std::pair<float, FaceClip>> live;
    for (const auto& [clip, x] : entries) {
        const float w = x.Weight(frame);
        if (w > 0) live.push_back({x.order, {clip, w, x.start, x.speed}});
    }
    std::sort(live.begin(), live.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<FaceClip> clips;
    for (const auto& l : live) clips.push_back(l.second);
    return clips;
}


}  // namespace sif::live
