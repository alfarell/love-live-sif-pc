#include "game/live/effect.h"

#include <algorithm>
#include <cmath>

namespace sif::live {
namespace {

constexpr float kPi = 3.14159265f, kDeg = kPi / 180;

Vec Add(const Vec& a, const Vec& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
Vec Sub(const Vec& a, const Vec& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
Vec Mul(const Vec& a, float s) { return {a[0] * s, a[1] * s, a[2] * s}; }
float Dot(const Vec& a, const Vec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
float Length(const Vec& a) { return std::sqrt(Dot(a, a)); }
Vec Normal(const Vec& a) {
    const float l = Length(a);
    return l > 0 ? Mul(a, 1 / l) : Vec{};
}
// a curve's value at `t` if the emitter has it, else `fallback`
float CurveOr(const efx::Emitter& e, uint32_t target, float t, float fallback) {
    const efx::Curve* c = e.Find(target);
    return c ? c->At(t) : fallback;
}
// Catmull-Rom between b and c (FUN_0049CBF0: Hermite basis, tangents (next - previous) x 0.5)
Vec CatmullRom(const std::array<Vec, 4>& p, float t) {
    const float t2 = t * t, t3 = t2 * t;
    const float h00 = 2 * t3 - 3 * t2 + 1, h01 = 3 * t2 - 2 * t3, h10 = t3 - 2 * t2 + t, h11 = t3 - t2;
    Vec out;
    for (size_t i = 0; i < 3; ++i) {
        out[i] = h00 * p[1][i] + h01 * p[2][i] + h10 * 0.5f * (p[2][i] - p[0][i]) + h11 * 0.5f * (p[3][i] - p[1][i]);
    }
    return out;
}

}  // namespace

float EffectPlayer::Value(const efx::Record& r, float base, float factor) {
    float v = base;
    if (r.random != 0) v += r.percent ? base * r.random * factor / 100 : r.random * factor;
    if (r.has_min) v = std::max(v, r.min);
    if (r.has_max) v = std::min(v, r.max);
    return v;
}

float EffectPlayer::Draw(const efx::Record& r, Xorshift128& random) {
    return Value(r, r.value, r.random != 0 ? random.Next() * 2 - 1 : 0);
}

std::array<float, 2> EffectPlayer::Size(const efx::Emitter& e, const Particle& p) {
    const float t = p.age / p.life;
    const float scale = Value(e.scale, CurveOr(e, 0x100, t, e.scale.value), p.size_random[2]);
    return {Value(e.width, CurveOr(e, 0x101, t, e.width.value), p.size_random[0]) * scale,
            Value(e.height, CurveOr(e, 0x102, t, e.height.value), p.size_random[1]) * scale};
}

void EffectPlayer::Start(const efx::Effect* effect, uint32_t seed) {
    effect_ = effect;
    particles_.clear();
    emitters_.assign(effect ? effect->emitters.size() : 0, {});
    random_ = {};
    random_.w ^= seed;
    emitting_ = effect != nullptr;
    for (size_t i = 0; i < emitters_.size(); ++i) {
        const efx::Emitter& e = effect->emitters[i];
        Emitter& s = emitters_[i];
        s.wait = Draw(e.delay, random_);
        for (size_t k = 0; k < 3; ++k) {
            if (e.node_flags & 1) s.origin[k] = Draw(e.node_position[k], random_);
            if (e.node_flags & 4) s.scale[k] = Draw(e.node_scale[k], random_);
        }
        // shortcut: only the rotation about z (the skill effects turn no other axis; the game's Euler order is not read)
        if (e.node_flags & 2) s.turn = Draw(e.node_rotation[2], random_);
    }
}

// FUN_004D7CF0 (M24 T3 part 4): the shape's point, then the start velocity
void EffectPlayer::Spawn(size_t index, const efx::Emitter& e) {
    Particle p;
    p.emitter = int(index);
    const auto u = [&] { return random_.Next(); };
    const float fill = e.fill / 100;
    const auto radial = [&] { return std::sqrt(fill + (1 - fill) * u()); };  // the hollow part stays empty
    // the flat shapes' two in-plane values -> 0 YZ, 1 XZ, 2 XY
    const auto place = [&](float a, float b, float normal) {
        p.pos = e.axis == 0 ? Vec{normal, a, b} : e.axis == 1 ? Vec{a, normal, b} : Vec{a, b, normal};
    };
    const auto ring = [&](float& a, float& b) {
        const float angle = (e.angles[0] + (e.angles[1] - e.angles[0]) * u()) * kDeg, r = e.radius * radial();
        a = r * std::cos(angle), b = r * std::sin(angle);
    };
    switch (e.shape) {
    case 1:
    case 7: {  // shortcut: shape 7's arc steps spawn as the ring (3 emitters, none in a skill effect)
        float a = 0, b = 0;
        ring(a, b);
        place(a, b, 0);
        break;
    }
    case 2: {  // the azimuth range, and the polar angle from +Y between the latitudes, uniform on the sphere
        const float azimuth = (e.angles[0] + (e.angles[1] - e.angles[0]) * u()) * kDeg;
        const float c0 = std::cos(e.latitude[0] * kDeg), c1 = std::cos(e.latitude[1] * kDeg);
        const float polar = e.latitude[1] - e.latitude[0] >= 180 ? std::acos(1 - 2 * u()) : std::acos(c1 - u() * (c1 - c0));
        const float r = e.radius * radial(), s = std::sin(polar);
        p.pos = {r * s * std::sin(azimuth), r * std::cos(polar), r * s * std::cos(azimuth)};
        break;
    }
    case 3: {  // a random axis takes the edge value +-0.5 (fill + (1 - fill) u), the others u - 0.5
        const size_t edge = std::min<size_t>(2, size_t(u() * 3));
        for (size_t i = 0; i < 3; ++i) p.pos[i] = (u() - 0.5f) * e.box[i];
        p.pos[edge] = (u() < 0.5f ? 0.5f : -0.5f) * (fill + (1 - fill) * u()) * e.box[edge];
        break;
    }
    case 4: {  // the ring plus u x length along the plane's normal
        float a = 0, b = 0;
        ring(a, b);
        place(a, b, u() * e.box[1]);
        break;
    }
    case 5: {  // a rectangle's rim: one value takes the edge value, the other u - 0.5
        float a = u() - 0.5f, b = (u() < 0.5f ? 0.5f : -0.5f) * (fill + (1 - fill) * u());
        if (u() < 0.5f) std::swap(a, b);
        place(b * e.box[0], a * e.box[1], 0);
        break;
    }
    case 9:
    case 10: {  // along the axis, from the pivot; shortcut: shape 10's steps spawn as shape 9 (2 emitters)
        p.pos = {};
        p.pos[size_t(std::clamp(e.axis, 0, 2))] = e.radius * (fill + (1 - fill) * u() - e.pivot);
        break;
    }
    default:  // 0 the point; shortcut: the model (6) and preset direction (8) shapes spawn at the origin (5 emitters)
        break;
    }
    // the node's transform: scale, turn about z, move (FUN_004D1D90's matrix; the spawn applies it, then 2D keeps x, y)
    const Emitter& s = emitters_[index];
    const float cz = std::cos(s.turn * kDeg), sz = std::sin(s.turn * kDeg);
    const auto turn = [&](const Vec& a) { return Vec{a[0] * cz - a[1] * sz, a[0] * sz + a[1] * cz, a[2]}; };
    const Vec local = turn({p.pos[0] * s.scale[0], p.pos[1] * s.scale[1], p.pos[2] * s.scale[2]});
    p.pos = Add(local, s.origin);
    if (e.space != 0) p.pos[2] = 0;  // a 2D emitter keeps x and y
    p.life = std::max(1.0f, Draw(e.life, random_));
    // the start velocity: a cone of the drawn tilt around the node's +Y, then the radial speed away from its centre
    const float tilt = Draw(e.cone, random_) * kDeg, spin = u() * 2 * kPi;
    Vec v = Mul(turn({std::sin(tilt) * std::sin(spin), std::cos(tilt), std::sin(tilt) * std::cos(spin)}), Draw(e.speed, random_));
    if (e.radial.value != 0 || e.radial.random != 0) v = Add(v, Mul(Normal(local), Draw(e.radial, random_)));
    p.speed = Length(v);
    if (p.speed > 0) p.dir = Mul(v, 1 / p.speed);
    p.rotation = Draw(e.rotation[2], random_);
    p.spin = Draw(e.spin[2], random_);
    for (float& r : p.size_random) r = u() * 2 - 1;
    const efx::Forces& f = e.forces;
    if (f.Has(0)) p.decay = Draw(f.speed[0], random_) * (1 + Draw(f.speed[2], random_)), p.add = Draw(f.speed[1], random_);
    if (f.Has(1)) p.gravity = Draw(f.gravity, random_);
    p.quake_random = u() * 2 - 1, p.wander_random = u() * 2 - 1;
    const int cells = std::max(1, e.columns) * std::max(1, e.rows);
    p.start_cell = int(u() * float(e.frames.empty() ? cells : int(e.frames.size())));
    p.flip_u = e.flip[0] == 1 || (e.flip[0] == 2 && u() < 0.5f);
    p.flip_v = e.flip[1] == 1 || (e.flip[1] == 2 && u() < 0.5f);
    particles_.push_back(p);
}

// FUN_004DD120 (M24 T3 part 3): the forces, the step, the plane, the position. dt in frames, ds in seconds.
// shortcuts: the forces run in slot order (the game's list order is the same); spin (3), homing (5), slot 8 and the
// scene's wind (wind modes 1 / 2) are not ported (no skill effect uses them)
void EffectPlayer::Move(Particle& p, const efx::Emitter& e, float dt) {
    const efx::Forces& f = e.forces;
    const float ds = dt / 60, t = p.age / p.life;
    Vec disp{};
    if (f.Has(0)) p.speed = p.speed * std::pow(p.decay, dt) + p.add * dt;  // the speed change (FUN_004BF940)
    if (f.Has(1)) {  // gravity (FUN_004BFC30); the gravity_force curve replaces the strength
        const float s = CurveOr(e, 0x118, t, p.gravity);
        if (!f.gravity_offset) {
            const Vec v = Add(Mul(p.dir, p.speed), Mul(Normal(f.gravity_dir), s * ds));
            p.speed = Length(v);
            if (p.speed > 1e-5f) p.dir = Mul(v, 1 / p.speed);
        } else {
            p.gravity_acc += s * ds;
            disp = Add(disp, Mul(f.gravity_dir, p.gravity_acc * dt));
        }
    }
    if (f.Has(2)) disp = Add(disp, Mul(Normal(f.wind_dir), CurveOr(e, 0x119, t, f.wind) * ds));  // wind (FUN_004BFDE0)
    if (f.Has(6) && f.quake_period > 0) {  // quake (FUN_004C1D20): a random jump each period, now or spread over the next
        p.quake_time += dt;
        if (f.quake_spread && p.quake_armed) {  // shortcut: spread linearly (the quakeinterp curve is not applied)
            const Vec now = Mul(p.quake_target, std::min(1.0f, p.quake_time / f.quake_period));
            p.pos = Add(p.pos, Sub(now, p.quake_done));
            p.quake_done = now;
        }
        if (p.quake_time >= f.quake_period) {
            p.quake_time = 0;
            const float s = Value(f.quake, CurveOr(e, 0x11D, t, f.quake.value), p.quake_random) / 60;
            Vec jump;
            for (size_t i = 0; i < 3; ++i) jump[i] = s * f.quake_axis[i] * (random_.Next() * 2 - 1);
            if (f.quake_spread) p.quake_target = jump, p.quake_done = {}, p.quake_armed = true;
            else p.pos = Add(p.pos, jump);
        }
    }
    if (f.Has(7) && f.wander_period > 0) {  // the random force (FUN_004C2140): a Catmull-Rom wander through random points
        const auto point = [&] {
            const float s = Value(f.wander, CurveOr(e, 0x11F, t, f.wander.value), p.wander_random) / 60;
            Vec q;
            for (size_t i = 0; i < 3; ++i) q[i] = s * f.wander_axis[i] * (random_.Next() * 2 - 1);
            return q;
        };
        p.wander_time += dt;
        if (!p.wander_armed) p.wander = {point(), Vec{}, point(), point()}, p.wander_last = {}, p.wander_armed = true;
        const Vec now = CatmullRom(p.wander, std::min(1.0f, p.wander_time / f.wander_period));
        disp = Add(disp, Sub(now, p.wander_last));
        p.wander_last = now;
        if (p.wander_time >= f.wander_period) {
            p.wander_time = 0;
            p.wander = {p.wander[1], p.wander[2], p.wander[3], point()};
        }
    }
    Vec step = Add(Mul(p.dir, p.speed * ds), disp);
    if (f.Has(4)) {  // the plane (FUN_004C0FD0), after the move: reflect a step that crosses it
        const float sx = std::sin(f.plane_angles[0] * kDeg), cx = std::cos(f.plane_angles[0] * kDeg);
        const float sy = std::sin(f.plane_angles[1] * kDeg), cy = std::cos(f.plane_angles[1] * kDeg);
        const float sz = std::sin(f.plane_angles[2] * kDeg), cz = std::cos(f.plane_angles[2] * kDeg);
        const Vec n{sy * sx * cz - cx * sz, cx * cz + sy * sx * sz, sx * cy};  // the rotation's Y row (FUN_004C0CB0)
        if (Dot(n, step) < 0 && Dot(n, Add(p.pos, step)) < Dot(n, f.plane_point)) {
            if (p.still > 1e-5f) {
                const Vec r = Sub(step, Mul(n, 2 * Dot(n, step)));
                p.bounce *= f.bounce, p.friction *= f.friction;
                const Vec along = Mul(n, Dot(r, n));
                const Vec out = Add(Mul(along, p.bounce), Mul(Sub(r, along), p.friction));
                const float before = Length(step), after = Length(out);
                if (after <= 1e-5f) {
                    p.speed = 0;
                } else {
                    const float ratio = before > 0 ? after / before : 0;
                    p.dir = Mul(out, 1 / after);
                    p.speed = after * ratio * 60;  // as the game: |new step| x ratio / (1/60)
                    p.still *= ratio;
                }
                step = out;
            } else {
                step = {};
            }
            if (f.plane_flags & 0x400) p.dead = true;
        }
    }
    p.pos = Add(p.pos, step);
}

void EffectPlayer::Step(float frames, float progress, bool emitting) {
    if (!effect_) return;
    emitting_ = emitting;
    for (Particle& p : particles_) {
        Move(p, effect_->emitters[size_t(p.emitter)], frames);
        p.age += frames;
        p.rotation += p.spin * frames;
    }
    std::erase_if(particles_, [](const Particle& p) { return p.dead || p.age >= p.life; });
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
        if (s.pause > 0) {  // the pause after a spawn (record +0x110)
            s.pause -= frames;
            continue;
        }
        const efx::Curve* ejection = e.Find(0x000);
        // FUN_004D58C0: count / (interval + 1) per frame, x the ejection curve; a burst starts with ceil(rate)
        const float rate = std::max(0.0f, e.count.value) / (std::max(0.0f, e.interval.value) + 1) *
                           (ejection ? ejection->At(progress) : 1.0f);
        if (s.burst) s.acc = std::ceil(rate) - rate * frames, s.burst = false;
        s.acc += rate * frames;
        bool spawned = false;
        for (; s.acc >= 1 && particles_.size() < 4000; s.acc -= 1) Spawn(i, e), spawned = true;
        if (spawned && (e.pause.value != 0 || e.pause.random != 0)) s.pause = Draw(e.pause, random_), s.burst = true;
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
