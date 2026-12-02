#include "game/live/effect.h"

#include <algorithm>
#include <cmath>

namespace sif::live {

float EffectPlayer::Draw(const efx::Record& r, Xorshift128& random) {
    float v = r.value;
    if (r.random != 0) {
        const float u = random.Next() * 2 - 1;
        v += r.percent ? r.value * r.random * u / 100 : r.random * u;
    }
    if (r.has_min) v = std::max(v, r.min);
    if (r.has_max) v = std::min(v, r.max);
    return v;
}

void EffectPlayer::Start(const efx::Effect* effect, uint32_t seed) {
    effect_ = effect;
    particles_.clear();
    emitters_.assign(effect ? effect->emitters.size() : 0, {});
    random_ = {};
    random_.w ^= seed;
    emitting_ = effect != nullptr;
    for (size_t i = 0; i < emitters_.size(); ++i) emitters_[i].wait = Draw(effect->emitters[i].delay, random_);
}

void EffectPlayer::Spawn(size_t index, const efx::Emitter& e) {
    Particle p;
    p.emitter = int(index);
    const auto u = [&] { return random_.Next(); };
    switch (e.shape) {
    case 3:  // a box, (u - 0.5) x size per axis (shortcut: the hollow fill is not applied)
        for (size_t a = 0; a < 3; ++a) p.pos[a] = (u() - 0.5f) * e.box[a];
        break;
    case 1: {  // a ring / disc, radius x sqrt(fill + (1 - fill) u); shortcut: full circle, in the X-Z plane
        const float angle = u() * 6.2831853f, fill = e.fill / 100;
        const float r = e.radius * std::sqrt(fill + (1 - fill) * u());
        p.pos = {r * std::cos(angle), 0, r * std::sin(angle)};
        break;
    }
    case 2: {  // a sphere surface; shortcut: the latitude range is not applied
        const float z = u() * 2 - 1, angle = u() * 6.2831853f, s = std::sqrt(1 - z * z);
        p.pos = {e.radius * s * std::cos(angle), e.radius * z, e.radius * s * std::sin(angle)};
        break;
    }
    case 9:
    case 10:  // a line along axis +0x180; shortcut: centred, random (shape 10's steps are not applied)
        p.pos[size_t(std::clamp(e.axis, 0, 2))] = (u() - 0.5f) * e.radius;
        break;
    default:  // 0 a point; shortcut: the model shapes (5, 6) and step patterns (7, 8) spawn at the origin
        break;
    }
    p.life = std::max(1.0f, Draw(e.life, random_));
    p.speed = Draw(e.speed, random_) / 60;  // metres per second -> per frame (hypothesis, T4 part 2)
    p.rotation = Draw(e.rotation[2], random_);
    p.spin = Draw(e.spin[2], random_);
    const int cells = std::max(1, e.columns) * std::max(1, e.rows);
    p.start_cell = int(u() * float(e.frames.empty() ? cells : int(e.frames.size())));
    p.flip_u = e.flip[0] == 1 || (e.flip[0] == 2 && u() < 0.5f);
    p.flip_v = e.flip[1] == 1 || (e.flip[1] == 2 && u() < 0.5f);
    particles_.push_back(p);
}

void EffectPlayer::Step(float frames, float progress, bool emitting) {
    if (!effect_) return;
    emitting_ = emitting;
    for (Particle& p : particles_) {
        p.age += frames;
        p.pos[1] += p.speed * frames;  // the emitter's direction, +Y; shortcut: forces are not applied (T3 part 8)
        p.rotation += p.spin * frames;
    }
    std::erase_if(particles_, [](const Particle& p) { return p.age >= p.life; });
    if (!emitting) return;
    for (size_t i = 0; i < emitters_.size(); ++i) {
        const efx::Emitter& e = effect_->emitters[i];
        Emitter& s = emitters_[i];
        if (s.wait > 0) {
            s.wait -= frames;
            continue;
        }
        const float duration = e.duration.value;  // 0 = until the skill ends (FUN_004D74A0)
        if (duration > 0 && s.time >= std::max(1.0f, duration)) continue;
        s.time += frames;
        const efx::Curve* ejection = e.Find(0x000);
        // FUN_004D58C0: count / (interval + 1) per frame, x the ejection curve; shortcut: the pause is not applied
        const float rate = std::max(0.0f, e.count.value) / (std::max(0.0f, e.interval.value) + 1) *
                           (ejection ? ejection->At(progress) : 1.0f);
        s.acc += rate * frames;
        for (; s.acc >= 1 && particles_.size() < 4000; s.acc -= 1) Spawn(i, e);
    }
}

int EffectPlayer::Cell(const efx::Emitter& e, const Particle& p) {
    const int cells = std::max(1, e.columns) * std::max(1, e.rows);
    const int count = e.frames.empty() ? cells : int(e.frames.size());
    int frame = 0;
    switch (e.sheet_mode) {
    case 0: frame = p.start_cell; break;
    case 1: frame = std::min(count - 1, int(float(count) * p.age / p.life)); break;
    case 2:
    case 4: frame = int(float(e.sheet_fps) * p.age / 60) % std::max(1, count); break;  // 4: shortcut, no random jumps
    case 3: frame = std::min(count - 1, int(float(e.sheet_fps) * p.age / 60)); break;
    default: break;
    }
    return e.frames.empty() ? frame : e.frames[size_t(std::clamp(frame, 0, count - 1))];
}

}  // namespace sif::live
