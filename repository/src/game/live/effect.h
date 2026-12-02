#pragma once
// A playing skill effect (M23 T4): the emitters of an efx::Effect spawning and moving particles by the rules traced in
// M23 T3 (analysis/202612011637-m23-live-camera-and-effects/). Effect space is the game's: Y up, metres (hypothesis,
// T3 part 7: the Shower boxes are 15-16 wide, speeds read as metres per second), the origin at the member.

#include <array>
#include <cstdint>
#include <vector>

#include "engine/formats/efx.h"
#include "game/live/face.h"  // live::Xorshift128

namespace sif::live {

struct Particle {
    int emitter = 0;
    std::array<float, 3> pos{};  // effect space
    float speed = 0;             // along +Y, the emitter's direction (shortcut: the cone is not applied)
    float age = 0, life = 1;     // frames
    float rotation = 0, spin = 0;  // degrees, degrees per frame (z only)
    int start_cell = 0;          // sheet mode 0: its random cell
    bool flip_u = false, flip_v = false;
};

class EffectPlayer {
public:
    void Start(const efx::Effect* effect, uint32_t seed);
    // `frames` at 60 per second; `progress` 0-1 over the skill (drives group-0 curves such as ejection);
    // `emitting` false once the skill is over (the particles live on)
    void Step(float frames, float progress, bool emitting);
    bool Done() const { return !effect_ || (!emitting_ && particles_.empty()); }
    const std::vector<Particle>& Particles() const { return particles_; }
    const efx::Effect* Effect() const { return effect_; }
    // The sheet cell a particle shows now (FUN_004DD120: modes 0 random, 1 over life, 2 loop, 3 once, 4 loop)
    static int Cell(const efx::Emitter& e, const Particle& p);
    static float Draw(const efx::Record& r, Xorshift128& random);  // value + random x (-1..1), % and clamps

private:
    struct Emitter {
        float time = 0, wait = 0, acc = 0;
    };
    void Spawn(size_t index, const efx::Emitter& e);
    const efx::Effect* effect_ = nullptr;
    std::vector<Emitter> emitters_;
    std::vector<Particle> particles_;
    Xorshift128 random_;
    bool emitting_ = false;
};

}  // namespace sif::live
