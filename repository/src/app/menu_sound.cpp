#include "app/menu_sound.h"

#include <cmath>
#include <map>
#include <string>

#include "engine/audio/audio_output.h"
#include "engine/audio/cue_sheet.h"
#include "engine/audio/sound_bank.h"
#include "engine/core/log.h"

namespace sif::menu_sound {
namespace {

const Vfs* g_vfs = nullptr;
AudioOutput* g_audio = nullptr;
cri::CueSheet g_sys;
bool g_sys_loaded = false;
std::map<int, cri::Pcm> g_cache;  // decoded on first use
int g_key_stream = -1;            // the stream of the last key sound, for Replace
uint64_t g_key_ns = 0;
bool g_mute = false;
const Table* g_table = &kDefault;  // the current screen's (Scope)
const Table* g_overlay = nullptr;  // an open pop-up's

const cri::Pcm* Load(int cue) {
    if (auto it = g_cache.find(cue); it != g_cache.end()) return &it->second;
    std::string error;
    if (!g_sys_loaded) {
        g_sys_loaded = true;
        if (!cri::LoadCueSheet(*g_vfs, "sys", g_sys, &error)) LogWarn("sound: sys: {}", error);
    }
    cri::Pcm& pcm = g_cache[cue];  // an empty entry also stands for a cue that failed, so it is tried once
    if (!cri::LoadCueMix(*g_vfs, g_sys, cue, 48000, 2, pcm, &error)) LogWarn("sound: cue {}: {}", cue, error);
    // M28 T5: the user heard the menu sounds a bit louder than on the PS4 against the voices; -3 dB. shortcut: the
    // game's own level for its menu sounds (the CRI player's category volume) is not traced; tune by ear if needed
    constexpr float kGain = 0.7f;
    for (int16_t& v : pcm.samples) v = int16_t(float(v) * kGain);
    if (pcm.loop_end) LogInfo("sound: cue {} loops frames {}-{} of {}", cue, pcm.loop_start, pcm.loop_end, pcm.Frames());
    return &pcm;
}

int Start(int cue, int repeats = 1) {
    if (!g_audio || !g_vfs || cue == kNone) return -1;
    LogInfo("sound: cue {}", cue);
    return g_audio->PlaySound(*Load(cue), repeats);
}

}

void Init(const Vfs* vfs, AudioOutput* audio) {
    g_vfs = vfs;
    g_audio = audio;
}

Scope::Scope(const Table& table) : before_(g_table) { g_table = &table; }

Scope::~Scope() {
    g_table = before_;
    g_overlay = nullptr;  // a pop-up still open when its screen ends
}

void Scope::Use(const Table& table) { g_table = &table; }

void Overlay(const Table* table) { g_overlay = table; }

Cue CueOf(SDL_Scancode key) {
    const Table& t = g_overlay ? *g_overlay : *g_table;
    switch (key) {
        case SDL_SCANCODE_UP: case SDL_SCANCODE_DOWN: return t.up_down;
        case SDL_SCANCODE_LEFT: case SDL_SCANCODE_RIGHT: return t.left_right;
        case SDL_SCANCODE_SPACE: case SDL_SCANCODE_RETURN: return t.enter;
        case SDL_SCANCODE_ESCAPE: case SDL_SCANCODE_BACKSPACE: return t.back;
        case SDL_SCANCODE_PAGEUP: return t.l1;
        case SDL_SCANCODE_PAGEDOWN: return t.r1;
        case SDL_SCANCODE_HOME: case SDL_SCANCODE_TAB: return t.l2;
        case SDL_SCANCODE_END: return t.r2;
        case SDL_SCANCODE_Q: return t.square;
        case SDL_SCANCODE_T: return t.triangle;
        default: return kNone;
    }
}

void Key(SDL_Scancode key) {
    const Cue cue = CueOf(key);
    if (g_mute) return;
    if (cue == kNone) {  // a key this screen does not use: silent, and Replace must not cut an older sound
        g_key_stream = -1;
        return;
    }
    g_key_stream = Start(cue);
    g_key_ns = SDL_GetTicksNS();
}

int Play(Cue cue) { return Start(cue); }

int Loop(Cue cue, double seconds) {
    if (!g_audio || !g_vfs || cue == kNone) return -1;
    const cri::Pcm& pcm = *Load(cue);
    if (pcm.loop_end > pcm.loop_start && pcm.rate) {  // its own loop points (M30 T5): the start, then the body repeated
        const size_t ch = size_t(pcm.channels), body = pcm.loop_end - pcm.loop_start;
        cri::Pcm looped{pcm.rate, pcm.channels, {pcm.samples.begin(), pcm.samples.begin() + ptrdiff_t(pcm.loop_end * ch)}};
        const size_t want = size_t(seconds * pcm.rate) + body;
        while (looped.Frames() < want) {
            looped.samples.insert(looped.samples.end(), pcm.samples.begin() + ptrdiff_t(pcm.loop_start * ch),
                                  pcm.samples.begin() + ptrdiff_t(pcm.loop_end * ch));
        }
        LogInfo("sound: cue {} (looping)", int(cue));
        return g_audio->PlaySound(looped);
    }
    const double length = pcm.rate ? double(pcm.Frames()) / pcm.rate : 0;
    return Start(cue, length > 0 ? int(std::ceil(seconds / length)) + 1 : 1);
}

void Stop(int stream) {
    if (g_audio && stream >= 0) g_audio->StopSound(stream);
}

Cue RankCue(int rank) {
    static constexpr Cue kRank[7] = {Cue(23038), Cue(23038), Cue(23038), Cue(23037), Cue(23036), Cue(23035), Cue(23034)};
    return rank >= 0 && rank < 7 ? kRank[rank] : kNone;
}

namespace {
constexpr int kClass[20] = {1, 0, 0, 1, 0, 2, 0, 0, 0, 1, 0, 0, 1, 0, 0, 1, 2, 1, 1, 1};  // 0x5F41D0, by member index
}

Cue Arrival(int member_index) {
    return member_index >= 0 && member_index < 20 ? Cue(kArrival + kClass[member_index]) : kNone;  // 0x5F4220
}

Cue DayNight(bool was_night, int hour, int member_index) {
    static constexpr Cue kNight[3] = {Cue(23099), Cue(23098), Cue(23099)};                         // 0x5F433C
    const bool night = hour < 6 || hour >= 18;
    if (night == was_night) return kNone;
    if (!night) return kDay;
    return member_index >= 0 && member_index < 20 ? kNight[kClass[member_index]] : kNone;
}

void Mute(bool mute) { g_mute = mute; }

void Replace(Cue cue) {
    // only the key pressed just now (the screen handles it in the same frame); an older stream may hold another sound
    if (g_audio && g_key_stream >= 0 && SDL_GetTicksNS() - g_key_ns < 100'000'000) g_audio->StopSound(g_key_stream);
    g_key_stream = -1;
    Start(cue);
}

}
