#include "game/live/song.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <vector>

#include "engine/audio/sound_bank.h"
#include "engine/formats/blbn.h"
#include "game/save/save.h"

namespace sif::live {
namespace {

bool Fail(std::string* error, std::string text) {
    if (error) *error = std::move(text);
    return false;
}

template <class T> T At(std::span<const uint8_t> d, size_t off) {
    T v;
    std::memcpy(&v, &d[off], sizeof(T));
    return v;
}

bool ReadTable(const Vfs& vfs, const char* path, const char* symbol, std::vector<uint8_t>& file,
               std::span<const uint8_t>& out, std::string* error) {
    std::vector<blbn::Symbol> symbols;
    if (!vfs.Read(path, file, error) || !blbn::Parse(file, symbols, error)) return false;
    const blbn::Symbol* s = blbn::Find(symbols, symbol);
    if (!s) return Fail(error, std::string(path) + " has no " + symbol);
    out = s->data;
    return true;
}

}

bool LoadWindows(const Vfs& vfs, WindowSet& out, std::string* error) {
    std::vector<uint8_t> file;
    std::vector<blbn::Symbol> symbols;
    if (!vfs.Read("common/common.pac/live_common.pac/live_params.bin", file, error) || !blbn::Parse(file, symbols, error)) {
        return false;
    }
    const blbn::Symbol* range = blbn::Find(symbols, "s_EvaluateRangeDatas");
    if (!range) return Fail(error, "live_params.bin has no s_EvaluateRangeDatas");
    return WindowsFromTable(range->data, out, error);
}

bool LoadScoreRules(const Vfs& vfs, int id, int variant, ScoreRules& out, std::string* error) {
    std::vector<uint8_t> params_file, datas_file;
    std::span<const uint8_t> param, datas;
    if (!ReadTable(vfs, "common/common.pac/live_common.pac/live_params.bin", "s_CommonParam", params_file, param, error) ||
        !ReadTable(vfs, "common/common.pac/live_common.pac/live_datas.bin", "s_live_datas", datas_file, datas, error)) {
        return false;
    }
    if (param.size() < 0x150) return Fail(error, "s_CommonParam too short");
    // s_live_datas: 904-byte records keyed by id = song x 1000 + variant; +0x14 = difficulty index 0-8 (eboot 0x945B0)
    constexpr size_t kRecord = 904;
    for (size_t r = 0; r + kRecord <= datas.size(); r += kRecord) {
        if (At<int32_t>(datas, r) != id * 1000 + variant) continue;
        const int level = std::clamp(At<int32_t>(datas, r + 0x14), 0, 8);  // clamped like eboot 0xCA910
        out.difficulty = level;
        for (size_t k = 0; k < out.approach_ms.size(); ++k) out.approach_ms[k] = At<int32_t>(param, (size_t(level) * 5 + k) * 4);
        out.multiplier = At<float>(param, 0xD0 + size_t(level) * 4);
        out.tick_rate = At<float>(param, 0x128);
        out.finale_multiplier = At<float>(param, 0x120);
        out.tick_ms = int(At<float>(param, 0x130) * 1000.0f);
        out.tick_interval_ms = double(At<float>(param, 0x130)) * 1000.0;
        for (size_t k = 0; k < out.rank_rates.size(); ++k) out.rank_rates[k] = At<float>(param, 0x138 + k * 4);
        if (param.size() >= 0x1C4) out.combo_bonus_rate = At<float>(param, 0x1C0) * 0.01;  // 20.0 (eboot 0xAADB0)
        return true;
    }
    return Fail(error, "no s_live_datas record for this chart");
}

bool LoadMusicRecord(const Vfs& vfs, int id, Song& out, std::string* error) {
    std::vector<uint8_t> file;
    std::span<const uint8_t> music;
    if (!ReadTable(vfs, "common/common.pac/live_common.pac/live_datas.bin", "s_music_datas", file, music, error)) return false;
    // s_music_datas: 832-byte records keyed by song id; +0x10 i32 group (0 mu's for ids 10-720, 1 Aqours for
    // 1010-1550, 2 Saint Snow for 1900-1940); +0x104 f32 = the motion frame where the music starts (972 for 0010,
    // 864 for 0020; analysis/202611011121-m5-live-presentation/)
    constexpr size_t kRecord = 832;
    for (size_t r = 0; r + kRecord <= music.size(); r += kRecord) {
        if (At<int32_t>(music, r) != id) continue;
        out.group = At<int32_t>(music, r + 0x10);
        out.dance_start_frame = At<float>(music, r + 0x104);
        out.monitor = At<int32_t>(music, r + 0x124);  // 1-7, 9, 51-53 (shadPS4: 0340 opened monitor_006, 0120 _005)
        return true;
    }
    return Fail(error, "no s_music_datas record for this song");
}

std::string MonitorMoviePath(const Vfs& vfs, int monitor, int stage_model) {
    if (monitor <= 0 || monitor > 999) return {};
    char letter = 0;
    std::vector<uint8_t> file;
    std::span<const uint8_t> stages;
    if (ReadTable(vfs, "common/common.pac/stage_common.pac/stage_datas.bin", "s_stage_datas", file, stages, nullptr)) {
        constexpr size_t kRecord = 0x148;
        for (size_t r = 0; r + kRecord <= stages.size(); r += kRecord) {
            const int id = At<int32_t>(stages, r), model = At<int32_t>(stages, r + 4);
            if (model != stage_model || id <= 0 || id >= 300) continue;  // the 3xx variants reuse 1xx models
            if (const uint8_t b = stages[r + 0x2F]) letter = char('a' + b);
            break;
        }
    }
    char path[48];
    if (letter) {
        std::snprintf(path, sizeof(path), "movie/monitor_%03d_%c.usm", monitor, letter);
    } else {
        std::snprintf(path, sizeof(path), "movie/monitor_%03d.usm", monitor);
    }
    return path;
}

bool LoadIntervalShots(const Vfs& vfs, int stage_model, std::array<IntervalShot, 5>& out, std::string* error) {
    std::vector<uint8_t> file;
    std::span<const uint8_t> stages;
    if (!ReadTable(vfs, "common/common.pac/stage_common.pac/stage_datas.bin", "s_stage_datas", file, stages, error)) return false;
    constexpr size_t kRecord = 0x148, kShots = 0x44, kShot = 0x34;
    for (size_t r = 0; r + kRecord <= stages.size(); r += kRecord) {
        const int id = At<int32_t>(stages, r), model = At<int32_t>(stages, r + 4);
        if (model != stage_model || id <= 0 || id >= 300) continue;
        for (size_t k = 0; k < out.size(); ++k) {
            const size_t at = r + kShots + k * kShot;
            const auto f = [&](size_t i) { return At<float>(stages, at + 4 * i); };
            out[k] = {{f(0), f(1), f(2)}, {f(3), f(4), f(5)}, f(6), {f(7), f(8), f(9)}, {f(10), f(11), f(12)}};
        }
        return true;
    }
    return Fail(error, "no s_stage_datas record for stage " + std::to_string(stage_model));
}

bool LoadStageList(const Vfs& vfs, int language, std::vector<StageInfo>& out, std::string* error) {
    out.clear();
    std::vector<uint8_t> file;
    std::span<const uint8_t> stages;
    if (!ReadTable(vfs, "common/common.pac/stage_common.pac/stage_datas.bin", "s_stage_datas", file, stages, error)) return false;
    constexpr size_t kRecord = 0x148;  // 42 records: ids 1-9, 11-19, 102-104, 101, 108, 106, 107, 105, 109-112, 3xx
    for (size_t r = 0; r + kRecord <= stages.size(); r += kRecord) {
        StageInfo s{At<int32_t>(stages, r), At<int32_t>(stages, r + 4), {}, At<int32_t>(stages, r + 0x28), stages[r + 0x2E] != 0};
        char folder[32];
        std::snprintf(folder, sizeof(folder), "stage/st%03d.pac", s.model);
        if (s.id <= 0 || s.id >= 300 || !vfs.Exists(folder)) continue;
        const uint64_t at = At<uint64_t>(stages, r + 8 + 8 * size_t(std::clamp(language, 0, 3)));
        if (at < file.size()) {
            const char* t = reinterpret_cast<const char*>(&file[size_t(at)]);
            s.name = std::string(t, strnlen(t, file.size() - size_t(at)));
        }
        out.push_back(std::move(s));
    }
    if (out.empty()) return Fail(error, "no stages in the dump");
    return true;
}

namespace sort {
uint32_t Filters(int mode) { return mode == 1 ? 0x3FF8038Cu : 0x7FC7Cu; }
uint32_t Units(int mode) { return mode == 1 ? 0x380u : 0x70u; }
uint32_t Members(int mode) { return mode == 1 ? 0x3FF80000u : 0x7FC00u; }

int MemberIndex(int member) {
    if (member >= 1 && member <= 9) return member - 1;
    if (member >= 11 && member <= 19) return member - 2;
    if (member == 21 || member == 22) return member - 3;
    return -1;
}

bool Passes(const SongInfo& song, uint32_t bits, int mode) {
    bits &= Filters(mode);
    if (bits == 0) return true;
    const size_t singers = song.members.size();
    if (((bits & kNine) && singers == 9) || ((bits & kSolo) && singers == 1)) return true;
    // the subunit bits by +0x14: Printemps 1, lily white 3, BiBi 2; CYaRon! 7, AZALEA 8, Guilty Kiss 9
    constexpr std::array<int, 6> kUnits{1, 3, 2, 7, 8, 9};
    for (int b = 4; b <= 9; ++b) {
        if ((bits >> b & 1) && song.unit == kUnits[size_t(b - 4)]) return true;
    }
    for (const int m : song.members) {
        const int i = MemberIndex(m);
        if (i >= 0 && (bits >> (10 + i) & 1)) return true;
    }
    return false;
}

void Apply(std::vector<SongInfo>& songs, uint32_t bits, int mode) {
    std::erase_if(songs, [&](const SongInfo& s) { return !Passes(s, bits, mode); });
    if (!(bits & kAlphabetical)) return;
    const auto key = [](const std::string& t) {
        std::string k = t;
        for (char& c : k) c = char(std::tolower(static_cast<unsigned char>(c)));
        return k;
    };
    std::stable_sort(songs.begin(), songs.end(), [&](const SongInfo& a, const SongInfo& b) { return key(a.title) < key(b.title); });
}
}  // namespace sort

int UnlockNextStage(save::SaveData& save, const std::vector<StageInfo>& stages, const std::string& played) {
    int model = 0;
    if (std::sscanf(played.c_str(), "st%d", &model) != 1) return 0;
    const auto it = std::find_if(stages.begin(), stages.end(), [&](const StageInfo& s) { return s.model == model; });
    if (it == stages.end()) return 0;
    for (auto s = it + 1; s != stages.end(); ++s) {
        if (s->group == it->group && save::StageLocked(save, s->id, s->locked)) {
            save::Mark(save, "stage_open", s->id);
            return s->id;
        }
    }
    return 0;
}

bool LoadDressList(const Vfs& vfs, int language, std::vector<DressInfo>& out, std::string* error) {
    out.clear();
    std::vector<uint8_t> file;
    std::span<const uint8_t> dresses;
    if (!ReadTable(vfs, "common/common.pac/dress.pac/dress_data.bin", "ll3::dress::s_dress_datas", file, dresses, error)) return false;
    constexpr size_t kRecord = 192;  // record 0 is empty (id -1); the table ends where ids stop being costume ids
    for (size_t r = kRecord; r + kRecord <= dresses.size(); r += kRecord) {
        DressInfo d{At<int32_t>(dresses, r), {}};
        if (d.id <= 0 || d.id >= 1000) break;
        const uint64_t at = At<uint64_t>(dresses, r + 8 + 8 * size_t(std::clamp(language, 0, 3)));
        if (at < file.size()) {
            const char* t = reinterpret_cast<const char*>(&file[size_t(at)]);
            d.name = std::string(t, strnlen(t, file.size() - size_t(at)));
        }
        out.push_back(std::move(d));
    }
    if (out.empty()) return Fail(error, "no costumes in dress_data.bin");
    return true;
}

std::string CostumeFolder(int id) {
    char s[16];
    std::snprintf(s, sizeof(s), "d%03d", id);
    return s;
}

std::vector<DressInfo> CostumesFor(const Vfs& vfs, const SongInfo& song, const std::vector<DressInfo>& dresses) {
    const auto everyone_has = [&](int id) {
        char folder[48];
        for (const int m : song.members) {
            std::snprintf(folder, sizeof(folder), "chr/c%02d/d%03d/d%03d.pac", m, id, id);
            if (!vfs.Exists(folder)) return false;
        }
        return !song.members.empty();
    };
    std::vector<DressInfo> out;
    if (everyone_has(0)) out.push_back({0, "School Uniform"});
    for (const DressInfo& d : dresses) {
        if (everyone_has(d.id)) out.push_back(d);
    }
    return out;
}

std::string PickCostume(const Vfs& vfs, const SongInfo& song, const std::vector<DressInfo>& english_dresses) {
    const std::vector<DressInfo> costumes = CostumesFor(vfs, song, english_dresses);
    for (const DressInfo& d : costumes) {
        if (d.name == song.title) return CostumeFolder(d.id);
    }
    return costumes.empty() ? std::string() : CostumeFolder(costumes.front().id);
}

bool LoadSongList(const Vfs& vfs, int language, std::vector<SongInfo>& out, std::string* error) {
    out.clear();
    std::vector<uint8_t> file;
    std::span<const uint8_t> music, charts;
    if (!ReadTable(vfs, "common/common.pac/live_common.pac/live_datas.bin", "s_music_datas", file, music, error)) return false;
    std::vector<uint8_t> file2;
    if (!ReadTable(vfs, "common/common.pac/live_common.pac/live_datas.bin", "s_live_datas", file2, charts, error)) return false;
    constexpr size_t kMusic = 832, kChart = 904;
    for (size_t r = 0; r + kMusic <= music.size(); r += kMusic) {
        SongInfo s;
        s.id = At<int32_t>(music, r);
        char folder[32];
        std::snprintf(folder, sizeof(folder), "live/%04d/%04d.pac", s.id, s.id);
        if (s.id <= 0 || !vfs.Exists(folder)) continue;  // not in this dump (e.g. DLC not installed)
        // title pointers are file offsets into live_datas.bin
        const auto text = [&](size_t field) {
            const uint64_t at = At<uint64_t>(music, r + field + 8 * size_t(std::clamp(language, 0, 3)));
            if (at >= file.size()) return std::string();
            const char* t = reinterpret_cast<const char*>(&file[size_t(at)]);
            return std::string(t, strnlen(t, file.size() - size_t(at)));
        };
        s.title = text(0x48);
        s.group = At<int32_t>(music, r + 0x10);
        s.unit = At<int32_t>(music, r + 0x14);
        for (int k = 0, n = std::clamp(At<int32_t>(music, r + 0x18), 0, 11); k < n; ++k) {
            s.members.push_back(At<int32_t>(music, r + 0x1C + 4 * size_t(k)));
        }
        // the game's setup screen formats "%s\n%s\n%s" from these three fields (eboot 0x16D960)
        s.credits = text(0xD0) + "\n" + text(0x90) + "\n" + text(0xB0);
        for (size_t c = 0; c + kChart <= charts.size(); c += kChart) {
            if (At<int32_t>(charts, c + 4) != s.id) continue;
            const int index = At<int32_t>(charts, c + 0x14);
            if (index >= 0 && index < 9) s.stars[size_t(index)] = At<int32_t>(charts, c + 0x18);
        }
        out.push_back(std::move(s));
    }
    return true;
}

bool LoadSong(const Vfs& vfs, int id, int variant, Song& out, std::string* error) {
    out = {};
    out.id = id;
    out.variant = variant;
    char folder[64];
    std::snprintf(folder, sizeof(folder), "live/%04d/%04d.pac/score.pac", id, id);
    std::vector<pac::ArcEntry> entries;
    if (!vfs.List(folder, entries, error)) return false;
    const std::string prefix = ChartPrefix(id, variant);
    for (const pac::ArcEntry& e : entries) {
        if (e.name.starts_with(prefix) && e.name.ends_with("_ch1.scd")) out.chart_name = e.name;
    }
    if (out.chart_name.empty()) return Fail(error, "no chart " + prefix + "*_ch1.scd in " + folder);
    std::vector<uint8_t> scor;
    if (!vfs.Read(std::string(folder) + "/" + out.chart_name, scor, error) || !ParseChart(scor, out.chart, error)) return false;
    // channels 2-4: the extra notes of the three phases (the game plays them: song 0340 Normal counts 167 + 27);
    // channel 5: the phase and finale times. A chart without them plays channel 1 alone.
    const std::string stem = out.chart_name.substr(0, out.chart_name.size() - 8);  // without "_ch1.scd"
    const auto has = [&](const std::string& name) {
        return std::any_of(entries.begin(), entries.end(), [&](const pac::ArcEntry& e) { return e.name == name; });
    };
    for (int ch = 2; ch <= 5; ++ch) {
        const std::string name = stem + "_ch" + std::to_string(ch) + ".scd";
        if (!has(name)) continue;
        Chart extra;
        if (!vfs.Read(std::string(folder) + "/" + name, scor, error)) return false;
        if (ch == 5) {
            if (!ParseTimeline(scor, out.chart, error)) return false;
            continue;
        }
        if (!ParseChart(scor, extra, error)) return false;
        for (Note n : extra.notes) {
            n.channel = ch;
            out.chart.notes.push_back(n);
        }
    }
    MarkIcons(out.chart);
    out.chart.home = IsHomeVariant(variant);
    return LoadWindows(vfs, out.windows, error) && LoadScoreRules(vfs, id, variant, out.rules, error) &&
           LoadMusicRecord(vfs, id, out, error);
}

bool LoadSongMusic(const Vfs& vfs, Song& song, cri::Pcm& out, std::string* error) {
    cri::CueSheet music;
    cri::Wave wave;
    if (!cri::LoadCueSheet(vfs, "music", music, error) || !music.FindWaveById(song.id, wave, error)) return false;
    song.title = std::string(music.CueNameById(song.id));
    return cri::LoadWave(vfs, music, wave, out, error);
}

}
