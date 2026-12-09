#include "app/menu_sound.h"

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

const cri::Pcm* Load(int cue) {
    if (auto it = g_cache.find(cue); it != g_cache.end()) return &it->second;
    std::string error;
    if (!g_sys_loaded) {
        g_sys_loaded = true;
        if (!cri::LoadCueSheet(*g_vfs, "sys", g_sys, &error)) LogWarn("sound: sys: {}", error);
    }
    cri::Pcm& pcm = g_cache[cue];  // an empty entry also stands for a cue that failed, so it is tried once
    if (!cri::LoadCueMix(*g_vfs, g_sys, cue, 48000, 2, pcm, &error)) LogWarn("sound: cue {}: {}", cue, error);
    return &pcm;
}

int Start(int cue) {
    if (!g_audio || !g_vfs || cue == kNone) return -1;
    LogInfo("sound: cue {}", cue);
    return g_audio->PlaySound(*Load(cue));
}

}

void Init(const Vfs* vfs, AudioOutput* audio) {
    g_vfs = vfs;
    g_audio = audio;
}

void Key(SDL_Scancode key) {
    // the game's default key table (0x5FCBA0): directions, L1/R1, L2/R2 se015; Enter se002; Back se003; the other
    // buttons se004. shortcut: the game plays a key's sound only on screens that use that key; the port plays it on
    // every menu screen, so a key a screen ignores still clicks. Upgrade: screens that ignore keys say so via Replace.
    Cue cue = kNone;
    switch (key) {
        case SDL_SCANCODE_UP: case SDL_SCANCODE_DOWN: case SDL_SCANCODE_LEFT: case SDL_SCANCODE_RIGHT:
        case SDL_SCANCODE_PAGEUP: case SDL_SCANCODE_PAGEDOWN: case SDL_SCANCODE_HOME: case SDL_SCANCODE_END:
            cue = kCursor;
            break;
        case SDL_SCANCODE_SPACE: case SDL_SCANCODE_RETURN: cue = kDecide; break;
        case SDL_SCANCODE_ESCAPE: case SDL_SCANCODE_BACKSPACE: cue = kBack; break;
        case SDL_SCANCODE_Q: cue = kButton; break;
        default: return;
    }
    if (g_mute) return;
    g_key_stream = Start(cue);
    g_key_ns = SDL_GetTicksNS();
}

void Play(Cue cue) { Start(cue); }

void Mute(bool mute) { g_mute = mute; }

void Replace(Cue cue) {
    // only the key pressed just now (the screen handles it in the same frame); an older stream may hold another sound
    if (g_audio && g_key_stream >= 0 && SDL_GetTicksNS() - g_key_ns < 100'000'000) g_audio->StopSound(g_key_stream);
    g_key_stream = -1;
    Start(cue);
}

}
