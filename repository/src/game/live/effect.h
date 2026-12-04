#pragma once
// A playing skill effect (M23 T4, M24 T4): the emitters of an efx::Effect spawning and moving particles by the rules
// traced in M23 T3 and M24 T3 (analysis/202612041123-m24-live-skill-leftovers/ parts 3-4: shapes, the start direction,
// the forces). Effect space is the game's: Y up, metres for the stage effects, display pixels for the Frame effects;
// the origin at the emitter. Time: `frames` at 60 per second; speeds and force strengths are per second (the particle's
// +0x54 time step read as frames / 60, a hypothesis, part 3).

#include <array>
#include <cstdint>
#include <vector>

#include "engine/formats/efx.h"
#include "game/live/face.h"  // live::Xorshift128

namespace sif::live {

using Vec = std::array<float, 3>;

struct Particle {
    int emitter = 0;
    Vec pos{};                   // effect space
    Vec dir{0, 1, 0};            // unit; moves by dir x speed
    float speed = 0;             // units per second
    float age = 0, life = 1;     // frames
    float rotation = 0, spin = 0;  // degrees, degrees per frame (z only)
    std::array<float, 3> size_random{};  // width, height, scale: their records' random factor (-1..1)
    int start_cell = 0;          // sheet mode 0: its random cell
    bool flip_u = false, flip_v = false;
    bool dead = false;           // ended by a plane force (flag 0x400)
    // force state (FUN_004BDE10's nine objects; slots 0, 1, 4, 6, 7)
    float decay = 1, add = 0;    // slot 0: f (1 + e), a
    float gravity = 0, gravity_acc = 0;  // slot 1: the drawn strength; mode 1's growing speed
    float bounce = 1, friction = 1, still = 1;  // slot 4: cumulative factors
    float quake_random = 0, quake_time = 0;     // slot 6
    Vec quake_target{}, quake_done{};
    bool quake_armed = false;
    float wander_random = 0, wander_time = 0;   // slot 7
    std::array<Vec, 4> wander{};
    Vec wander_last{};
    bool wander_armed = false;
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
    // The quad's width and height now: width / height x scale, each its curve (0x101 / 0x102 / 0x100) or its record's
    // value, plus the record's random part with the particle's factor
    static std::array<float, 2> Size(const efx::Emitter& e, const Particle& p);
    static float Draw(const efx::Record& r, Xorshift128& random);  // value + random x (-1..1), % and clamps
    // `base` (the value or a curve's) plus the record's random part for `factor` (-1..1), clamped
    static float Value(const efx::Record& r, float base, float factor);

private:
    struct Emitter {
        Vec origin{}, scale{1, 1, 1};  // the node's position and scale, drawn at the start
        float turn = 0;                // the node's rotation about z, degrees
        float time = 0, wait = 0, acc = 0, pause = 0;
        bool burst = true;  // the next spawn starts a burst: ceil(rate) at once (FUN_004D58C0)
    };
    void Spawn(size_t index, const efx::Emitter& e);
    void Move(Particle& p, const efx::Emitter& e, float frames);
    const efx::Effect* effect_ = nullptr;
    std::vector<Emitter> emitters_;
    std::vector<Particle> particles_;
    Xorshift128 random_;
    bool emitting_ = false;
};

}  // namespace sif::live
