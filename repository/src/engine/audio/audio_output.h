#pragma once
// Audio output on SDL3: one PCM voice fed from the device callback, a fed-frames counter (the basis of M4's master
// clock), and the device buffer size actually granted, logged as output latency.

#include <array>
#include <atomic>
#include <vector>
#include <cstdint>
#include <string>

#include "engine/audio/decode.h"

struct SDL_AudioStream;

namespace sif {

class AudioOutput {
public:
    // buffer_frames: requested device buffer (SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES). Needs SDL_INIT_AUDIO.
    bool Open(int buffer_frames, float volume, std::string* error = nullptr);
    void Close();
    void SetVolume(float volume);  // 0..1, at once (the options screen)

    void Play(cri::Pcm pcm);  // replaces the current voice and stops all effects; plays from the start
    bool Playing() const;
    // Sound effects mixed into the voice while it plays (e.g. judgement sounds): up to kEffects at once, the oldest
    // replaced when all are busy. `pcm` must have the voice's rate and channels (cri::LoadCueMix) and outlive its
    // playback or the next StopEffects(). Effects never move the master clock, which counts voice frames only.
    static constexpr size_t kEffects = 8;
    void PlayEffect(const cri::Pcm* pcm);
    void StopEffects();
    // Menu sounds (M27): on a second logical device beside the voice, so they play with or without a voice and never
    // touch it or the master clock; SDL mixes them and converts any rate and channels. The game plays them on their
    // own CRI player at volume 1.0 (analysis 202612061817). Up to kSounds at once; when all are busy the oldest is cut.
    static constexpr size_t kSounds = 4;
    // the stream it plays on, or -1; `repeats` queues the sound that many times back to back (a looping cue)
    int PlaySound(const cri::Pcm& pcm, int repeats = 1);
    void StopSound(int stream);          // cuts that stream's sound (a screen replacing a key's sound)
    bool SoundPlaying() const;
    int64_t FedFrames() const { return fed_frames_.load(); }  // frames of the voice handed to SDL so far

    int DeviceRate() const { return device_rate_; }
    int DeviceBufferFrames() const { return device_frames_; }
    double DeviceLatencyMs() const { return device_rate_ ? 1000.0 * device_frames_ / device_rate_ : 0.0; }

    // Master clock: the voice position (ms) audible at `ticks_ns` (SDL_GetTicksNS time base, as in SDL event
    // timestamps). Built from the last callback: frames fed before it, minus two device periods still to play out,
    // plus the time since the callback. The remaining constant (mixer, driver, speaker) is the user's calibration.
    // Negative before playback starts.
    double PlayheadMs(uint64_t ticks_ns) const;

private:
    static void Callback(void* self, SDL_AudioStream* stream, int additional, int total);

    SDL_AudioStream* stream_ = nullptr;
    uint32_t sound_device_ = 0;  // SDL_AudioDeviceID of the menu sounds' logical device
    std::array<SDL_AudioStream*, kSounds> sounds_{};
    size_t next_sound_ = 0;
    cri::Pcm voice_;
    size_t cursor_ = 0;  // in samples (interleaved)
    struct Effect {
        const cri::Pcm* pcm = nullptr;
        size_t cursor = 0;  // in samples
    };
    std::array<Effect, kEffects> effects_{};  // guarded by the stream lock, like the voice
    size_t next_effect_ = 0;
    std::vector<int16_t> mix_;  // callback scratch
    std::atomic<int64_t> fed_frames_{0};
    // written by the callback, read by PlayheadMs: frames fed before the last callback and its time
    std::atomic<int64_t> clock_frames_{0};
    std::atomic<uint64_t> clock_ns_{0};
    std::atomic<int> clock_rate_{48000};
    int device_rate_ = 0, device_frames_ = 0;
};

}
