#include "app/live_screen.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "app/fade.h"
#include "app/input.h"
#include "app/menu_sound.h"
#include "app/result_screen.h"
#include "app/route.h"
#include "app/skill_screen.h"
#include "engine/audio/audio_output.h"
#include "engine/audio/sound_bank.h"
#include "engine/core/log.h"
#include "engine/platform/settings.h"
#include "engine/formats/bscm.h"
#include "engine/formats/btx.h"
#include "engine/formats/efx.h"
#include "engine/formats/blbn.h"
#include "engine/formats/fad.h"
#include "engine/fs/vfs.h"
#include "engine/ui/ui_screen.h"
#include "engine/render/renderer.h"
#include "engine/render/scene_model.h"
#include "engine/video/movie.h"
#include "game/live/effect.h"
#include "game/live/face.h"
#include "game/live/song.h"
#include "game/member/member.h"
#include "game/talk/talk.h"

namespace sif {
namespace {

using live::Grade;
using live::kGrades;
using live::kLanes;

// lanes left to right (lane 0 = note number 55, Hypothesis): A S D F Space J K L ;
constexpr SDL_Scancode kLaneKeys[kLanes] = {SDL_SCANCODE_A,     SDL_SCANCODE_S, SDL_SCANCODE_D, SDL_SCANCODE_F,
                                            SDL_SCANCODE_SPACE, SDL_SCANCODE_J, SDL_SCANCODE_K, SDL_SCANCODE_L,
                                            SDL_SCANCODE_SEMICOLON};

int LaneOf(SDL_Scancode key) {
    for (int i = 0; i < kLanes; ++i) {
        if (kLaneKeys[i] == key) return i;
    }
    return -1;
}

struct Layout {
    float cx = 0, cy = 0, radius = 0, button = 0;
    void Fit(int w, int h) {
        // SIF layout: notes start at a point near the top centre and travel to 9 buttons on a lower half circle
        radius = std::min(float(w) * 0.42f, float(h) * 0.72f);
        cx = float(w) / 2;
        cy = float(h) * 0.18f;
        button = radius * 0.11f;
    }
    void Lane(int lane, float& x, float& y) const {
        const float a = 3.14159265f * (1.0f - float(lane) / float(kLanes - 1));  // pi (left) .. 0 (right), lower arc
        x = cx + radius * std::cos(a);
        y = cy + radius * std::sin(a);
    }
};

// The game's play field (ui/ui_ingame.pac): positions from layout.pac/ui_ingame_layout.bin (BLBN "layout_datas",
// 32-byte records: u32, u32, u64 name*, f32 rect x0 y0 x1 y1 in 1920 x 1080 pixels), sprites from two atlases of
// 256-pixel cells: texture.pac/ui_ingame_notes (5 x 6: note ring, fill, finale discs, brackets ...) and
// texture.pac/ui_ingame_judgering_all_mark (4 x 5: the indicator ring and the button icons). Cells and sizes were
// matched to shadPS4 frames (analysis/202611072212-gameplay-feedback/): the indicator cell draws 1:1 (its orange ring
// is 177 px in the cell and on screen), a note arrives at 1:1 too, icons share their base's scale
struct Playfield {
    static constexpr float kCell = 256, kAtlasW = 1280, kAtlasH = 1536, kMarkW = 1024, kMarkH = 1280;
    // a note's quad when it reaches its indicator: 1:1 like the indicator, so the note ring ((1, 0): 163 px, rows
    // 47-209 of its cell) is exactly the indicator's grey body inside the orange outline (mark (0, 0): rows 47-209)
    static constexpr float kNoteSize = kCell;
    static constexpr float kIconGap = 30;               // two icons in one lane (→ □): centres ±30 px at 1:1
    Texture atlas, mark, center_gauge, center_mic, combo_tex;
    GpuMesh indicator, note_ring, note_fill, combo_label, gauge_fan;
    // the home charts' L1/R1 lanes are blue (shadPS4, analysis/202611141918-home-charts/): the blue indicator (mark
    // (1, 0)), the blue note ring (3, 0) and the dark blue fill (3, 4)
    GpuMesh indicator_blue, note_ring_blue, note_fill_blue;
    bool home = false;  // a home-version chart: six lanes (live::kHomeLanes)
    std::array<GpuMesh, 2> bracket;  // simultaneous-note brackets: orange (3, 3), blue (4, 3)
    GpuMesh finale_disc;  // the finale note's yellow disc: star (0, 1), anchor (1, 1) or snowman (2, 1) by group
    GpuMesh icon_mark;  // the Finale Rhythm Icon on a note: two stars (3, 2), anchors (4, 2) or snowmen (0, 3) by group
    // a timed skill's note: its icon at the cell's top left with a glow arc, cells (0-2, 4) by card::SkillCard::icon
    // (microphone, face, dress). shortcut: row 5 holds the same three, its use is not traced
    std::array<GpuMesh, 3> skill_mark;
    // button icons per PadButton: rows 1-3 of the mark atlas, and the smaller shoulder icons of row 4 (used on notes;
    // Hypothesis: row 3 on indicators, row 4 on notes, from their sizes on screen)
    std::array<GpuMesh, size_t(PadButton::Count)> icon, note_icon;
    std::array<std::vector<PadButton>, kLanes> lane_buttons;  // the pad buttons of each lane (Button Controls)
    Texture hold_glow;  // ui_ingame_longnote_circle_01: a glowing ring (240 px; the ring is about 0.71 of it)
    float gauge_progress = 0;
    std::array<GpuMesh, 10> digits;
    std::array<fad::Animation, kGrades> judge_fad;  // anim.pac ui_ingame_judge_text_perfect .. _miss
    fad::Animation live_clear;                       // anim.pac ui_ingame_end_text_liveclear
    Texture completion;                              // ui_ingame_end_completion: FULL COMBO top half, ALL PERFECT bottom
    GpuMesh completion_half[2];                      // the `corner` quad over the top / bottom half of it
    fad::Animation ring_break;                       // anim.pac ui_ingame_judgering_break
    std::array<float, 2> banner{962, 500};           // layout_FULLCOMBO centre (1052 x 147, like LIVE CLEAR's text)
    std::map<std::string, Texture> fad_textures;     // by the names the .fad files list
    GpuMesh corner;                                  // unit quad (0,0)-(1,-1) over the whole texture
    std::array<std::array<float, 2>, kLanes> lane{};  // canvas x, y (y down)
    std::array<float, 2> center{958, 146};
    float ring_size = 152, center_size = 288;
    bool loaded = false;

    static bool LoadTexture(Renderer& r, const Vfs& vfs, const std::string& path, Texture& out) {
        std::vector<uint8_t> file;
        btx::Image image;
        return vfs.Read(path, file) && btx::Parse(file, image) && r.Upload(image, out, nullptr);
    }
    // The `corner` quad (0,0)-(1,-1) over the top (half 0) or bottom (half 1) half of a texture
    static bool CornerHalf(Renderer& r, int half, GpuMesh& out) {
        const float v0 = 0.5f * float(half), v1 = v0 + 0.5f;
        const MeshVertex quad[4] = {{{0, 0, 0}, {0, 0, 1}, {0, v0}}, {{1, 0, 0}, {0, 0, 1}, {1, v0}},
                                    {{1, -1, 0}, {0, 0, 1}, {1, v1}}, {{0, -1, 0}, {0, 0, 1}, {0, v1}}};
        const uint16_t indices[6] = {0, 1, 2, 0, 2, 3};
        return r.CreateMesh(quad, indices, false, out, nullptr);
    }
    // A unit quad centred on the origin showing the UV rectangle (u0, v0)-(u1, v1)
    static bool Quad(Renderer& r, float u0, float v0, float u1, float v1, GpuMesh& out) {
        const MeshVertex quad[4] = {{{-0.5f, 0.5f, 0}, {0, 0, 1}, {u0, v0}}, {{0.5f, 0.5f, 0}, {0, 0, 1}, {u1, v0}},
                                    {{0.5f, -0.5f, 0}, {0, 0, 1}, {u1, v1}}, {{-0.5f, -0.5f, 0}, {0, 0, 1}, {u0, v1}}};
        const uint16_t indices[6] = {0, 1, 2, 0, 2, 3};
        return r.CreateMesh(quad, indices, false, out, nullptr);
    }
    static bool Cell(Renderer& r, int col, int row, GpuMesh& out) {
        return Quad(r, col * kCell / kAtlasW, row * kCell / kAtlasH, (col + 1) * kCell / kAtlasW,
                    (row + 1) * kCell / kAtlasH, out);
    }
    static bool MarkCell(Renderer& r, int col, int row, GpuMesh& out) {
        return Quad(r, col * kCell / kMarkW, row * kCell / kMarkH, (col + 1) * kCell / kMarkW,
                    (row + 1) * kCell / kMarkH, out);
    }
    // The mark atlas cell of a button: rows 1-2 in PadButton order (↑ ← ↓ →, △ □ × ○), row 3 L1 L2 R2 R1; `small`
    // takes row 4 (the same shoulder icons, smaller) for L1-R2
    static std::array<int, 2> IconCell(PadButton b, bool small) {
        const int i = int(b);
        if (i < 8) return {i % 4, 1 + i / 4};
        static constexpr int kShoulderCol[4] = {0, 1, 3, 2};  // L1 L2 R1 R2
        return {kShoulderCol[i - 8], small ? 4 : 3};
    }
    bool LoadIcons(Renderer& r) {
        for (int b = 0; b < int(PadButton::Count); ++b) {
            const auto big = IconCell(PadButton(b), false), small = IconCell(PadButton(b), true);
            if (!MarkCell(r, big[0], big[1], icon[size_t(b)]) || !MarkCell(r, small[0], small[1], note_icon[size_t(b)])) {
                return false;
            }
        }
        const PadSlots& slots = CurrentPadSlots();
        for (int s = 0; s < kPadSlots; ++s) lane_buttons[size_t(kLaneOfSlot[size_t(s)])].push_back(slots[size_t(s)]);
        return true;
    }
    // Rhythm Icon Button Display (M26 T3, FUN_00275B50 / FUN_00275FB0): off, notes and indicators carry no marks.
    // shortcut: the game also swaps the note's atlas cell when off; the port draws its ring without the icons
    bool marks = true;
    // The lane's button icons centred at (x, y), `scale` of their 1:1 size
    void DrawIcons(Renderer& r, int lane, float x, float y, float scale, bool on_note) const {
        if (!marks) return;
        const auto& buttons = lane_buttons[size_t(lane)];
        const float step = kIconGap * scale * 2, left = x - step * float(buttons.size() - 1) / 2;
        for (size_t i = 0; i < buttons.size(); ++i) {
            const GpuMesh& m = (on_note ? note_icon : icon)[size_t(buttons[i])];
            Draw(r, m, mark, left + step * float(i), y, kCell * scale, {1, 1, 1, 1});
        }
    }
    // Measured in shadPS4 frames (analysis 202611082335): a note leaves the centre circle at about 0.8 of its size at
    // the ring and grows linearly to full size; its brackets span 1.26x its ring (the user's PS4 still, analysis
    // 202611082356; the cell's own ratio is 1.24)
    static constexpr float kNoteStart = 0.8f;
    static constexpr float kBracketScale = 1.02f;
    // How far a note due at `t` is along its path at `now`: 0 at the centre circle, 1 at its ring
    static float Progress(double t, double now, double approach_ms) {
        return float(std::clamp(1.0 - (t - now) / approach_ms, 0.0, 1.0));
    }
    // Where a note due at `t` is at `now`: on the line from the centre circle to its ring, growing as it comes
    void Path(int lane, double t, double now, double approach_ms, float& x, float& y, float& size) const {
        const float k = Progress(t, now, approach_ms);
        const auto& p = this->lane[size_t(lane)];
        x = center[0] + (p[0] - center[0]) * k;
        y = center[1] + (p[1] - center[1]) * k;
        size = kNoteSize * (kNoteStart + (1 - kNoteStart) * k);
    }
    // A hold tail's size: it narrows toward the centre circle much more than a note does (the band is about 35 px wide
    // at the mic in 1280 px frames), so it keeps the steeper G3 curve
    static float TailSize(double t, double now, double approach_ms) {
        return kNoteSize * (0.2f + 0.8f * Progress(t, now, approach_ms));
    }
    // Hold bands (shadPS4 frames, analysis/202611072212-gameplay-feedback/): common_tex connect_note, a flat grey strip,
    // stretched from the note head back to the tail as a band that tapers with the path (as wide as the end disc at
    // the tail, 0.8 of the note ring's pink diameter at each end), drawn at 62% opacity, tinted pink while held; a
    // solid end cap at the tail as wide as the band: ui_ingame_notes (3, 1) white, (4, 1) pink while held (analysis
    // 202611082306). Band meshes are rebuilt each frame before it starts (UpdateMesh needs that)
    static constexpr float kBandWidth = 0.8f * 150.0f / 256.0f;  // of a note quad
    static constexpr float kBandAlpha = 0.62f;
    static constexpr std::array<float, 4> kHeldTint{1.0f, 0.78f, 0.79f, 1.0f};
    static constexpr float kCapDisc = 152.0f / 256.0f;  // the cap's opaque disc within its cell
    static constexpr float kNoteRing = 163.0f / 256.0f;  // the note ring's outer edge within its cell (1, 0)
    static constexpr size_t kMaxBands = 32;
    Texture connect, connect_finale;  // connect_finale: common_tex connect_note_finale, for finale holds
    std::array<GpuMesh, 2> end_cap;   // white, pink (held)
    std::array<GpuMesh, kMaxBands> band;
    struct Tail {
        float x, y, size;
        bool held, finale;
        int group;  // Note::end_group: brackets around the cap when the tail ends with others
    };
    std::array<Tail, kMaxBands> tails{};
    size_t bands = 0;
    bool LoadBands(Renderer& r, const Vfs& vfs) {
        if (!LoadTexture(r, vfs, "common/common.pac/common_tex.pac/connect_note", connect) ||
            !LoadTexture(r, vfs, "common/common.pac/common_tex.pac/connect_note_finale", connect_finale) ||
            !Cell(r, 3, 1, end_cap[0]) || !Cell(r, 4, 1, end_cap[1])) {
            return false;
        }
        const MeshVertex v[4]{};
        const uint16_t indices[6] = {0, 1, 2, 0, 2, 3};
        for (GpuMesh& m : band) {
            if (!r.CreateMesh(v, indices, true, m, nullptr)) return false;
        }
        return true;
    }
    // Call outside a frame: one band per hold on screen, from its head (held: pinned on the ring) to its tail
    void SetBands(Renderer& r, const live::Chart& chart, const live::Judge& judge, double now, double approach_ms) {
        bands = 0;
        for (size_t i = 0; i < chart.notes.size() && bands < kMaxBands; ++i) {
            const live::Note& n = chart.notes[i];
            if (!n.IsHold() || !judge.Active(i) || n.time_ms - now > approach_ms) continue;
            const bool held = judge.Held(i);
            float hx, hy, hs, tx, ty, ts;
            Path(n.lane, held ? now : n.time_ms, now, approach_ms, hx, hy, hs);
            Path(n.lane, n.end_ms, now, approach_ms, tx, ty, ts);
            ts = TailSize(n.end_ms, now, approach_ms);
            const float dx = hx - tx, dy = hy - ty, len = std::hypot(dx, dy);
            const float nx = len > 0 ? -dy / len : 0, ny = len > 0 ? dx / len : 1;  // across the band
            const float wh = hs * kBandWidth / 2, wt = ts * kBandWidth / 2;
            // canvas pixels with y up (drawn through CanvasToClip); the strip's opaque half (v 0-0.45) is uniform
            const MeshVertex v[4] = {{{tx + nx * wt, -(ty + ny * wt), 0}, {0, 0, 1}, {0, 0}},
                                     {{tx - nx * wt, -(ty - ny * wt), 0}, {0, 0, 1}, {1, 0}},
                                     {{hx - nx * wh, -(hy - ny * wh), 0}, {0, 0, 1}, {1, 0.45f}},
                                     {{hx + nx * wh, -(hy + ny * wh), 0}, {0, 0, 1}, {0, 0.45f}}};
            r.UpdateMesh(band[bands], v);
            tails[bands++] = {tx, ty, ts, held, judge.finale && n.time_ms >= chart.finale_ms, n.end_group};
        }
    }
    // The bands and their end discs, under the notes
    void DrawBands(Renderer& r) const {
        const Mat4 to_clip = UiScreen::CanvasToClip(r.Width(), r.Height());
        for (size_t b = 0; b < bands; ++b) {
            const std::array<float, 4> tint = tails[b].held ? kHeldTint : std::array<float, 4>{1, 1, 1, 1};
            r.DrawUiMesh(band[b], tails[b].finale ? &connect_finale : &connect, to_clip, {tint[0], tint[1], tint[2], kBandAlpha});
            const float cap = tails[b].size * kBandWidth;  // the cap's disc diameter
            Draw(r, end_cap[tails[b].held ? 1 : 0], atlas, tails[b].x, tails[b].y, cap / kCapDisc, {1, 1, 1, 1});
            // simultaneous tails: the brackets sit on the cap as on a note whose ring is the cap (image 4)
            if (tails[b].group >= 0) {
                Draw(r, bracket[size_t(tails[b].group % 2)], atlas, tails[b].x, tails[b].y,
                     cap / kNoteRing * kBracketScale, {1, 1, 1, 1});
            }
        }
    }
    GpuMesh corner_centered;  // centred unit quad over a whole texture
    // Home charts: only the six home lanes have rings; L1 and R1 are the blue ones
    bool Shown(int lane) const {
        return !home || std::find(live::kHomeLanes.begin(), live::kHomeLanes.end(), lane) != live::kHomeLanes.end();
    }
    bool Blue(int lane) const { return home && (lane == 1 || lane == 7); }
    // Home charts place their six rings on the arcade rings' arc (centre between ring01 and ring09, radius down to
    // ring05) at 180, 140, 112.5, 67.5, 40 and 0 degrees: L1 and R1 (lanes 1, 7) move out to the corners (ring01 and
    // ring09's spots), ← and ○ (lanes 2, 6) to 140 and 40 degrees; ↓ and ✕ keep ring04 and ring06. Measured in shadPS4
    // (0340 HYPER, ±1 degree). Hypothesis: no table in the dump holds the 140 and 40
    void SetHome(bool on, HomeConfig config) {
        home = on;
        if (!on) return;
        for (auto& b : lane_buttons) b.clear();  // the ring icons show the 6-lane Button Controls
        const HomeSlots& slots = CurrentHomeSlots(config);
        for (int s = 0; s < kHomeSlots; ++s) lane_buttons[size_t(kLaneOfHomeSlot[size_t(s)])].push_back(slots[size_t(s)]);
        const float cx = (lane[0][0] + lane[8][0]) / 2, cy = (lane[0][1] + lane[8][1]) / 2, radius = lane[4][1] - cy;
        for (const auto& [l, degrees] : {std::pair<int, float>{1, 180.0f}, {2, 140.0f}, {6, 40.0f}, {7, 0.0f}}) {
            const float a = degrees * 3.14159265f / 180.0f;
            lane[size_t(l)] = {cx + radius * std::cos(a), cy + radius * std::sin(a)};
        }
    }
    // A normal note: fill (its cell has 40% alpha built in), ring, then the lane's icons; `size` is its quad
    // `finale`: a note of the finale section, on the yellow group disc instead of the pink fill (shadPS4 run 1)
    void DrawNote(Renderer& r, int lane, float x, float y, float size, float alpha, bool finale = false) const {
        const bool blue = Blue(lane);
        Draw(r, finale ? finale_disc : blue ? note_fill_blue : note_fill, atlas, x, y, size, {1, 1, 1, alpha});
        Draw(r, blue ? note_ring_blue : note_ring, atlas, x, y, size, {1, 1, 1, alpha});
        DrawIcons(r, lane, x, y, size / kCell, true);
    }
    // ui_ingame_combo_num (840 x 200): digits 0-9 in 84 x 100 cells on the top row; the "COMBO" label is the 256 x 100
    // cell at (0, 100) (FUN_0026BA50's sprites, 0x5FBC90 / 0x5FBCC0)
    static constexpr float kComboW = 840, kComboH = 200, kDigitW = 84, kDigitH = 100;
    static constexpr float kLabelW = 256, kLabelY0 = 100, kLabelY1 = 200;
    bool LoadCombo(Renderer& r, const Vfs& vfs) {
        if (!LoadTexture(r, vfs, "ui/ui_ingame.pac/texture.pac/ui_ingame_combo_num", combo_tex)) return false;
        for (int d = 0; d < 10; ++d) {
            if (!Quad(r, d * kDigitW / kComboW, 0, (d + 1) * kDigitW / kComboW, kDigitH / kComboH, digits[size_t(d)])) return false;
        }
        return Quad(r, 0, kLabelY0 / kComboH, kLabelW / kComboW, kLabelY1 / kComboH, combo_label);
    }
    // The centre circle's ring as a song-progress gauge: a fan from the centre over the first `progress` of a turn,
    // clockwise from 12 o'clock (shortcut: direction and start are guesses, the game's gauge code is not traced)
    static constexpr int kFanSegments = 64;
    static constexpr float kGaugeSize = 188;  // the HUD part's quad, canvas pixels
    std::array<MeshVertex, kFanSegments + 2> FanVertices(float progress) const {
        std::array<MeshVertex, kFanSegments + 2> v{};
        v[0] = {{0, 0, 0}, {0, 0, 1}, {0.5f, 0.5f}};
        for (int i = 0; i <= kFanSegments; ++i) {
            const float a = 6.2831853f * std::clamp(progress, 0.0f, 1.0f) * float(i) / kFanSegments;
            const float x = 0.5f * std::sin(a), y = 0.5f * std::cos(a);  // the inscribed circle covers the ring
            v[size_t(i) + 1] = {{x, y, 0}, {0, 0, 1}, {0.5f + x, 0.5f - y}};
        }
        return v;
    }
    bool LoadGauge(Renderer& r) {
        std::array<uint16_t, kFanSegments * 3> indices{};
        for (int i = 0; i < kFanSegments; ++i) {
            indices[size_t(i) * 3] = 0;
            indices[size_t(i) * 3 + 1] = uint16_t(i + 1);
            indices[size_t(i) * 3 + 2] = uint16_t(i + 2);
        }
        const auto v = FanVertices(0);
        return r.CreateMesh(v, indices, true, gauge_fan, nullptr);
    }
    // Call outside a frame (UpdateMesh)
    void SetGauge(Renderer& r, float progress) {
        if (std::abs(progress - gauge_progress) < 1.0f / 2048) return;
        gauge_progress = progress;
        const auto v = FanVertices(progress);
        r.UpdateMesh(gauge_fan, v);
    }
    // `group`: the song's group (0 mu's, 1 Aqours, 2 Saint Snow), kept for the finale and icon looks (M7.5 G5-G6)
    int group = 0;
    bool Load(Renderer& r, const Vfs& vfs, int song_group) {
        group = std::clamp(song_group, 0, 2);
        std::vector<uint8_t> file;
        std::vector<blbn::Symbol> symbols;
        if (!vfs.Read("ui/ui_ingame.pac/layout.pac/ui_ingame_layout.bin", file) || !blbn::Parse(file, symbols)) return false;
        const blbn::Symbol* table = blbn::Find(symbols, "layout_datas");
        if (!table) return false;
        const size_t base = size_t(table->data.data() - file.data());
        for (size_t o = base; o + 32 <= base + table->data.size(); o += 32) {
            uint64_t name = 0;
            float rect[4];
            std::memcpy(&name, &file[o + 8], 8);
            std::memcpy(rect, &file[o + 16], 16);
            if (name >= file.size()) continue;
            const std::string n(reinterpret_cast<const char*>(&file[size_t(name)]));
            const float cx = (rect[0] + rect[2]) / 2, cy = (rect[1] + rect[3]) / 2;
            int ring_no = 0;
            if (std::sscanf(n.c_str(), "layout_judge_ring%d", &ring_no) == 1 && ring_no >= 1 && ring_no <= kLanes) {
                lane[size_t(ring_no - 1)] = {cx, cy};  // ring01 .. ring09 = lanes 0 .. 8, left to right
                ring_size = rect[2] - rect[0];
            } else if (n == "layout_center_circle") {
                center = {cx, cy};
                center_size = rect[2] - rect[0];
            } else if (n == "layout_FULLCOMBO") {
                banner = {cx, cy};
            }
        }
        loaded = LoadTexture(r, vfs, "ui/ui_ingame.pac/texture.pac/ui_ingame_notes", atlas) &&
                 LoadTexture(r, vfs, "ui/ui_ingame.pac/texture.pac/ui_ingame_judgering_all_mark", mark) &&
                 MarkCell(r, 0, 0, indicator) && MarkCell(r, 1, 0, indicator_blue) && Cell(r, 3, 0, note_ring_blue) &&
                 Cell(r, 3, 4, note_fill_blue) && LoadIcons(r) && LoadBands(r, vfs) && Quad(r, 0, 0, 1, 1, corner_centered) &&
                 // the HUD song gauge's own colour ring (ui2/90_ingame part uip0006_Songgage, 188 px), so the fill
                 // lines up with the HUD's track
                 LoadTexture(r, vfs, "ui2/90_ingame.pac/uip0006_Songgage.pac/texture.pac/IngamesonggageCol.btx", center_gauge) &&
                 LoadTexture(r, vfs, "ui/ui_ingame.pac/texture.pac/ui_ingame_centercircle_mic_aq", center_mic) &&
                 Cell(r, 1, 0, note_ring) && Cell(r, 2, 0, note_fill) && LoadGauge(r) &&
                 LoadTexture(r, vfs, "ui/ui_ingame.pac/texture.pac/ui_ingame_longnote_circle_01", hold_glow) &&
                 Cell(r, 3, 3, bracket[0]) && Cell(r, 4, 3, bracket[1]) &&
                 Cell(r, group == 2 ? 0 : 3 + group, group == 2 ? 3 : 2, icon_mark) && Cell(r, group, 1, finale_disc) &&
                 Cell(r, 0, 4, skill_mark[0]) && Cell(r, 1, 4, skill_mark[1]) && Cell(r, 2, 4, skill_mark[2]);
        if (!loaded) LogWarn("live: game play field not loaded; drawing the placeholder lanes");
        if (loaded && !LoadCombo(r, vfs)) LogWarn("live: combo digits not loaded");
        if (loaded && !LoadJudgeTexts(r, vfs)) LogWarn("live: judgement texts not loaded");
        if (loaded && !LoadFad(r, vfs, "ui_ingame_end_text_liveclear", live_clear)) LogWarn("live: LIVE CLEAR not loaded");
        if (loaded && !(LoadTexture(r, vfs, "ui/ui_ingame.pac/texture.pac/ui_ingame_end_completion", completion) &&
                        CornerHalf(r, 0, completion_half[0]) && CornerHalf(r, 1, completion_half[1]))) {
            LogWarn("live: FULL COMBO / ALL PERFECT text not loaded");
        }
        if (loaded && !LoadFad(r, vfs, "ui_ingame_judgering_break", ring_break)) LogWarn("live: ring break not loaded");
        return loaded;
    }
    // A sprite centred at canvas pixel (x, y), y downwards
    void Draw(Renderer& r, const GpuMesh& mesh, const Texture& texture, float x, float y, float size,
              const std::array<float, 4>& tint) const {
        Draw(r, mesh, texture, x, y, size, size, tint);
    }
    void Draw(Renderer& r, const GpuMesh& mesh, const Texture& texture, float x, float y, float w, float h,
              const std::array<float, 4>& tint) const {
        Mat4 m;
        m(0, 0) = w;
        m(1, 1) = h;
        m(0, 3) = x;
        m(1, 3) = -y;
        r.DrawUiMesh(mesh, &texture, UiScreen::CanvasToClip(r.Width(), r.Height()) * m, tint);
    }
    // anim.pac/<name>.fad and every texture it names
    bool LoadFad(Renderer& r, const Vfs& vfs, const std::string& name, fad::Animation& a) {
        std::vector<uint8_t> file;
        std::string error;
        if (!vfs.Read("ui/ui_ingame.pac/anim.pac/" + name + ".fad", file, &error) || !fad::Parse(file, a, &error)) {
            LogWarn("live: {}: {}", name, error);
            return false;
        }
        for (const auto& [id, sprite] : a.sprites) {
            if (fad_textures.contains(sprite.texture)) continue;
            if (!LoadTexture(r, vfs, "ui/ui_ingame.pac/texture.pac/" + sprite.texture, fad_textures[sprite.texture])) return false;
        }
        return true;
    }
    // The judgement animations (ui_ingame_judge_text_*.fad)
    bool LoadJudgeTexts(Renderer& r, const Vfs& vfs) {
        static constexpr const char* kNames[kGrades] = {"perfect", "great", "good", "bad", "miss"};
        for (int g = 0; g < kGrades; ++g) {
            if (!LoadFad(r, vfs, std::string("ui_ingame_judge_text_") + kNames[g], judge_fad[size_t(g)])) return false;
        }
        const MeshVertex quad[4] = {{{0, 0, 0}, {0, 0, 1}, {0, 0}}, {{1, 0, 0}, {0, 0, 1}, {1, 0}},
                                    {{1, -1, 0}, {0, 0, 1}, {1, 1}}, {{0, -1, 0}, {0, 0, 1}, {0, 1}}};
        const uint16_t indices[6] = {0, 1, 2, 0, 2, 3};
        return r.CreateMesh(quad, indices, false, corner, nullptr);
    }
    // One frame of a .fad animation, `ms` after it started, with its canvas centre at canvas pixel (x, y) (shortcut:
    // the anchor is a guess)
    // `text_half` 0/1: the animation's text sprite (texture `ui_ingame_end_text_liveclear`) is drawn as that half of
    // `completion` instead, at the sprite's width and the half's own aspect, centred on the sprite (Hypothesis: the
    // game swaps the texture the same way; its FULL COMBO / ALL PERFECT frames move and shine like LIVE CLEAR)
    void DrawFad(Renderer& r, const fad::Animation& a, double ms, float x, float y, int text_half = -1) const {
        const size_t frame = size_t(std::max(0.0, ms) * a.fps / 1000.0);
        if (ms < 0 || frame >= a.frames.size()) return;
        const Mat4 to_clip = UiScreen::CanvasToClip(r.Width(), r.Height());
        const float ox = x - a.width / 2, oy = y - a.height / 2;
        for (const auto& [depth, placed] : a.frames[frame]) {
            const auto s = a.sprites.find(placed.sprite);
            if (s == a.sprites.end()) continue;
            const auto t = fad_textures.find(s->second.texture);
            if (t == fad_textures.end()) continue;
            // the textured rectangle (0,0)-(w,h), y down, through the sprite's and the timeline's matrices; the
            // corner quad's vertices are (u, -v)
            const fad::Matrix m = placed.matrix * s->second.matrix;
            const bool swap = text_half >= 0 && completion.width && s->second.texture == "ui_ingame_end_text_liveclear";
            const float w = s->second.width;
            const float h = swap ? w * float(completion.height) / 2 / float(completion.width) : s->second.height;
            const float dy = (s->second.height - h) / 2;  // the swapped text centred on the sprite (sprite-local y)
            Mat4 place;
            place(0, 0) = m.a * w;
            place(0, 1) = -m.c * h;
            place(0, 3) = ox + m.tx + m.c * dy;
            place(1, 0) = -m.b * w;
            place(1, 1) = m.d * h;
            place(1, 3) = -(oy + m.ty + m.d * dy);
            const auto& c = placed.colour;
            r.DrawUiMesh(swap ? completion_half[size_t(text_half)] : corner, swap ? &completion : &t->second, to_clip * place, {c.mul[0], c.mul[1], c.mul[2], c.mul[3]}, {0, 0}, 1e9f, c.add);
        }
    }
    // The combo as the game lays it out (ComponentCombo's node, FUN_0026BA50 / FUN_0026B800; shadPS4 M20 run B3): the
    // node's origin at (x, y) = (960, 720); up to 4 digits (9999 at most, no leading zeros) right-aligned to the origin,
    // cell centres at -42, -126 …; the label's cell from the origin rightwards; all centred on y. `scale`: the pop
    // (ComboPop), about the origin. `alpha`: the user's 40% (the game looks about 50%)
    void DrawCombo(Renderer& r, int combo, float x, float y, float alpha, float scale = 1) const {
        if (!combo_tex.width || combo < 1) return;
        const std::string text = std::to_string(std::min(combo, 9999));
        for (size_t i = 0; i < text.size(); ++i) {
            const float cx = -kDigitW / 2 - kDigitW * float(text.size() - 1 - i);
            Draw(r, digits[size_t(text[i] - '0')], combo_tex, x + cx * scale, y, kDigitW * scale, kDigitH * scale, {1, 1, 1, alpha});
        }
        Draw(r, combo_label, combo_tex, x + kLabelW / 2 * scale, y, kLabelW * scale, (kLabelY1 - kLabelY0) * scale, {1, 1, 1, alpha});
    }
    // ComponentCombo (vtable 0xC0CE48; FUN_0026B760 on a count change, FUN_0026B600 each frame): the combo node's scale
    // tweens 1.5 -> 1 over 12 frames, eased by FUN_00023AE0 type 6 (in-out quad)
    static float ComboPop(double since_ms) {
        const double t = since_ms * 60 / 1000 / 12;
        if (t < 0 || t >= 1) return 1.0f;
        const double e = t < 0.5 ? 2 * t * t : 1 - (2 - 2 * t) * (2 - 2 * t) / 2;
        return float(1.5 - 0.5 * e);
    }
    void Release(Renderer& r) {
        for (Texture* t : {&atlas, &mark, &center_gauge, &center_mic, &combo_tex, &connect, &connect_finale}) r.Release(*t);
        for (GpuMesh& m : band) r.Release(m);
        r.Release(corner_centered);
        for (auto& [name, t] : fad_textures) r.Release(t);
        r.Release(corner);
        for (GpuMesh* m : {&indicator_blue, &note_ring_blue, &note_fill_blue}) r.Release(*m);
        r.Release(completion);
        for (GpuMesh& m : completion_half) r.Release(m);
        for (GpuMesh* m : {&indicator, &note_ring, &note_fill, &combo_label, &gauge_fan, &bracket[0], &bracket[1], &icon_mark, &finale_disc, &end_cap[0], &end_cap[1], &skill_mark[0], &skill_mark[1], &skill_mark[2]}) r.Release(*m);
        for (GpuMesh& m : icon) r.Release(m);
        for (GpuMesh& m : note_icon) r.Release(m);
        r.Release(hold_glow);
        for (GpuMesh& m : digits) r.Release(m);
    }
};

// First entry in an archive folder whose name starts with `prefix` ("" if none).
std::string FindEntry(const Vfs& vfs, const std::string& folder, const std::string& prefix) {
    std::vector<pac::ArcEntry> entries;
    if (!vfs.List(folder, entries)) return {};
    for (const pac::ArcEntry& e : entries) {
        if (e.name.starts_with(prefix)) return folder + "/" + e.name;
    }
    return {};
}

// View Live Show's own cameras (M12 P4b; shadPS4 work/m12/shad2/v05-v11). Member: an orbit around one member's head
// (Bip001_Head), close as in the game's Member Camera; View: an orbit around the stage centre from the front. Yaw 0 is
// in front (the members face -Y in the Z-up world). shortcut: the game's distances, limits and speeds are not traced;
// these are chosen to look like its shots
struct CameraRig {
    int mode = 0;    // 0 MV (the song's camera), 1 Member, 2 View, 3 the medley's interval camera
    // mode 3: the stage's interval shot (LiveOptions::medley_shot) and how far the interval has run (0..1)
    bool has_shot = false;
    live::IntervalShot shot;
    float shot_t = 0;
    int member = 0;  // Member: index into LiveScene::dancers
    struct Orbit {
        float yaw = 0, pitch = 0, dist = 1, height = 0;  // radians, metres; height moves the look-at point up
    };
    Orbit member_orbit{0, 0.05f, 1.1f, 0};
    Orbit view_orbit{0, 0.12f, 9.0f, 0};
    // held keys: arrows orbit; L1 (Page Up) held moves the camera away (with Up: nearer), L2 (Home) raises it (with
    // Down: lowers). In the game holding L1 alone zoomed out (shad2/v08); the rest of its key rule is not traced
    static void Move(Orbit& o, bool member_cam, float dt, bool left, bool right, bool up, bool down, bool l1, bool l2) {
        const float v = float(up) - float(down), h = float(right) - float(left);
        if (l1) {
            o.dist = std::clamp(o.dist + (v != 0 ? -v : 1.0f) * (member_cam ? 1.2f : 5.0f) * dt, member_cam ? 0.5f : 3.0f,
                                member_cam ? 4.0f : 18.0f);
        } else if (l2) {
            o.height = std::clamp(o.height + (v != 0 ? v : 1.0f) * (member_cam ? 0.6f : 1.5f) * dt, -1.0f, member_cam ? 0.4f : 3.0f);
        } else {
            o.yaw += h * 1.6f * dt;
            o.pitch = std::clamp(o.pitch + v * 1.0f * dt, -0.5f, 1.2f);
        }
    }
    // An interval shot at t (0..1 of its 300 frames, FUN_000B2C80): the eye and the target each drift by their offset in
    // the shot's camera axes (back = eye - target, right = up x back, up = back x right). Game Y-up (x, y, z) is the
    // port's Z-up (x, -z, y). The drift is linear, as the game's (FUN_000B4B20 steps +0x4D4 / +0x508 by 1 frame through
    // FUN_00022AF0 with curve 0, which FUN_00023AE0 leaves linear; M31 T1)
    static Mat4 Interval(const live::IntervalShot& s, float t, float aspect) {
        const Vec3 eye{s.eye[0], s.eye[1], s.eye[2]}, target{s.target[0], s.target[1], s.target[2]};
        const Vec3 back = Normalize(eye - target), right = Normalize(Cross({0, 1, 0}, back)), up = Cross(back, right);
        const auto drift = [&](Vec3 p, const std::array<float, 3>& d) {
            return Vec3{p.x + t * (right.x * d[0] + up.x * d[1] + back.x * d[2]),
                        p.y + t * (right.y * d[0] + up.y * d[1] + back.y * d[2]),
                        p.z + t * (right.z * d[0] + up.z * d[1] + back.z * d[2])};
        };
        const auto port = [](Vec3 p) { return Vec3{p.x, -p.z, p.y}; };
        return Perspective(s.fov_deg * 3.14159265f / 180.0f, aspect, 0.1f, 500.0f) *
               LookAt(port(drift(eye, s.eye_drift)), port(drift(target, s.target_drift)), {0, 0, 1});
    }
    // `base`: added to the yaw (the followed member's facing, so yaw 0 is in front of her)
    static Mat4 Look(const Orbit& o, Vec3 target, float fov, float aspect, float base = 0) {
        target.z += o.height;
        const float c = std::cos(o.pitch), yaw = o.yaw + base;
        const Vec3 eye{target.x + std::sin(yaw) * c * o.dist, target.y - std::cos(yaw) * c * o.dist,
                       target.z + std::sin(o.pitch) * o.dist};
        return Perspective(fov, aspect, 0.05f, 500.0f) * LookAt(eye, target, {0, 0, 1});
    }
};

// Stage, the members dancing the song, and the song's camera; missing parts are logged and skipped. Each member's
// dance is authored at that member's spot on the stage (the root moves to the formation), so all are drawn unplaced.
struct LiveScene {
    struct Dancer {
        int member = 0;
        SceneModel model;
        std::vector<uint8_t> motion_file;
        bmar::Motion dance;
        bool has_dance = false;
        // her face (M19 V7): the keys of her slot's track and the facial clips they use (0 = the closed default, held
        // under the keys as on the top menu)
        struct Facial {
            int number = 0;
            std::vector<uint8_t> file;
            bmar::Motion motion;
        };
        std::vector<std::unique_ptr<Facial>> facials;
        std::vector<live::FaceKey> face_keys;
        std::vector<live::Syllable> lips;  // the syllables she sings (M21 W2), sorted by frame
        int lip_part = 0;                  // her own lip-sync part (live::LipPart), for the lyrics overlay
        std::vector<live::GazeKey> gaze;   // her gaze keys (tag 0x15, M22 T5)
        std::vector<live::SpanKey> gaze_scale, blinks_off;  // tags 0x16 and 0x14 (M22 T8)
        live::Blinker blinker;             // her timed blink, on outside the 0x14 keys
        bscm::Camera focus_in, focus_loop;  // Member Focus: her camera clips (live_common.pac/cNN.pac, M23 T1)
        bool has_focus_clips = false;
        float blink_face = 0;              // the face frame of the blinker's last step
        live::EyeControl eye_control;      // her eye limits (facial_data.bin); scale 0 = no gaze
        float eye_angles[2][2] = {};       // each eye's smoothed (vertical, horizontal) angle in radians
        const bmar::Motion* FacialClip(int number) const {
            for (const auto& c : facials) {
                if (c->number == number) return &c->motion;
            }
            return nullptr;
        }
    };
    live::FacePresets face_presets;
    live::FocusFrames focus_frames = [] { live::FocusFrames f; f.fill(-1); return f; }();  // tag 0x31 key frame per slot
    live::FocusKeys focus_keys;  // the whole 0x31 keys (M23 T2)
    // The game's focus cameras (M23 T1/T2), set by the live loop each frame: 1 Member Focus (camera mode 3), 2 Finale
    // Focus (mode 5). `start_ms`: when it began; `dancer`: index into dancers
    struct Focus {
        int mode = 0;
        size_t dancer = 0;
        double start_ms = 0;
        int slot = 0;
    } focus;
    Vec3 finale_look{};          // Finale Focus: the smoothed look-at
    bool finale_look_set = false;
    int view_camera = 0;         // View Live Show's camera: 0 MV, 1 Member (game mode 6), 2 View (mode 7)
    float glance_on = 0, glance_off = 0;  // the Member camera's random glances (FUN_000B3AC0), frames left
    SceneModel stage;
    bool has_stage = false;
    struct Loop {
        std::string name;
        std::vector<uint8_t> file;
        bmar::Motion motion;
    };
    std::vector<std::unique_ptr<Loop>> stage_loops;  // stage/stNNN.pac/motion.pac, played looped on the dance clock
    std::vector<std::unique_ptr<Dancer>> dancers;
    std::vector<uint8_t> camera_file;
    bscm::Camera camera;
    bool has_camera = false;
    // The stage screens' movie (M8 V3): the song's movie/monitor_NNN(_b).usm streamed into a texture that replaces the
    // screens' placeholder textures (the logo shown otherwise); the dot-mask overlay meshes stay as they are
    video::Movie screen_movie;
    Texture screen_texture;
    std::map<std::string, const Texture*> screens;  // placeholder texture name -> screen_texture
    static constexpr const char* kScreenPlaceholders[] = {"monitor_scrnrogo.tga", "monitor.tga", "s01_monitor_off.tga",
                                                          "cyber_monitor_dummy.tga"};

    void LoadScreens(Renderer& renderer, const Vfs& vfs, const LiveOptions& opt, int monitor) {
        int model = 0;
        if (!has_stage || std::sscanf(opt.stage.c_str(), "st%d", &model) != 1) return;
        const std::string path = live::MonitorMoviePath(vfs, monitor, model);
        if (path.empty()) return;
        std::string error;
        if (!screen_movie.Open(vfs, path, &error) ||
            !renderer.CreateTexture(uint32_t(screen_movie.Info().width), uint32_t(screen_movie.Info().height),
                                    screen_texture, &error)) {
            LogWarn("live: stage screens: {}: {}", path, error);  // the screens keep their logo
            screen_movie.Close();
            return;
        }
        for (const char* name : kScreenPlaceholders) screens[name] = &screen_texture;
        const auto& i = screen_movie.Info();
        LogInfo("live: stage screens play {} ({}x{}, {:.0f} fps, {} frames)", path, i.width, i.height, i.fps, i.frames);
    }
    // Call outside a frame: the screen picture for audio time `now_ms`, looping on the music clock (no drift)
    void UpdateScreens(Renderer& renderer, double now_ms) {
        if (!screen_movie.IsOpen()) return;
        const auto& i = screen_movie.Info();
        const int n = int(std::max(0.0, now_ms) / 1000.0 * i.fps) % i.frames;
        if (n == screen_movie.Current()) return;
        const uint64_t t0 = SDL_GetTicksNS();
        if (const auto* rgba = screen_movie.Frame(n)) renderer.UpdateTexture(screen_texture, *rgba);
        screen_ms += double(SDL_GetTicksNS() - t0) / 1e6;
        ++screen_updates;
    }
    double screen_ms = 0;  // decode + upload time, logged at the end of the live
    float facing = 0;        // the Member camera's eased yaw of the followed member
    int facing_member = -1;
    float frame_dt = 0;      // seconds since the last Draw (the easing)
    live::Xorshift128 blink_random;  // one generator for the live's blinks, as the game's global one
    float lip_shift = 0;     // frames added to the lip clock (--lyrics-debug's [ and ] keys)
    double lead_in_ms = 0;   // the chart's lead-in: the lip clock is the chart's (live::LipFrame)
    double last_draw_ms = -1;
    long screen_updates = 0;

    void Load(Renderer& renderer, const Vfs& vfs, const LiveOptions& opt, int monitor) {
        std::string error;
        const std::string stage_path = FindEntry(vfs, "stage/" + opt.stage + ".pac/model.pac", "");
        has_stage = !stage_path.empty() && stage.Load(renderer, vfs, stage_path, &error);
        if (!has_stage) LogWarn("live: stage {}: {}", opt.stage, stage_path.empty() ? "not found" : error);
        LoadScreens(renderer, vfs, opt, monitor);
        // shortcut: every stage loop plays from clock 0; where variants move the same nodes (yukalight A1/A2/B1/B2) the
        // first in the archive wins. The song's stage timeline (scene_stage_<song>_00.btlb, BTL) that picks them is
        // not decoded, nor are the material tracks (ANMT) that most loops carry
        std::vector<pac::ArcEntry> loop_entries;
        std::set<std::string> claimed;  // stage nodes already moved by an earlier loop
        if (has_stage && vfs.List("stage/" + opt.stage + ".pac/motion.pac", loop_entries)) {
            for (const pac::ArcEntry& e : loop_entries) {
                auto loop = std::make_unique<Loop>();
                loop->name = e.name;
                if (!vfs.Read("stage/" + opt.stage + ".pac/motion.pac/" + e.name, loop->file) ||
                    !bmar::ParseMotion(loop->file, loop->motion) || loop->motion.frames <= 0) {
                    continue;  // some carry only material tracks (no ANSK)
                }
                bool clash = false, moves = false;
                for (const bmar::Track& t : loop->motion.tracks) {
                    const bool in_stage = std::any_of(stage.Data().nodes.begin(), stage.Data().nodes.end(),
                                                      [&](const bmar::Node& n) { return n.name == t.node; });
                    moves |= in_stage && t.node != "model_root";
                    clash |= in_stage && t.node != "model_root" && claimed.contains(t.node);
                }
                if (!moves || clash) continue;
                for (const bmar::Track& t : loop->motion.tracks) {
                    if (t.node != "model_root") claimed.insert(t.node);
                }
                stage_loops.push_back(std::move(loop));
            }
        }
        for (int m = opt.member ? opt.member : 1; m <= (opt.member ? opt.member : 22); ++m) {
            char chr[64], mot[64], prefix[32];
            std::snprintf(chr, sizeof(chr), "chr/c%02d/c%02d.pac/model.pac", m, m);
            std::snprintf(mot, sizeof(mot), "live/%04d/c%02d_%04d.pac", opt.song, m, opt.song);
            std::snprintf(prefix, sizeof(prefix), "mod_%02d_", m);
            std::string model_path = FindEntry(vfs, chr, prefix), textures;
            const std::string own_model = model_path;  // her own model: the face's blend shapes (M18 U4), as the navigator
            const std::string motion_path = FindEntry(vfs, mot, "mot_");
            // chr/cNN/dXXX/dXXX.pac: the whole member in that costume (face and hair textures stay in the member's own
            // model.pac): her special colour of the chosen costume first (LiveOptions::wear), then the chosen one; members with neither keep theirs
            const auto own = opt.wear.find(m);
            for (const std::string& costume : {own == opt.wear.end() ? std::string() : own->second, opt.costume}) {
                if (costume.empty()) continue;
                char dress[64];
                // "dNNN", or "dNNN_v1" for the special colour (M13), which sits in the dNNN folder
                std::snprintf(dress, sizeof(dress), "chr/c%02d/%s/%s.pac", m, costume.substr(0, 4).c_str(), costume.c_str());
                const std::string dressed = FindEntry(vfs, dress, "mod_");
                if (!dressed.empty()) {
                    model_path = dressed, textures = chr;
                    if (costume != opt.costume) LogInfo("live: member {} wears {} (own costume)", m, costume);
                    break;
                }
            }
            if (motion_path.empty()) continue;  // not in this song
            auto d = std::make_unique<Dancer>();
            d->member = m;
            if (model_path.empty() || !d->model.Load(renderer, vfs, model_path, &error, textures, own_model)) {
                LogWarn("live: member {}: {}", m, model_path.empty() ? "no model" : error);
                continue;
            }
            d->has_dance = vfs.Read(motion_path, d->motion_file, &error) && bmar::ParseMotion(d->motion_file, d->dance, &error);
            if (!d->has_dance) LogWarn("live: dance {}: {}", motion_path, error);
            dancers.push_back(std::move(d));
        }
        // Member Focus clips (M23 T1, FUN_000B4C20): live/common/live_common.pac/cNN.pac, set 1 (clip 11 in, 12 loop).
        // shortcut: set 1 always; the game takes set 3 when the live's +0xD4 is 0 (not traced; the sets' first and
        // last poses are the same)
        for (auto& d : dancers) {
            char folder[64];
            std::snprintf(folder, sizeof(folder), "live/common/live_common.pac/c%02d.pac", d->member);
            std::vector<pac::ArcEntry> entries;
            if (!vfs.List(folder, entries)) continue;
            std::vector<uint8_t> file;
            bool in = false, loop = false;
            for (const pac::ArcEntry& e : entries) {
                const bool is_in = e.name.find("_00011_in") != std::string::npos, is_loop = e.name.find("_00012_loop") != std::string::npos;
                if (!is_in && !is_loop) continue;
                if (!vfs.Read(std::string(folder) + "/" + e.name, file, &error)) continue;
                (is_in ? in : loop) = bscm::Parse(file, is_in ? d->focus_in : d->focus_loop, &error);
            }
            d->has_focus_clips = in && loop;
        }
        // faces: each dancer's track of the song's face timeline (slot live::FaceSlot) and the clips its presets name.
        // Keys blend in at their weights (M20 F5); tag 0x15 is her gaze (M22 T5)
        live::FaceTracks tracks;
        live::GazeTracks gaze_tracks;
        live::SpanTracks gaze_scales, blinks_off;
        live::LipTracks lip_parts;
        if (!live::LoadLipSync(vfs, opt.song, lip_parts, &error)) LogWarn("live: lip sync: {}", error);
        if (!live::LoadFaceTimeline(vfs, opt.song, tracks, &error, &focus_frames, &gaze_tracks, &gaze_scales, &blinks_off, &focus_keys) ||
            !live::LoadFacePresets(vfs, face_presets, &error)) {
            LogWarn("live: faces: {}", error);
        } else {
            for (auto& d : dancers) {
                d->face_keys = tracks[size_t(live::FaceSlot(d->member))];
                d->gaze = gaze_tracks[size_t(live::FaceSlot(d->member))];
                d->gaze_scale = gaze_scales[size_t(live::FaceSlot(d->member))];
                d->blinks_off = blinks_off[size_t(live::FaceSlot(d->member))];
                if (!live::LoadEyeControl(vfs, d->member, d->eye_control, &error)) LogWarn("live: member {} eyes: {}", d->member, error);
                // her lip-sync part (live::LipPart; each solo song has only its singer's: Chika's 1470 part 2
                // ... Ruby's 1550 part 10, Hanayo's 0480 part 9; the subunits' trios match too), plus part 1, which
                // hypothesis (M21 check): the whole group sings together
                if (!d->face_keys.empty()) {
                    d->lip_part = live::LipPart(d->member);
                    for (const size_t slot : {size_t(1), size_t(live::LipPart(d->member))}) {
                        d->lips.insert(d->lips.end(), lip_parts[slot].begin(), lip_parts[slot].end());
                    }
                }
                std::sort(d->lips.begin(), d->lips.end(), [](const live::Syllable& a, const live::Syllable& b) { return a.frame < b.frame; });
                std::set<int> numbers{0, live::kBlinkClip};
                if (!d->lips.empty()) numbers.insert({1, 2, 3, 4, 5, 6, 7});  // the mouths a i i_small u e o n
                for (const live::FaceKey& k : d->face_keys) {
                    const auto it = face_presets.find(k.preset);
                    if (it != face_presets.end()) {
                        for (const live::FaceClip& c : it->second) numbers.insert(c.clip);
                    }
                }
                for (int n : numbers) {
                    auto c = std::make_unique<Dancer::Facial>();  // the motion points into its file: keep both in place
                    c->number = n;
                    const std::string path = member::FacialPath(vfs, d->member, n);
                    if (path.empty() || !vfs.Read(path, c->file, &error) || !bmar::ParseMotion(c->file, c->motion, &error)) continue;
                    d->facials.push_back(std::move(c));
                }
                LogInfo("live: member {} face: {} keys, {} syllables, {} facial clips", d->member, d->face_keys.size(),
                        d->lips.size(), d->facials.size());
            }
        }
        char cam[96];
        std::snprintf(cam, sizeof(cam), "live/%04d/%04d.pac/scene.pac/camera_anim_%04d_00_main.bscam", opt.song, opt.song, opt.song);
        has_camera = vfs.Read(cam, camera_file, &error) && bscm::Parse(camera_file, camera, &error);
        if (!has_camera) LogWarn("live: camera {}: {}", cam, error);
        std::string loops;
        for (const auto& l : stage_loops) loops += (loops.empty() ? "" : ", ") + l->name;
        LogInfo("live scene: stage {} ({}; loops: {}), {} members dancing, camera {}", opt.stage, stage_path,
                loops.empty() ? "none" : loops, dancers.size(), has_camera ? cam : "fixed");
    }

    // `now_ms`: audio time. The dance (and camera) clock runs `start_frame` ahead of the music: frames before it are
    // the stage intro, which the port skips (shortcut: the music starts at once; play the intro first when the
    // pre-music flow is built)
    // The camera's position from its projection x view: the point the x, y and w rows send to 0
    static Vec3 CameraCentre(const Mat4& vp) {
        const int rows[3] = {0, 1, 3};
        float a[3][3], b[3];
        for (int i = 0; i < 3; ++i) {
            for (int c = 0; c < 3; ++c) a[i][c] = vp(rows[i], c);
            b[i] = -vp(rows[i], 3);
        }
        const auto det3 = [](const float m[3][3]) {
            return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                   m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
        };
        const float d = det3(a);
        if (std::abs(d) < 1e-12f) return {};
        float out[3];
        for (int c = 0; c < 3; ++c) {
            float m[3][3];
            for (int i = 0; i < 3; ++i) {
                for (int k = 0; k < 3; ++k) m[i][k] = k == c ? b[i] : a[i][k];
            }
            out[c] = det3(m) / d;
        }
        return {out[0], out[1], out[2]};
    }

    // Her eyes toward her gaze key's target, as the game's gaze component (M22 T5, eboot FUN_00029F80 and the solver
    // FUN_0002A330): the target point by the key's kind (0 the camera; 1 the member in slot `target`; 2 her eyes plus a
    // direction of table 0x5E41F0, in stage space: the game's Y-up with +Z toward the audience, so 0 = ahead, slightly
    // down). Each eye measures the target in its own bone frame (forward -Y, up +Z), clamps the two angles to her
    // limits (facial_data.bin s_eye_control_data) and turns by the clamped angles x her scale (0.13-0.25), easing there
    // by 0.34 of the way per 60 fps frame. shortcuts: which clamp is vertical (the asymmetric one, [min_a, max_a]) is read
    // from the limits' shape, not the solver's Euler order; kind 1 looks at her head (the game's bones +0x419A /
    // +0x419C are not named); FUN_0001E390's weight is not applied. Every key turns the eyes, easing by its letter
    // ('e' 1.0, 'c' 0.08, else 0.34 per frame); between keys the gaze is off and they ease back to rest by 0.34
    // (the live listener FUN_000B8C00 -> FUN_000B9BD0 / FUN_000B9C40 -> FUN_00029C80, M22 T6 part 7). A target member
    // who isn't there leaves the game's target at the stage origin
    // The solver's two angles for one eye (FUN_0002A330, M22 T8), in the game's Y-up world (port (x, y, z) -> (x, z, -y)):
    // `ahead` (the bone's -Y) and the way to the target, both turned by -atan2(ahead.x, ahead.z) about up; the
    // shortest-arc rotation between them (FUN_0049C6E0) as XYZ Euler angles (FUN_0049C580); the pair turned by the
    // eye's roll (the third Euler angle of the arc from its +Z, turned the same way, to world up); then the first
    // clamped to [min_a, max_a] and the second to [-b, b], both x scale. `v` pitches the bone, `h` yaws it.
    static void EyeAngles(Vec3 y, Vec3 z, Vec3 to, const live::EyeControl& lim, float& v, float& h) {
        const auto game = [](Vec3 p) { return Normalize(Vec3{p.x, p.z, -p.y}); };
        const auto arc = [](Vec3 a, Vec3 b) {  // FUN_0049C6E0: (x, y, z, w)
            const float d = Dot(a, b);
            if (std::abs(d) <= 0.99999f) {
                const float s = 1 / std::sqrt(2 * d + 2);
                const Vec3 c = Cross(a, b);
                return std::array<float, 4>{c.x * s, c.y * s, c.z * s, (2 * d + 2) * 0.5f * s};
            }
            if (d > 0) return std::array<float, 4>{0, 0, 0, 1};
            Vec3 c = Cross(a, {0, 0, 1});  // opposite: a half turn about any axis across a
            if (Dot(c, c) <= 1e-7f) c = Cross(a, {1, 0, 0});
            c = Normalize(c);
            return std::array<float, 4>{c.x, c.y, c.z, 0};
        };
        const auto euler = [](const std::array<float, 4>& q) {  // FUN_0049C580
            const float qx = q[0], qy = q[1], qz = q[2], qw = q[3];
            const float s = std::clamp(2 * (qx * qz + qy * qw), -1.0f, 1.0f);
            if (s > 0.99995f || s < -0.99995f) {
                return Vec3{std::atan2(2 * qy * qz + 2 * qx * qw, 1 - 2 * qx * qx - 2 * qz * qz), std::asin(s), 0};
            }
            return Vec3{std::atan2(2 * qx * qw - 2 * qy * qz, 1 - 2 * qx * qx - 2 * qy * qy), std::asin(s),
                        std::atan2(2 * qz * qw - 2 * qx * qy, 1 - 2 * qy * qy - 2 * qz * qz)};
        };
        const Vec3 ahead = game(Vec3{-y.x, -y.y, -y.z});
        const float yaw = std::atan2(ahead.x, ahead.z), s = std::sin(yaw), c = std::cos(yaw);
        const auto turn = [&](Vec3 p) { return Vec3{p.x * c - p.z * s, p.y, p.x * s + p.z * c}; };
        const Vec3 e = euler(arc(turn(ahead), turn(game(to))));
        const float roll = euler(arc(turn(game(z)), {0, 1, 0})).z, rs = std::sin(roll), rc = std::cos(roll);
        v = std::clamp(rc * e.x - rs * e.y, lim.min_a, lim.max_a) * lim.scale;
        h = std::clamp(rs * e.x + rc * e.y, -lim.b, lim.b) * lim.scale;
    }

    void Gaze(Dancer& d, Vec3 camera, float face_frame) {
        static constexpr float kDirections[8][3] = {{0, -0.1f, 1}, {1, -0.1f, 1}, {1, -0.1f, 0}, {1, -0.1f, -1},
                                                    {0, -0.1f, -1}, {-1, -0.1f, -1}, {-1, -0.1f, 0}, {-1, -0.1f, 1}};
        static const char* const kEyes[2] = {"Bip001_eye_L_ctrl", "Bip001_eye_R_ctrl"};
        const live::EyeControl& lim = d.eye_control;
        if (lim.scale <= 0) return;
        const live::GazeKey* key = live::GazeAt(d.gaze, face_frame);
        // M23 T1/T2: Finale Focus (FUN_000B8930): she and the key's flagged members look into the camera at once (an
        // override gaze, mode 1, ease 1.0); the others' gaze is off. View Live Show's Member camera (mode 6,
        // FUN_000B3AC0): every member's timeline gaze gives way to random glances at the camera
        bool at_camera = false, gaze_off = false;
        if (focus.mode == 2 && focus.dancer < dancers.size()) {
            const live::FocusKey& k = focus_keys[size_t(focus.slot)];
            const int slot = live::FaceSlot(d.member);
            at_camera = dancers[focus.dancer].get() == &d || (slot >= 1 && slot <= 11 && k.also[size_t(slot - 1)]);
            gaze_off = !at_camera;
        } else if (view_camera == 1) {
            at_camera = glance_on > 0, gaze_off = !at_camera;
        }
        if (at_camera || gaze_off) key = nullptr;
        Mat4 w[2];
        if (!d.model.NodeMatrix(kEyes[0], w[0]) || !d.model.NodeMatrix(kEyes[1], w[1])) return;
        const Vec3 pos[2] = {TransformPoint(w[0], {0, 0, 0}), TransformPoint(w[1], {0, 0, 0})};
        const bool active = key != nullptr || at_camera;
        Vec3 target = camera;
        if (key && key->kind == 1) {
            target = {0, 0, 0};
            for (const auto& o : dancers) {
                if (live::FaceSlot(o->member) != key->target) continue;
                Vec3 l, r;  // bone 0: her eyes' midpoint; 1 and 2 (unnamed bones +0x419C / +0x419A): her head
                if (key->bone == 0 && o->model.NodePosition(kEyes[0], l) && o->model.NodePosition(kEyes[1], r)) {
                    target = {(l.x + r.x) / 2, (l.y + r.y) / 2, (l.z + r.z) / 2};
                } else {
                    o->model.NodePosition("Bip001_Head", target);
                }
            }
        } else if (key && key->kind == 2) {
            // the table vector in each eye bone's own frame (FUN_00031550: position + x row0 + y row1 + z row2 of the
            // bone's world matrix), the two points averaged (FUN_00029F80 mode 3). The eye's -Y is ahead and +Z up, so
            // the 8 entries ring the line of sight: 0 up, 2 and 6 the sides, 4 down (M22 T8)
            const float* t = kDirections[key->direction & 7];
            target = {0, 0, 0};
            for (int e = 0; e < 2; ++e) {
                const Vec3 p = TransformPoint(w[e], {t[0], t[1], t[2]});
                target = {target.x + p.x / 2, target.y + p.y / 2, target.z + p.z / 2};
            }
        }
        // the ease is set by the latest of: a 0x15 or 0x16 key's start (its letter: 'e' 1.0, 'c' 0.08, else 0.34) or end
        // (0.34); 0x16's percent scales the solved angles (gaze +0x60). shortcut: the game skips the percent during
        // Member and Finale Focus shots (FUN_0001E390: camera mode 6 or 7); the port always applies it
        const auto letter_rate = [](char c) { return c == 'e' ? 1.0f : c == 'c' ? 0.08f : 0.34f; };
        float rate = 0.34f, latest = -1e9f;
        const auto consider = [&](float at, float r) {
            if (at <= face_frame && at >= latest) latest = at, rate = r;
        };
        for (const live::GazeKey& g : d.gaze) {
            consider(float(g.frame + g.length) - live::kKeyEndLead, 0.34f), consider(float(g.frame), letter_rate(g.flag));
        }
        for (const live::SpanKey& g : d.gaze_scale) {
            consider(float(g.frame + g.length) - live::kKeyEndLead, 0.34f), consider(float(g.frame), letter_rate(g.flag));
        }
        if (at_camera && focus.mode == 2) rate = 1.0f;
        // FUN_0001E390: no 0x16 strength in View Live Show's Member and View cameras (game modes 6 and 7)
        const live::SpanKey* strength = view_camera ? nullptr : live::SpanAt(d.gaze_scale, face_frame);
        const float scale = strength ? float(strength->value) / 100.0f : 1.0f;
        const float ease = 1 - std::pow(1 - rate, std::max(0.0f, frame_dt) * 60);
        for (int e = 0; e < 2; ++e) {
            const Vec3 x = Normalize({w[e](0, 0), w[e](1, 0), w[e](2, 0)}), y = Normalize({w[e](0, 1), w[e](1, 1), w[e](2, 1)}),
                       z = Normalize({w[e](0, 2), w[e](1, 2), w[e](2, 2)});
            float want_v = 0, want_h = 0;
            if (active) EyeAngles(y, z, target - pos[e], lim, want_v, want_h);
            want_v *= scale, want_h *= scale;
            float& v = d.eye_angles[e][0];
            float& h = d.eye_angles[e][1];
            v += (want_v - v) * ease, h += (want_h - h) * ease;
            // the solver's turn of the bone (FUN_0002A330's end): X' = cos h X + sin h Y, Y' = cos v (cos h Y - sin h X)
            // + sin v Z, Z' = sin v (sin h X - cos h Y) + cos v Z: yaw h about +Z, then pitch v about the new X
            const float ch = std::cos(h), sh = std::sin(h), cv = std::cos(v), sv = std::sin(v);
            const float local[3][3] = {{ch, -sh * cv, sh * sv}, {sh, ch * cv, -ch * sv}, {0, sv, cv}};
            const Vec3 basis[3] = {x, y, z};
            Mat4 rot;  // basis * local * basis^T
            for (int i = 0; i < 3; ++i) {
                for (int j = 0; j < 3; ++j) {
                    float sum = 0;
                    for (int k = 0; k < 3; ++k) {
                        for (int l = 0; l < 3; ++l) {
                            const float bik = k == 0 ? (&basis[0].x)[i] : k == 1 ? (&basis[1].x)[i] : (&basis[2].x)[i];
                            const float bjl = l == 0 ? (&basis[0].x)[j] : l == 1 ? (&basis[1].x)[j] : (&basis[2].x)[j];
                            sum += bik * local[k][l] * bjl;
                        }
                    }
                    rot(i, j) = sum;
                }
            }
            d.model.RotateNode(kEyes[e], rot);
        }
    }

    Mat4 last_view_proj;  // the camera of the last Draw (the skill effects are projected with it)
    // A member's root (Bip001_Hips) in the port's stage space, as last posed
    bool Root(int member, Vec3& out) const {
        for (const auto& d : dancers) {
            if (d->member == member) return d->model.NodePosition("Bip001_Hips", out);
        }
        return false;
    }

    void Draw(Renderer& renderer, double now_ms, float start_frame, const CameraRig* rig = nullptr) {
        frame_dt = last_draw_ms < 0 ? 0 : float(std::clamp((now_ms - last_draw_ms) / 1000.0, 0.0, 0.1));
        last_draw_ms = now_ms;
        const float frame = float(std::max(0.0, now_ms) / 1000.0 * 60.0) + start_frame;  // dance and camera clock, 60 fps
        for (auto& d : dancers) {
            std::vector<bmar::Layer> layers;
            if (d->has_dance) layers.push_back({&d->dance, frame});
            // the mouth layer, the game's mixer (live::MouthAt, M22 T2): the sung clips (1-7) on the chart's clock 180 ms
            // ahead (live::LipFrame), and clip 0, the closed default, fading out under them. µ's clip 0 holds shape 0
            // (_face_default); Aqours' and Saint Snow's is empty
            const live::MouthWeights mouth = live::MouthAt(d->lips, live::LipFrame(std::max(0.0, now_ms), lead_in_ms) + lip_shift);
            // her face keys, on the chart's clock (live::FaceFrame, M22). Their mouth poses fall between her sung lines;
            // like the sung mouth they make the closed default yield. shortcut: by their weight, not through the mixer
            const std::vector<live::FaceClip> keyed = live::FaceClipsAt(d->face_keys, face_presets,
                                                                        live::FaceFrame(std::max(0.0, now_ms), lead_in_ms));
            float keyed_mouth = 0;
            for (const live::FaceClip& c : keyed) {
                if (c.clip != 0 && live::IsMouthClip(c.clip)) keyed_mouth = std::max(keyed_mouth, c.weight);
            }
            if (const bmar::Motion* m = d->FacialClip(0)) layers.push_back({m, m->frames, mouth[0] * (1 - keyed_mouth)});
            // the keys' clips play from the key's start at its speed and hold their last frame (a blink 0 -> 1 -> 0 over 10 frames,
            // the eyes closing over 6)
            const float face_now = live::FaceFrame(std::max(0.0, now_ms), lead_in_ms);
            bool wink = false;
            for (const live::FaceClip& c : keyed) {
                wink |= c.clip >= 102 && c.clip <= 105;
                if (const bmar::Motion* m = d->FacialClip(c.clip)) {
                    layers.push_back({m, std::clamp((face_now - c.start) * c.speed, 0.0f, m->frames), c.weight});
                }
            }
            // her timed blink, on outside her 0x14 keys (M22 T8; most songs hold them off for the whole song). While a
            // wink shows the game asks for clip 304 / 305, which no member has, so nothing blinks then
            d->blinker.Step(std::clamp(face_now - d->blink_face, 0.0f, 6.0f), !live::SpanAt(d->blinks_off, face_now), blink_random);
            d->blink_face = face_now;
            if (const bmar::Motion* m = d->FacialClip(live::kBlinkClip); m && !wink && d->blinker.ClipFrame() >= 0) {
                layers.push_back({m, std::min(d->blinker.ClipFrame(), m->frames), 1.0f});
            }
            // shortcut: each mouth clip at its last frame (the full shape); the game plays it from frame 0 (FUN_000246B0;
            // "a" opens over frames 0-6), which would make the port's mouths slower, so only if they look too quick
            for (int c = 1; c < int(mouth.size()); ++c) {
                if (mouth[size_t(c)] <= 0) continue;
                if (const bmar::Motion* m = d->FacialClip(c)) layers.push_back({m, m->frames, mouth[size_t(c)]});
            }
            d->model.Pose(renderer, layers);
        }
        if (has_stage && !stage_loops.empty()) {
            std::vector<bmar::Layer> layers;
            for (const auto& l : stage_loops) layers.push_back({&l->motion, std::fmod(frame, l->motion.frames)});
            stage.Pose(renderer, layers);
        }
        const float aspect = float(renderer.Width()) / float(std::max(1, renderer.Height()));
        Vec3 head{}, eye_l{}, eye_r{};
        Mat4 view_proj;
        const auto set_camera = [&](const Mat4& m) { view_proj = m, renderer.SetCamera(m); };
        const Dancer* focused = focus.mode && focus.dancer < dancers.size() ? dancers[focus.dancer].get() : nullptr;
        Vec3 root{};
        if (focused) focused->model.NodePosition("Bip001_Hips", root);
        if (focus.mode != 2) finale_look_set = false;
        if (focused && focus.mode == 1 && focused->has_focus_clips) {
            // Member Focus (camera mode 3, FUN_000B6490 / FUN_000B5590): her clip, in then loop, placed at her anchor
            // (the clips are authored around her: the eye ends 2.22 m in front of her, 1.59 m up, an 11.4 deg lens).
            // shortcuts: the anchor is her root now (the game samples her position 8 frames ahead) on the floor (z 0);
            // the yaw index p (0 / -27 / +27 deg, the hit event's field [7]) is not known, so 0; the lift when another
            // member blocks her is not done
            const float t = float((now_ms - focus.start_ms) * 0.06);
            bscm::Pose pose = t < focused->focus_in.frames
                                  ? bscm::Sample(focused->focus_in, t)
                                  : bscm::Sample(focused->focus_loop, std::fmod(t - focused->focus_in.frames, std::max(1.0f, focused->focus_loop.frames)));
            pose.position = {pose.position.x + root.x, pose.position.y, pose.position.z - root.y};  // + her anchor in Y-up
            set_camera(Perspective(pose.fov_deg * 3.14159265f / 180.0f, aspect, 0.1f, 500.0f) * bscm::ViewMatrix(pose));
        } else if (focused && focus.mode == 2 && focus_keys[size_t(focus.slot)].frame >= 0) {
            // Finale Focus (camera mode 5, FUN_000B4020): the eye fixed at the key's point, the key's lens; the look-at on
            // her (root x / y, head height) eased by 0.1 per frame (s_CameraLastCutParam[0]), plus the key's offset.
            // shortcuts: her root now, not 8 frames ahead; the ±3 mm sway and the key's roll (0 in the songs read) left out
            const live::FocusKey& k = focus_keys[size_t(focus.slot)];
            Vec3 head{};
            focused->model.NodePosition("Bip001_Head", head);
            const Vec3 base{root.x, root.y, head.z};
            if (!finale_look_set) finale_look = base, finale_look_set = true;
            const float ease = 1 - std::pow(0.9f, std::max(0.0f, frame_dt) * 60);
            finale_look = {finale_look.x + (base.x - finale_look.x) * ease, finale_look.y + (base.y - finale_look.y) * ease,
                           finale_look.z + (base.z - finale_look.z) * ease};
            const Vec3 look{finale_look.x + k.offset[0], finale_look.y - k.offset[2], finale_look.z + k.offset[1]};
            const Vec3 at{k.eye[0], -k.eye[2], k.eye[1]};  // game (x, y up, z to the audience) -> port (x, -z, y)
            set_camera(Perspective(k.fov * 3.14159265f / 180.0f, aspect, 0.05f, 500.0f) * LookAt(at, look, {0, 0, 1}));
        } else if (rig && rig->mode == 1 && size_t(rig->member) < dancers.size() &&
            dancers[size_t(rig->member)]->model.NodePosition("Bip001_Head", head)) {
            // her facing from the line between her eyes (left minus right points to her left; the front is that
            // crossed with up), turned into a yaw and eased so the camera follows her turns without snapping
            const SceneModel& m = dancers[size_t(rig->member)]->model;
            if (m.NodePosition("Bip001_eye_L_ctrl", eye_l) && m.NodePosition("Bip001_eye_R_ctrl", eye_r)) {
                const Vec3 front = Cross(eye_l - eye_r, {0, 0, 1});
                if (front.x * front.x + front.y * front.y > 1e-8f) {
                    const float want = std::atan2(front.x, -front.y);
                    float d = std::remainder(want - facing, 6.2831853f);
                    if (rig->member != facing_member) d = want - facing, facing_member = rig->member;  // a new member: at once
                    facing += d * std::min(1.0f, frame_dt * 3.0f);
                }
            }
            set_camera(CameraRig::Look(rig->member_orbit, head, 0.55f, aspect, facing));
        } else if (rig && rig->mode == 2) {
            set_camera(CameraRig::Look(rig->view_orbit, {0, 0, 1.0f}, 0.70f, aspect));
        } else if (rig && rig->mode == 3 && rig->has_shot) {  // Live Show Medley's interval shot (M29 T3)
            set_camera(CameraRig::Interval(rig->shot, rig->shot_t, aspect));
        } else if (rig && rig->mode == 3) {
            // no shot for this stage: M16's beach shot on st102's grounds (shadPS4 work/m16/shad/next)
            set_camera(Perspective(0.55f, aspect, 0.1f, 500.0f) *
                               LookAt({-40.5f, 2.6f, 0.6f}, {-46.5f, 2.6f, -0.05f}, {0, 0, 1}));
        } else if (has_camera) {
            const bscm::Pose pose = bscm::Sample(camera, frame);
            set_camera(Perspective(pose.fov_deg * 3.14159265f / 180.0f, aspect, 0.1f, 500.0f) * bscm::ViewMatrix(pose));
        } else {  // fixed front view; Z-up world, models face -Y
            set_camera(Perspective(0.70f, aspect, 0.1f, 500.0f) * LookAt({0, -6.0f, 1.4f}, {0, 0, 1.0f}, {0, 0, 1}));
        }
        last_view_proj = view_proj;
        const Vec3 eye = CameraCentre(view_proj);
        const float face_frame = live::FaceFrame(std::max(0.0, now_ms), lead_in_ms);
        view_camera = focus.mode ? 0 : rig && (rig->mode == 1 || rig->mode == 2) ? rig->mode : 0;
        if (view_camera == 1) {  // FUN_000B3AC0: look 60-120 frames, then 120-420 frames not (the game's generator)
            const float frames = std::max(0.0f, frame_dt) * 60;
            if (glance_on > 0) {
                glance_on -= frames;
            } else if (glance_off > 0) {
                glance_off -= frames;
            } else {
                glance_on = 60 + blink_random.Next() * 60, glance_off = 120 + blink_random.Next() * 300;
            }
        }
        for (auto& d : dancers) Gaze(*d, eye, face_frame);
        if (has_stage) stage.Draw(renderer, Mat4{}, screens.empty() ? nullptr : &screens);
        for (auto& d : dancers) d->model.Draw(renderer, Mat4{});
    }

    void Release(Renderer& renderer) {
        renderer.Release(screen_texture);
        stage.Release(renderer);
        for (auto& d : dancers) d->model.Release(renderer);
    }
};

// --lyrics-debug (M22 T1): a corner list of each singer's current syllable on the music clock (plus the [ ] shift),
// and a log line whenever a singer's syllable changes, to compare the lip-sync data with the singing
struct LyricsOverlay {
    static constexpr const char* kMouth[8] = {"-", "a", "i", "i_small", "u", "e", "o", "n"};
    Texture texture;
    int width = 0, height = 0;
    std::string shown;
    std::vector<const live::Syllable*> last;  // per dancer

    void Draw(Renderer& r, const UiText& text, const LiveScene& scene, double now_ms) {
        const float frame = live::LipFrame(std::max(0.0, now_ms), scene.lead_in_ms) + scene.lip_shift;
        last.resize(scene.dancers.size(), nullptr);
        char line[160];
        std::snprintf(line, sizeof(line), "lip frame %.0f   shift %+.0f   ([ and ] shift, Backslash resets)", frame, scene.lip_shift);
        std::string all = line;
        for (size_t i = 0; i < scene.dancers.size(); ++i) {
            const LiveScene::Dancer& d = *scene.dancers[i];
            if (d.lips.empty()) continue;
            const live::Syllable* s = live::SyllableAt(d.lips, frame);
            if (s != last[i] && s) {
                LogInfo("lyrics: member {} frame {} part {} '{}' {}", d.member, s->frame, s->part, s->romaji, kMouth[s->mouth]);
            }
            last[i] = s;
            std::snprintf(line, sizeof(line), "\nmember %2d  part 1+%-2d   %-6s %-7s %s", d.member, d.lip_part,
                          s ? s->romaji.c_str() : "", s ? kMouth[s->mouth] : "", s ? (s->part == 1 ? "(part 1)" : "") : "");
            all += line;
        }
        if (all != shown) {
            shown = all;
            TextStyle style;
            style.color = 0xFFFFFFFF;
            style.outline = true;
            style.outline_color = 0xFF000000;
            TextBitmap bitmap;
            if (text.Render(style, all, 30, bitmap)) {
                btx::Image image;
                image.width = uint32_t(bitmap.width);
                image.height = uint32_t(bitmap.height);
                image.levels = {{image.width, image.height, image.width * 4, 0, uint64_t(bitmap.bgra.size())}};
                image.data = bitmap.bgra;
                image.chain_size = bitmap.bgra.size();
                r.Release(texture);
                width = height = 0;
                if (r.Upload(image, texture, nullptr)) width = bitmap.width, height = bitmap.height;
            }
        }
        if (width) r.DrawTexture(texture, 24, 24, float(width), float(height));
    }
    void Release(Renderer& r) { r.Release(texture); }
};

const float kGradeColor[live::kGrades][4] = {
    {1.0f, 0.85f, 0.2f, 1}, {1.0f, 0.45f, 0.7f, 1}, {0.4f, 0.9f, 0.5f, 1}, {0.35f, 0.5f, 1.0f, 1}, {0.5f, 0.5f, 0.55f, 1}};

// The skill banner: ui2/90_ingame uil0005_ActiveSkillLayout00 places six uip0018_ActiveSkill00 (a plate of
// ui_ingame_skill_frame00 and a name of ui_ingame_skill_text00_T); the port uses the four at the top (_00-_03; _04/_05
// at the bottom corners are a guess for the support players). The name atlas has 4 x 10 cells (320 x 48 px) by kind.
const std::string kSkillHud = "uil0005_ActiveSkillLayout00";

// View Live Show's HUD (M12 P4; shadPS4 work/m12/shad2/v03-v11): ui2/90_ingame uil0002_LiveView00. The camera bar
// (uip0010: "Camera: R1 MV >> Member >> View", the current mode lit), one key-help part per mode (uip0011-0013), the
// Take Photo / Info ON/OFF buttons (uip0014), the member icons of the Member camera (uip0017), the photo counter
// (uip0015) and up to five thumbnails (uip0016), and the song name (uip0005_Songname_00).
const std::string kLiveViewHud = "uil0002_LiveView00";
constexpr const char* kCameraModeNames[3] = {"MV", "Member", "View"};
// Live Show Medley's HUD (M16 R4; shadPS4 work/m16/shad/c0): L1/R1 Previous/Next song (uip0047), Info ON/OFF
// (uip0046) and the song name (uip0005_Songname); the title band between songs is uil0003_LiveTitle00 (uip0030: a plate
// per group, the title and the credits)
const std::string kMedleyHud = "uil0004_MedleyMode00";
const std::string kMedleyTitle = "uil0003_LiveTitle00/uip0030_LiveTitle00";
constexpr double kMedleyTitleS = 5.0;  // the eboot's 300 frames (FUN_000bab10, analysis 202611231426)
// Special Effect Shower / Frame (M23 T4; analysis/202612011637-m23-live-camera-and-effects/). At the live's start each
// Shower (36) or Frame (37) card collects rows of live_params.bin s_skillEffectShower / s_skillEffectFrame (effect id,
// 9 / 12, member, group mask) whose group mask has the card member's group and whose member is 0 or hers; one row of
// each pool goes to a random timed skill, the rest of the timed skills get random rows (FUN_000AE3F0). When the skill
// fires its effect plays for the skill's length (FUN_000BBE40 -> FUN_0023A370) at a member's position, unrotated
// (T3 part 7). The particles are drawn over the 3D scene, projected with its camera.
struct SkillEffects {
    struct Asset {
        efx::Effect fx;
        std::vector<Texture> textures;  // by the effect's texture references; gpu null = missing
        bool frame = false;             // a Frame effect
    };
    struct Playing {
        int effect = 0, member = 0;
        double start_ms = 0, until_ms = 0;
        live::EffectPlayer player;
    };
    std::map<int, Asset> assets;   // effect id ->
    std::map<int, int> picks;      // skill index -> effect id
    std::vector<Playing> playing;
    std::map<std::array<int, 5>, GpuMesh> cells;  // (columns, rows, cell, flip u, flip v) -> a unit quad on that cell

    // shortcut: the group bit by the member's number (µ's 1, Aqours 2, Saint Snow 4; FUN_0001E460 not read)
    static uint32_t GroupBit(int member) { return member > 20 ? 4u : member > 10 ? 2u : 1u; }

    void Setup(Renderer& r, const Vfs& vfs, const std::vector<live::Skill>& skills) {
        std::vector<uint8_t> file;
        std::vector<blbn::Symbol> symbols;
        if (!vfs.Read("common/common.pac/live_common.pac/live_params.bin", file) || !blbn::Parse(file, symbols)) return;
        std::vector<int> pools[2];  // 0 Shower, 1 Frame
        for (const live::Skill& s : skills) {
            if (s.kind != 36 && s.kind != 37) continue;
            const blbn::Symbol* t = blbn::Find(symbols, s.kind == 36 ? "s_skillEffectShower" : "s_skillEffectFrame");
            const int member = s.card / 10000;
            for (size_t o = 0; t && o + 16 <= t->data.size(); o += 16) {
                int32_t row[4];
                std::memcpy(row, t->data.data() + o, 16);
                std::vector<int>& pool = pools[s.kind == 37];
                if ((uint32_t(row[3]) & GroupBit(member)) && (row[2] == 0 || row[2] == member) &&
                    std::find(pool.begin(), pool.end(), row[0]) == pool.end()) {
                    pool.push_back(row[0]);
                }
            }
        }
        std::vector<int> timed;
        for (size_t i = 0; i < skills.size(); ++i) {
            if (skills[i].duration_ms > 0) timed.push_back(int(i));
        }
        live::Xorshift128 random;
        // one row of each pool to a random timed skill (Shower first; shortcut: the game's coin flip when there are
        // fewer timed skills than pools is not kept), then the rest from both pools (its exact draw not read)
        for (int pool = 0; pool < 2; ++pool) {
            if (pools[pool].empty() || timed.empty()) continue;
            const size_t k = size_t(random.Next() * float(timed.size())) % timed.size();
            picks[timed[k]] = pools[pool][size_t(random.Next() * float(pools[pool].size())) % pools[pool].size()];
            timed.erase(timed.begin() + std::ptrdiff_t(k));
        }
        std::vector<int> all = pools[0];
        all.insert(all.end(), pools[1].begin(), pools[1].end());
        for (int skill : all.empty() ? std::vector<int>{} : timed) picks[skill] = all[size_t(random.Next() * float(all.size())) % all.size()];
        for (const auto& [skill, id] : picks) {
            if (assets.contains(id)) continue;
            Asset& a = assets[id];
            a.frame = std::find(pools[1].begin(), pools[1].end(), id) != pools[1].end();
            char prefix[16];
            std::snprintf(prefix, sizeof(prefix), "ef_%03d_", id);
            const std::string archive = FindEntry(vfs, "effect/ef.pac", prefix);
            const std::string name = archive.substr(archive.rfind('/') + 1, archive.rfind(".efxa") - archive.rfind('/') - 1);
            std::string error;
            if (archive.empty() || !vfs.Read(archive + "/" + name, file, &error) || !efx::Parse(file, a.fx, &error)) {
                LogWarn("live: skill effect {}: {}", id, archive.empty() ? "not found" : error);
                continue;
            }
            for (const std::string& t : a.fx.textures) {
                Texture tex;
                btx::Image image;
                if ((vfs.Read(archive + "/" + t, file) || vfs.Read("effect/ef_common.pac/" + t + ".btx", file)) &&
                    btx::Parse(file, image) && r.Upload(image, tex, nullptr)) {
                    a.textures.push_back(tex);
                } else {
                    LogWarn("live: skill effect {}: texture {} not found", name, t);
                    a.textures.push_back({});
                }
            }
            LogInfo("live: skill effect {} ({}): {} emitters, {} textures, for skill {}", id, name, a.fx.emitters.size(),
                    a.fx.textures.size(), skill + 1);
        }
    }

    void Fire(int skill, int member, double start_ms, double until_ms) {
        const auto pick = picks.find(skill);
        if (pick == picks.end()) return;
        const auto asset = assets.find(pick->second);
        if (asset == assets.end() || asset->second.fx.emitters.empty()) return;
        // a Frame (M24 T3 part 1: the camera manager's FUN_000B6730 / FUN_000B53E0) plays at the screen's centre in
        // display pixels; a new one stops the one playing
        const bool frame = asset->second.frame;
        if (frame) {
            for (Playing& q : playing) {
                if (assets.at(q.effect).frame) q.until_ms = std::min(q.until_ms, start_ms);
            }
        }
        Playing p{pick->second, member, start_ms, until_ms, {}};
        p.player.Start(&asset->second.fx, uint32_t(start_ms));
        playing.push_back(std::move(p));
        if (frame) LogInfo("live: skill effect {} (Frame) on the screen until {:.0f} ms", pick->second, until_ms);
        else LogInfo("live: skill effect {} on member {} until {:.0f} ms", pick->second, member, until_ms);
    }

    const GpuMesh& Cell(Renderer& r, int columns, int rows, int cell, bool flip_u, bool flip_v) {
        GpuMesh& m = cells[{columns, rows, cell, flip_u, flip_v}];
        if (!m.vertices) {
            const float c = float(cell % columns), w = 1.0f / float(columns), h = 1.0f / float(rows), rw = float(cell / columns);
            float u0 = c * w, u1 = u0 + w, v0 = rw * h, v1 = v0 + h;
            if (flip_u) std::swap(u0, u1);
            if (flip_v) std::swap(v0, v1);
            const MeshVertex quad[4] = {{{-0.5f, 0.5f, 0}, {0, 0, 1}, {u0, v0}}, {{0.5f, 0.5f, 0}, {0, 0, 1}, {u1, v0}},
                                        {{0.5f, -0.5f, 0}, {0, 0, 1}, {u1, v1}}, {{-0.5f, -0.5f, 0}, {0, 0, 1}, {u0, v1}}};
            const uint16_t indices[6] = {0, 1, 2, 0, 2, 3};
            r.CreateMesh(quad, indices, false, m, nullptr);
        }
        return m;
    }

    // Steps every playing effect and draws its particles over the 3D scene (before the HUD): a Shower at the member's
    // root, projected with the scene's camera (metres); a Frame in screen space, its origin the screen's centre, y up,
    // in display pixels (FUN_000B53E0: the identity matrix moved by half the display size).
    // shortcuts: the display is taken as 1920 x 1080 scaled to the window's height; the Frame's layer (flag 0x400C) is
    // not traced, so it is drawn with the Showers; blend modes other than 0 (alpha) and 2 (additive) are drawn alpha
    // (no skill effect uses them); no depth test against the scene
    template <class Scene> void Draw(Renderer& r, const Scene& scene, double now_ms, float frames) {
        const Mat4& vp = scene.last_view_proj;
        const float width = float(std::max(1, r.Width())), height = float(std::max(1, r.Height()));
        const float aspect = height / width, pixel = height / 1080;
        for (Playing& p : playing) {
            const double length = std::max(1.0, p.until_ms - p.start_ms);
            p.player.Step(frames, float(std::clamp((now_ms - p.start_ms) / length, 0.0, 1.0)), now_ms < p.until_ms);
            const Asset& a = assets.at(p.effect);
            Vec3 root{};
            if (!a.frame && !scene.Root(p.member, root)) continue;
            for (const live::Particle& q : p.player.Particles()) {
                const efx::Emitter& e = a.fx.emitters[size_t(q.emitter)];
                if (e.texture < 0 || size_t(e.texture) >= a.textures.size() || !a.textures[size_t(e.texture)].gpu) continue;
                const float t = q.age / q.life;
                const auto curve = [&](uint32_t target, float fallback) {
                    const efx::Curve* c = e.Find(target);
                    return c ? c->At(t) : fallback;
                };
                const auto [w, h] = live::EffectPlayer::Size(e, q);
                const float rad = q.rotation * 3.14159265f / 180, cs = std::cos(rad), sn = std::sin(rad);
                Mat4 m;  // unit quad -> clip: scale, rotate about z, place
                if (a.frame) {
                    const float sx = 2 * pixel / width, sy = 2 * pixel / height;
                    m(0, 0) = sx * w * cs, m(0, 1) = -sx * h * sn, m(0, 3) = sx * q.pos[0];
                    m(1, 0) = sy * w * sn, m(1, 1) = sy * h * cs, m(1, 3) = sy * q.pos[1];
                } else {
                    // effect space (Y up) -> the port's stage (x, -z, y), at her root
                    const float wx = root.x + q.pos[0], wy = root.y - q.pos[2], wz = root.z + q.pos[1];
                    const float cx = vp(0, 0) * wx + vp(0, 1) * wy + vp(0, 2) * wz + vp(0, 3);
                    const float cy = vp(1, 0) * wx + vp(1, 1) * wy + vp(1, 2) * wz + vp(1, 3);
                    const float cw = vp(3, 0) * wx + vp(3, 1) * wy + vp(3, 2) * wz + vp(3, 3);
                    if (cw <= 0.05f) continue;
                    const float ew = w * vp(1, 1) / cw, eh = h * vp(1, 1) / cw;  // clip-space size at this depth
                    m(0, 0) = ew * cs * aspect, m(0, 1) = -eh * sn * aspect, m(0, 3) = cx / cw;
                    m(1, 0) = ew * sn, m(1, 1) = eh * cs, m(1, 3) = cy / cw;
                }
                if (w <= 0 || h <= 0) continue;
                m(2, 2) = 1, m(3, 3) = 1;
                const int cell = live::EffectPlayer::Cell(e, q);
                r.DrawUiMesh(Cell(r, std::max(1, e.columns), std::max(1, e.rows), cell, q.flip_u, q.flip_v),
                             &a.textures[size_t(e.texture)], m,
                             {curve(0x302, 1.0f), curve(0x303, 1.0f), curve(0x304, 1.0f), curve(0x300, 1.0f)}, {0, 0},
                             1e9f, {0, 0, 0, 0}, e.blend == 2);
            }
        }
        std::erase_if(playing, [](const Playing& p) { return p.player.Done(); });
    }
};

// `finale`: the MV camera's "L1 Launch Finale Focus" box, -1 hidden (no HR card), 0 OFF, 1 ON
void ApplyLiveViewHud(UiScreen& hud, int mode, int photos, const std::vector<int>& members = {}, int focus = 0,
                      int finale = -1) {
    const std::string bar = kLiveViewHud + "/uip0010_CameraModeInfo00";
    static constexpr const char* kNodes[3] = {"cam_mv", "cam_member", "cam_view"};
    for (int m = 0; m < 3; ++m) {
        hud.HideNode(bar, std::string(kNodes[m]) + "_on", m != mode);
        hud.HideNode(bar, std::string(kNodes[m]) + "_off", m == mode);
    }
    // the MV camera's box (uip0011: "L1 Launch Finale Focus ON / OFF", "MV Camera"), only with the member's HR card
    // (shadPS4 shad2/v03 had none; the user's PS4 pictures of 2026-12-03 show it in MV mode only)
    const std::string mv = kLiveViewHud + "/uip0011_MvCameraInfo00";
    hud.HideInstance(mv, mode != 0 || finale < 0);
    hud.HideNode(mv, "mvc_finale_on", finale != 1);
    hud.HideNode(mv, "mvc_finale_off", finale == 1);
    hud.HideInstance(kLiveViewHud + "/uip0012_MembCameraInfo00", mode != 1);
    hud.HideInstance(kLiveViewHud + "/uip0013_ViewCameraInfo00", mode != 2);
    hud.HideInstance(kLiveViewHud + "/uip0017_CharaOrder00", mode != 1);
    hud.HideInstance(kLiveViewHud + "/uip0020_Warning00", true);
    // the Member camera's members, from the left, with the camera icon over the followed one; ui_medley_ch_icon00 has
    // 5 x 4 cells in member order (µ's 1-9, Aqours 11-19, Saint Snow 21-22)
    const std::string order = kLiveViewHud + "/uip0017_CharaOrder00";
    for (int k = 0; k < 11; ++k) {
        char chara[24], icon[24];
        std::snprintf(chara, sizeof(chara), "focus_chara%02d", k);
        std::snprintf(icon, sizeof(icon), "focus_icon%02d", k);
        const bool on = size_t(k) < members.size();
        hud.HideNode(order, chara, !on);
        hud.HideNode(order, icon, !on || k != focus);
        if (!on) continue;
        const int m = members[size_t(k)], cell = m <= 9 ? m - 1 : m <= 19 ? m - 2 : m - 3;
        hud.SetMaterialUv(order, std::string(chara) + "_M", 0.2f * float(cell % 5), 0.25f * float(cell / 5));
    }
    // shortcut: "Photos" is the English label (message 657) in every language; the counter is the game's "n/5"
    hud.SetInstanceText(kLiveViewHud + "/uip0015_PhotoNamber00", 0, "Photos");
    hud.SetInstanceText(kLiveViewHud + "/uip0015_PhotoNamber00", 1, std::to_string(photos) + "/5");
    for (int k = 0; k < 5; ++k) {
        hud.HideNode(kLiveViewHud + "/uip0016_ScreenShot00", "screen_shot0" + std::to_string(k), k >= photos);
    }
}
// The set skill whose skill note this is (Note::skill = its slot), or null
const live::Skill* SkillOfSlot(const std::vector<live::Skill>& skills, int slot) {
    for (const live::Skill& s : skills) {
        if (slot >= 0 && s.slot == slot) return &s;
    }
    return nullptr;
}
constexpr int kSkillBanners = 4;
constexpr double kUseBannerMs = 2000;  // shortcut: an untimed skill's use shows this long; the game's time is not traced
std::array<float, 2> SkillNameCell(int kind) {
    switch (kind) {
    case 13: return {0, 0};      // Judge Support
    case 0: return {0.25f, 0};   // Judge Plus
    case 1: return {0.5f, 0};    // Combo Support
    case 14: return {0.75f, 0};  // Finale Support
    case 15: return {0, 0.1f};   // Long Notes Support
    case 38: return {0.25f, 0.1f};  // Judge Support +
    case 17: return {0.5f, 0.1f};   // Starting Combo Support
    case 16: return {0, 0.2f};      // Shoutout
    case 6: return {0.75f, 0.2f};   // Member Focus
    case 36: return {0, 0.4f};      // Special Effect Shower
    case 37: return {0.25f, 0.4f};  // Special Effect Frame
    default: return {0, 0};
    }
}

}

int RunLive(SDL_Window* window, Renderer& renderer, AudioOutput& audio, const Vfs& vfs, const AppSettings& settings,
            const LiveOptions& opt, LiveResult* result) {
    route::SetScreen("live");
    live::Song song;
    cri::Pcm music;
    std::string error;
    if (!live::LoadSong(vfs, opt.song, opt.variant, song, &error) || !live::LoadSongMusic(vfs, song, music, &error)) {
        LogError("live {:04d}/{:02d}: {}", opt.song, opt.variant, error);
        return 1;
    }
    LogInfo("live {:04d}/{:02d} '{}': chart {}, {} notes, lead-in {:.0f} ms, {:.0f} BPM, {:.1f} s audio, offset {} ms{}",
            opt.song, opt.variant, song.title, song.chart_name, song.chart.notes.size(), song.chart.lead_in_ms,
            song.chart.first_bpm, double(music.Frames()) / music.rate, settings.timing.audio_offset_ms,
            opt.autoplay ? ", autoplay" : "");
    const double approach_ms =
        opt.approach_ms > 0 ? opt.approach_ms : song.rules.approach_ms[size_t(std::clamp(opt.note_speed, 0, 4))];
    LogInfo("live: difficulty index {}, note speed {}, travel {:.0f} ms", song.rules.difficulty, opt.note_speed, approach_ms);
    LogInfo("live: brightness {}, button marks {}, vibration {}", opt.brightness, opt.button_marks ? "on" : "off",
            opt.vibration ? "on" : "off");
    const live::Chart& chart = song.chart;
    const double audio_ms = std::max(1.0, double(music.Frames()) * 1000.0 / music.rate);
    std::array<bool, 3> set_slots{};
    for (const live::Skill& s : opt.skills) set_slots[size_t(std::clamp(s.slot, 0, 2))] = true;
    live::MarkSkillNotes(song.chart, set_slots);
    for (const live::Skill& s : opt.skills) {
        double at = -1;
        for (const live::Note& n : chart.notes) {
            if (n.skill == s.slot) at = n.time_ms;
        }
        LogInfo("live: skill slot {}: card {} kind {}, {}, skill note at {}", s.slot + 1, s.card, s.kind,
                s.duration_ms > 0 ? std::to_string(int(s.duration_ms)) + " ms" : "untimed, amount " + std::to_string(s.amount),
                at >= 0 ? std::to_string(int(at)) + " ms" : "none");
    }
    live::Judge judge;
    judge.Reset(chart, song.windows, song.rules, opt.skills);
    SkillEffects skill_effects;
    if (!opt.view) skill_effects.Setup(renderer, vfs, judge.Skills());
    const double offset = settings.timing.audio_offset_ms;
    LiveScene scene;
    LyricsOverlay lyrics;
    LiveOptions dressed = opt;
    if (dressed.costume.empty()) {  // no costume chosen: the song's own, else the school uniform (live::PickCostume)
        std::vector<live::SongInfo> songs;
        std::vector<live::DressInfo> dresses;
        if (live::LoadSongList(vfs, 1, songs) && live::LoadDressList(vfs, 1, dresses)) {
            for (const live::SongInfo& s : songs) {
                if (s.id == opt.song) dressed.costume = live::PickCostume(vfs, s, dresses);
            }
        }
        LogInfo("live: costume {}", dressed.costume.empty() ? "base model" : dressed.costume);
    }
    scene.Load(renderer, vfs, dressed, song.monitor);
    scene.lead_in_ms = song.chart.lead_in_ms;
    // judgement sounds: sys.acb cues 20030-20034 (Perfect .. miss), 20039-20043 the finale's "_fl" set; the eboot's
    // judgement sound function (0xB06C0) reads them from its table at 0x5E8BA0 (analysis 202611082306). Mixed in the
    // music's format so they can be summed onto it
    std::array<std::array<cri::Pcm, kGrades>, 2> hit_sound;  // [finale][grade]
    cri::Pcm focus_sound;  // Finale Focus: sys cue 0x52A0 ラストカットフォーカス発動 (eboot 0xB1B80, from the launch 0xC2F60)
    if (opt.focus_member) LogInfo("live: finale focus armed for member {}", opt.focus_member);
    {
        cri::CueSheet sys;
        int loaded = 0;
        if (cri::LoadCueSheet(vfs, "sys", sys, &error)) {
            if (opt.focus_member && !cri::LoadCueMix(vfs, sys, 0x52A0, music.rate, music.channels, focus_sound, &error)) {
                LogWarn("live: finale focus sound: {}", error);
            }
            for (int f = 0; f < 2; ++f) {
                for (int g = 0; g < kGrades; ++g) {
                    if (cri::LoadCueMix(vfs, sys, (f ? 20039 : 20030) + g, music.rate, music.channels,
                                        hit_sound[size_t(f)][size_t(g)], &error)) {
                        ++loaded;
                    }
                }
            }
        }
        if (loaded < 2 * kGrades) LogWarn("live: judgement sounds: {} of {} loaded ({})", loaded, 2 * kGrades, error);
    }
    // the skill voice per set skill: eVoice_invokeSkillMain (enum value 58, eboot 0x12D0) of the card's member, cue
    // VoiceBase + 58 in voice.acb (vo_ac_NNN_058, every member has one; M19 V5)
    constexpr int kInvokeSkillMain = 58;
    // the played member's finale line, eVoice_finale (68): shadPS4 run B2 plays vo_ac_012_068 (analysis
    // 202611282329-m21-voice-and-faces, W3) as the finale section starts
    constexpr int kFinaleVoice = 68;
    std::vector<cri::Pcm> skill_voice(opt.skills.size());
    cri::Pcm finale_voice;
    if (!opt.skills.empty() || opt.played) {
        cri::CueSheet voice;
        if (cri::LoadCueSheet(vfs, "voice", voice, &error)) {
            for (size_t k = 0; k < opt.skills.size(); ++k) {
                const int64_t cue = talk::VoiceBase(opt.skills[k].card / 10000) + kInvokeSkillMain;
                if (!cri::LoadCueMix(vfs, voice, cue, music.rate, music.channels, skill_voice[k], &error)) {
                    LogWarn("live: skill voice {}: {}", cue, error);
                }
            }
            if (opt.played && !cri::LoadCueMix(vfs, voice, talk::VoiceBase(opt.played) + kFinaleVoice, music.rate,
                                               music.channels, finale_voice, &error)) {
                LogWarn("live: finale voice {}: {}", talk::VoiceBase(opt.played) + kFinaleVoice, error);
            }
        }
    }
    // where the music is audibly over: the files end in seconds of silence (song 0010: audible to 121.1 s of 126.4 s)
    double audible_end_ms = 0;
    for (size_t i = music.samples.size(); i-- > 0;) {
        if (std::abs(int(music.samples[i])) > 328) {  // about -40 dBFS
            audible_end_ms = double(i / size_t(std::max(1, music.channels))) * 1000.0 / music.rate;
            break;
        }
    }
    const bool medley_title = opt.view && opt.medley && opt.medley_title;
    if (!medley_title) {
        audio.Play(std::move(music));
    } else {  // a medley title first: the previous song stops (L1/R1), the music starts when the title ends
        cri::Pcm silence;
        silence.rate = music.rate, silence.channels = music.channels;
        audio.Play(std::move(silence));
    }

    Layout layout;
    Playfield field;
    if (!opt.view) field.Load(renderer, vfs, song.group);
    field.marks = opt.button_marks;
    // vibration (M26 T3, FUN_000B06C0 / the manager at 0x1EA070): Bad kind 0, Miss kind 1; a kind starts unless one with
    // a lower priority number still runs
    double rumble_until = 0;
    int rumble_priority = 0;
    field.SetHome(chart.home, opt.variant >= 12 ? HomeConfig::Hard : HomeConfig::Easy);
    // the game's top HUD bar (ui2/90_ingame, layout uil0001_Ingame00); shortcut: gauges and the FULL COMBO marks
    // stay at their defaults until the HUD logic is traced
    long hud_score = -1;
    int hud_lit = 0;            // LOVELIVE! letters whose pop has started
    bool finale_voiced = false;  // the played member's finale line has played
    bool hud_finale = false;    // the marks' wave (a015) has played
    UiText hud_text;
    UiScreen hud;
    bool has_hud = hud_text.Load(vfs, opt.lang, &error) && hud.Load(renderer, vfs, "ui2/90_ingame", opt.lang, &error, &hud_text);
    if (has_hud) {
        hud.HideInstance("uil0001_Ingame00/uip0008_FinaleON00", true);
        for (int k = 0; k < 6; ++k) hud.HideInstance(kSkillHud + "/uip0018_ActiveSkill00_0" + std::to_string(k), true);
        hud.HideNode("IngamesonggageCol", true);  // the play field draws the filled part of this ring
        // uip0007_FFmark_ef_0k: the letter popping in over mark k (clip a001, M20 F6); hidden until that icon is collected
        for (int k = 0; k < 9; ++k) hud.HideInstance("uil0001_Ingame00/uip0007_FFmark_ef_0" + std::to_string(k), true);
        // the LOVELIVE! marks: the layout's texture is the mu's set; the other groups use their own
        if (song.group == 1 || song.group == 2) {
            const std::string tex = std::string("ui2/90_ingame.pac/texture.pac/ingame_ffmark_") + (song.group == 1 ? "aq.btx" : "ss.btx");
            for (int k = 0; k < 9; ++k) {
                hud.SetMaterialTexture("uil0001_Ingame00/uip0003_FFmark", "M_FFmark_0" + std::to_string(k), tex);
                hud.SetMaterialTexture("uil0001_Ingame00/uip0007_FFmark_ef_0" + std::to_string(k), "M_FFmark_ef_00", tex);
            }
        }
        std::vector<live::SongInfo> songs;
        const int language = opt.lang == "en" ? 1 : opt.lang == "cn" ? 2 : opt.lang == "tw" ? 3 : 0;
        if (live::LoadSongList(vfs, language, songs)) {
            for (const live::SongInfo& s : songs) {
                if (s.id != opt.song) continue;
                hud.SetInstanceText("uil0001_Ingame00/uip0005_Songname", 1, s.title);
                hud.SetInstanceText(kLiveViewHud + "/uip0005_Songname_00", 1, s.title);
                hud.SetInstanceText(kMedleyHud + "/uip0005_Songname", 1, s.title);
                for (const char* g : {"ms", "aq", "ss"}) {  // the band's colours: the song's group
                    const bool off = g != std::string(s.group == 1 ? "aq" : s.group == 2 ? "ss" : "ms");
                    hud.HideNode(kMedleyTitle, std::string("plate00_") + g, off);
                    hud.HideNode(kMedleyTitle, std::string("plate01_") + g, off);
                }
            }
        }
        if (opt.view) ApplyLiveViewHud(hud, 0, 0, {}, 0, opt.focus_member ? 0 : -1);
        if (medley_title) {
            // the band's title and credits are one picture per song (1600 x 48): ui/ui_medley_title(_<lang>).pac
            // medley_title_T_<song>; the language packages hold only the titles that differ (en: 125 of 1000)
            char tex[48];
            std::snprintf(tex, sizeof(tex), "/texture.pac/medley_title_T_%04d", opt.song);
            const std::string own = "ui/ui_medley_title" + (opt.lang.empty() ? "" : "_" + opt.lang) + ".pac" + tex,
                              base = std::string("ui/ui_medley_title.pac") + tex;
            hud.SetMaterialTexture(kMedleyTitle, "music_title00_M", vfs.Exists(own) ? own : base);
            hud.Play(kMedleyTitle, UiScreen::ClipName(1), false);
        }

    } else {
        LogWarn("live: HUD: {}", error);
    }
    GpuMesh unit_quad;  // centred unit quad over a whole texture (centre circle, hold glow)
    {
        const MeshVertex quad[4] = {{{-0.5f, 0.5f, 0}, {0, 0, 1}, {0, 0}}, {{0.5f, 0.5f, 0}, {0, 0, 1}, {1, 0}},
                                    {{0.5f, -0.5f, 0}, {0, 0, 1}, {1, 1}}, {{-0.5f, -0.5f, 0}, {0, 0, 1}, {0, 1}}};
        const uint16_t indices[6] = {0, 1, 2, 0, 2, 3};
        renderer.CreateMesh(quad, indices, false, unit_quad, nullptr);
    }
    std::vector<double> flash(kLanes, -1e9);
    std::vector<Grade> flash_grade(kLanes, Grade::Miss);
    std::vector<double> missed(kLanes, -1e9);  // the latest Miss per lane, for the ring break
    size_t log_seen = 0, auto_next = 0, skill_seen = 0;
    int combo_seen = 0;           // the combo count drawn last frame, and when it last grew (its pop)
    double combo_grew_ms = -1e9;
    std::vector<live::SkillEvent> banners;  // skills in effect, shown by the HUD
    bool finale_focus = false;              // Finale Focus launched (M20 F7)
    bool view_finale = false;               // View Live Show: L1's "Launch Finale Focus" (the live's +0x95, M23 T1)
    int focus_logged = 0;                   // the member Member Focus last followed (0: none), for the log
    std::vector<std::pair<double, int>> auto_releases;  // autoplay: (time, lane)
    uint64_t end_ticks = 0;  // when every note was judged (0: not yet)
    // The ending, in ms after end_ticks (the game's frames, analysis/202611101907-checklist-feedback/): FULL COMBO or
    // ALL PERFECT from 0 when earned; LIVE CLEAR 3.9 s later, or when the music is audibly over if that is later; the
    // dance goes on; 4.5 s after LIVE CLEAR began, 1.0 s to white, then the 0.3 s screen fade to black
    int award = -1;          // the completion texture half: 0 FULL COMBO, 1 ALL PERFECT, -1 none
    double clear_at = 0;     // LIVE CLEAR start
    static constexpr double kAwardToClear = 3900, kClearToWhite = 4500, kWhiteMs = 1000;
    bool closed = false;
    std::vector<double> frame_cpu_ms;
    long frame = 0;
    ScreenFade fade;  // in from black; out to black at the song's end or on Esc
    uint64_t fade_last = SDL_GetTicksNS();
    SetLiveHome(chart.home, live::IsHomeVariant(opt.variant) && opt.variant >= 12 ? HomeConfig::Hard : HomeConfig::Easy);
    SetPadLayout(opt.view ? PadLayout::View : PadLayout::Live);
    CameraRig rig;           // View Live Show: rig.mode 0 MV, 1 Member, 2 View (R1 = Page Down cycles)
    double title_left = medley_title ? kMedleyTitleS : 0;  // Live Show Medley: the title band's time left (s)
    if (title_left > 0) rig.mode = 3;
    if (title_left > 0 && opt.medley_shot >= 0 && opt.medley_shot < 5) {
        std::array<live::IntervalShot, 5> shots;
        int model = 0;
        std::string error;
        if (std::sscanf(opt.stage.c_str(), "st%d", &model) == 1 && live::LoadIntervalShots(vfs, model, shots, &error)) {
            rig.has_shot = true;
            rig.shot = shots[size_t(opt.medley_shot)];
            LogInfo("live medley: interval shot {} of {}", opt.medley_shot, opt.stage);
        } else {
            LogWarn("live medley: interval shot: {}", error);
        }
    }
    int skip = 0;            // Live Show Medley: L1 -1, R1 +1 (LiveResult::skip)
    double played_ms = 0;
    std::vector<int> dancing;  // the members in the Member camera's order
    for (const auto& d : scene.dancers) dancing.push_back(d->member);
    std::map<SDL_Scancode, bool> held;  // View Live Show: camera keys held down
    uint64_t camera_last = SDL_GetTicksNS();
    bool show_info = true;   // View Live Show: □ (Q) hides the whole HUD
    bool view_ending = false;
    bool take_photo = false;         // View Live Show: ○ (P) pressed; the next frame is captured before the HUD
    std::vector<LiveResult::Photo> photos;
    std::map<int, double> camera_seconds;  // the Member camera's time per member (mission kind 26)
    std::array<Texture, 5> thumbs;   // the photos as HUD thumbnails (a quarter size)
    for (bool running = true; running && !fade.Left() && (opt.max_frames < 0 || frame < opt.max_frames); ++frame) {
        const uint64_t fade_now = SDL_GetTicksNS();
        const double frame_s = double(fade_now - fade_last) / 1e9;
        fade.Update(frame_s);
        if (has_hud) hud.Update(frame_s);  // the HUD's clips: the medley title band, the LOVELIVE! mark pops
        fade_last = fade_now;
        SDL_Event e;
        while (PollEvent(e)) {
            if (e.type == SDL_EVENT_QUIT) {
                running = false;
                closed = true;
            } else if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_ESCAPE) {
                fade.Leave(hud);
            } else if (opt.lyrics_debug && e.type == SDL_EVENT_KEY_DOWN &&
                       (e.key.scancode == SDL_SCANCODE_LEFTBRACKET || e.key.scancode == SDL_SCANCODE_RIGHTBRACKET ||
                        e.key.scancode == SDL_SCANCODE_BACKSLASH)) {
                const SDL_Scancode k = e.key.scancode;
                scene.lip_shift = k == SDL_SCANCODE_BACKSLASH ? 0.0f : scene.lip_shift + (k == SDL_SCANCODE_RIGHTBRACKET ? 1.0f : -1.0f);
                LogInfo("lyrics: lip clock shift {:+.0f} frames", scene.lip_shift);
            } else if (opt.view && opt.medley) {  // Live Show Medley: L1 / R1 the previous / next song, Square Info
                if (e.type != SDL_EVENT_KEY_DOWN || e.key.repeat || fade.leaving) continue;
                const SDL_Scancode k = e.key.scancode;
                if ((k == SDL_SCANCODE_PAGEUP && opt.medley_prev) || (k == SDL_SCANCODE_PAGEDOWN && opt.medley_next)) {
                    skip = k == SDL_SCANCODE_PAGEUP ? -1 : 1;
                    LogInfo("live medley: {} song", skip < 0 ? "previous" : "next");
                    fade.Leave(hud);
                } else if (k == SDL_SCANCODE_Q) {
                    show_info = !show_info;
                    LogInfo("live medley: info {}", show_info ? "on" : "off");
                }
            } else if (opt.view) {
                const SDL_Scancode k = e.key.scancode;
                const bool moves = k == SDL_SCANCODE_LEFT || k == SDL_SCANCODE_RIGHT || k == SDL_SCANCODE_UP ||
                                   k == SDL_SCANCODE_DOWN || k == SDL_SCANCODE_PAGEUP || k == SDL_SCANCODE_HOME;
                if (e.type == SDL_EVENT_KEY_UP && held[k] && moves && rig.mode > 0) {  // where a move ended
                    const CameraRig::Orbit& o = rig.mode == 1 ? rig.member_orbit : rig.view_orbit;
                    LogInfo("live view: {} camera yaw {:.2f} pitch {:.2f} distance {:.2f} height {:.2f}",
                            kCameraModeNames[rig.mode], o.yaw, o.pitch, o.dist, o.height);
                }
                if (e.type == SDL_EVENT_KEY_UP) held[e.key.scancode] = false;
                if (e.type != SDL_EVENT_KEY_DOWN || e.key.repeat) continue;
                held[e.key.scancode] = true;
                const int n = std::max(1, int(dancing.size()));
                if (e.key.scancode == SDL_SCANCODE_PAGEDOWN) {
                    rig.mode = (rig.mode + 1) % 3;
                    LogInfo("live view: camera mode {}", kCameraModeNames[rig.mode]);
                } else if (e.key.scancode == SDL_SCANCODE_PAGEUP && rig.mode == 0 && opt.focus_member) {
                    // L1 in the MV camera, only with the member's HR card (0x9DEBB): toggles Finale Focus's launch
                    view_finale = !view_finale;
                    LogInfo("live view: finale focus {}", view_finale ? "on" : "off");
                } else if (e.key.scancode == SDL_SCANCODE_P && !take_photo && photos.size() < 5) {
                    take_photo = true;
                } else if (e.key.scancode == SDL_SCANCODE_Q) {
                    show_info = !show_info;
                    LogInfo("live view: info {}", show_info ? "on" : "off");
                } else if (rig.mode == 1 &&
                           (e.key.scancode == SDL_SCANCODE_COMMA || e.key.scancode == SDL_SCANCODE_PERIOD)) {
                    rig.member = (rig.member + (e.key.scancode == SDL_SCANCODE_PERIOD ? 1 : n - 1)) % n;
                    LogInfo("live view: member camera on member {}", dancing.empty() ? 0 : dancing[size_t(rig.member)]);
                }
                if (has_hud) ApplyLiveViewHud(hud, rig.mode, int(photos.size()), dancing, rig.member, opt.focus_member ? int(view_finale) : -1);
            } else if ((e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) && !e.key.repeat && !opt.autoplay) {
                const int lane = LaneOf(e.key.scancode);
                if (lane < 0) continue;
                const double t = audio.PlayheadMs(e.key.timestamp) - offset;  // input timestamp on the master clock
                judge.Update(t);
                e.type == SDL_EVENT_KEY_DOWN ? judge.Press(lane, t) : judge.Release(lane, t);
            }
        }
        if (title_left > 0) {  // the medley title: the dance waits at its start; then the music and the song's camera
            title_left -= frame_s;
            rig.shot_t = float(std::clamp(1.0 - title_left / kMedleyTitleS, 0.0, 1.0));
            if (title_left <= 0) {
                rig.mode = 0;
                audio.Play(std::move(music));
                LogInfo("live medley: title ended, music starts");
            }
        }
        const double now = title_left > 0 ? 0.0 : audio.PlayheadMs(SDL_GetTicksNS()) - offset;
        if (opt.autoplay) {
            for (; auto_next < chart.notes.size() && chart.notes[auto_next].time_ms <= now; ++auto_next) {
                const live::Note& n = chart.notes[auto_next];
                judge.Press(n.lane, n.time_ms);
                auto_releases.push_back({n.IsHold() ? n.end_ms : n.time_ms + 30, n.lane});
            }
            for (auto it = auto_releases.begin(); it != auto_releases.end();) {
                if (it->first <= now) {
                    judge.Release(it->second, it->first);
                    it = auto_releases.erase(it);
                } else {
                    ++it;
                }
            }
        }
        if (!opt.view) judge.Update(now);
        if (opt.view) {  // the Member and View cameras move while their keys are held
            const uint64_t t = SDL_GetTicksNS();
            const float dt = float(double(t - camera_last) / 1e9);
            camera_last = t;
            if (rig.mode == 1 && size_t(rig.member) < dancing.size()) camera_seconds[dancing[size_t(rig.member)]] += dt;
            if (rig.mode > 0) {
                CameraRig::Move(rig.mode == 1 ? rig.member_orbit : rig.view_orbit, rig.mode == 1, dt,
                                held[SDL_SCANCODE_LEFT], held[SDL_SCANCODE_RIGHT], held[SDL_SCANCODE_UP],
                                held[SDL_SCANCODE_DOWN], held[SDL_SCANCODE_PAGEUP], held[SDL_SCANCODE_HOME]);
            }
        }
        // each judgement plays its sound, each sound at most once per frame (a simultaneous pair judged alike sounds
        // once; shortcut: the game's rule for this and for hold releases is not traced, its caller of 0xB06C0 is a
        // function pointer)
        unsigned played = 0;
        for (; log_seen < judge.Log().size(); ++log_seen) {
            const live::Judgement& j = judge.Log()[log_seen];
            const live::Note& note = chart.notes[size_t(j.note)];
            const int lane = note.lane;
            flash[size_t(lane)] = now;
            flash_grade[size_t(lane)] = j.grade;
            if (opt.vibration && (j.grade == Grade::Bad || j.grade == Grade::Miss)) {
                const bool miss = j.grade == Grade::Miss;
                const int priority = miss ? 11 : 12, frames = miss ? 8 : 5;
                if (now >= rumble_until || priority <= rumble_priority) {
                    Rumble(miss ? 0.2f : 0.1f, miss ? 1.0f : 0.8f, frames);
                    rumble_until = now + frames * 1000.0 / 60.0, rumble_priority = priority;
                }
            }
            if (j.grade == Grade::Miss) missed[size_t(lane)] = now;
            const int finale = judge.finale && note.time_ms >= chart.finale_ms ? 1 : 0;
            const unsigned bit = 1u << (finale * kGrades + int(j.grade));
            if (!(played & bit)) {
                played |= bit;
                audio.PlayEffect(&hit_sound[size_t(finale)][size_t(j.grade)]);
            }
        }

        // skills taking effect: a log line each, the skill banner while they last, and the member's skill voice when a
        // timed skill fires. shortcut: the skill effects (ef_842/843) are not drawn; skill notes look like icon notes;
        // untimed skills' uses stay silent (the game's choice is not traced)
        for (; skill_seen < judge.SkillLog().size(); ++skill_seen) {
            live::SkillEvent e = judge.SkillLog()[skill_seen];
            const live::Skill& s = judge.Skills()[size_t(e.skill)];
            LogInfo("live: skill fired: slot {} card {} kind {} at {:.0f} ms, until {:.0f} ms", s.slot + 1, s.card, s.kind,
                    e.t_ms, e.until_ms);
            if (e.until_ms > e.t_ms && size_t(e.skill) < skill_voice.size() && !skill_voice[size_t(e.skill)].samples.empty()) {
                LogInfo("live: skill voice {}", talk::VoiceBase(s.card / 10000) + kInvokeSkillMain);
                audio.PlayEffect(&skill_voice[size_t(e.skill)]);
            }
            if (e.until_ms <= e.t_ms) e.until_ms = e.t_ms + kUseBannerMs;
            skill_effects.Fire(e.skill, s.card / 10000, e.t_ms, e.until_ms);
            banners.push_back(e);
        }
        std::erase_if(banners, [&](const live::SkillEvent& b) { return now >= b.until_ms; });
        if (has_hud) {
            for (int k = 0; k < kSkillBanners; ++k) {
                const std::string inst = kSkillHud + "/uip0018_ActiveSkill00_0" + std::to_string(k);
                const bool on = size_t(k) < banners.size();
                hud.HideInstance(inst, !on);
                if (!on) continue;
                const live::Skill& s = judge.Skills()[size_t(banners[size_t(k)].skill)];
                const auto cell = SkillNameCell(s.kind);
                hud.SetMaterialUv(inst, "skill_plate00_M", 0, SkillPlateV(s.card));
                hud.SetMaterialUv(inst, "skill_name00_M", cell[0], cell[1]);
            }
        }

        if (has_hud && long(judge.score) != hud_score) {
            // uip0004_IngameScore: 7 digit meshes, M_IngameScore_00 the ones; each shows one cell of the 8 x 2 digit
            // grid (ui_ingame_top_score00: 0-7 over 8-9) by its UV offset
            hud_score = long(judge.score);
            long v = std::clamp(hud_score, 0L, 9999999L);
            for (int d = 0; d < 7; ++d, v /= 10) {
                const int g = int(v % 10);
                hud.SetMaterialUv("uil0001_Ingame00/uip0004_IngameScore", "M_IngameScore_0" + std::to_string(d),
                                  0.125f * float(g % 8), 0.5f * float(g / 8));
            }
            // uip0002_Ingame00Topscgage: ingame_score_gage00 has the bar in 5 colour rows of 1/8 height; the bar spans
            // U 0.039-0.961 and its C/B/A/S dividers sit at clear rates 0.45/0.65/0.825/0.925 of a full bar = 1.2 (the
            // top threshold). shortcut: row per rank (blue below C, then green, yellow, orange, pink) is a guess
            const double full = song.rules.rank_rates.back();
            const float fill = 0.039f + 0.922f * float(std::clamp(judge.ClearRate() / full, 0.0, 1.0));
            const std::string gauge = "uil0001_Ingame00/uip0002_Ingame00Topscgage";
            hud.SetMaterialClip(gauge, "M_Ingame00Topscgage", fill);
            hud.SetMaterialUv(gauge, "M_Ingame00Topscgage", 0, 0.125f * float(std::min(judge.Rank(), 4)));
            // uip0003_FFmark: nine 68 px cells of ingame_ffmark_<group> (4 x 2); each collected icon lights the next
            // letter of L O V E L I V E !, the rest show the grey symbol (0, 0)
            static constexpr int kLetter[9][2] = {{1, 0}, {2, 0}, {3, 0}, {0, 1}, {1, 0}, {1, 1}, {3, 0}, {0, 1}, {2, 1}};
            const int lit = std::min(judge.icons, 9);
            for (int k = 0; k < 9; ++k) {
                hud.SetMaterialUv("uil0001_Ingame00/uip0003_FFmark", "M_FFmark_0" + std::to_string(k),
                                  k < lit ? 0.25f * float(kLetter[k][0]) : 0, k < lit ? 0.5f * float(kLetter[k][1]) : 0);
            }
            // a newly lit letter pops in (a001: scale 0 -> 1.5 -> 1 over 20 frames, then stays). shortcut: the effect
            // instance shows the same letter cell; what the game draws in it is not captured (F3 part B)
            for (; hud_lit < lit; ++hud_lit) {
                const std::string ef = "uil0001_Ingame00/uip0007_FFmark_ef_0" + std::to_string(hud_lit);
                hud.HideInstance(ef, false);
                hud.SetMaterialUv(ef, "M_FFmark_ef_00", 0.25f * float(kLetter[hud_lit][0]), 0.5f * float(kLetter[hud_lit][1]));
                hud.Play(ef, UiScreen::ClipName(1), false);
            }
        }
        // the nine marks pop in a wave (a015: each 1 -> 1.5 -> 1, 4 frames apart, 47 frames) as the ninth letter lights:
        // shadPS4 run B2 shows the sweep right after "!" (80.8-82.4 s of song 1320), not at the finale or Finale Focus
        // (analysis 202611282311). shortcut: its caller in the eboot is not traced
        // the finale line plays as the finale section starts (judge.finale turns on at Chart::finale_ms with all nine
        // letters lit; the user's PS4 check, M21)
        if (!finale_voiced && judge.finale && !finale_voice.samples.empty()) {
            finale_voiced = true;
            LogInfo("live: finale voice {}", talk::VoiceBase(opt.played) + kFinaleVoice);
            audio.PlayEffect(&finale_voice);
        }
        if (has_hud && !hud_finale && judge.icons >= 9) {
            hud.Play("uil0001_Ingame00/uip0003_FFmark", UiScreen::ClipName(15), false);
            hud_finale = true;
        }
        if (field.loaded) {
            field.SetGauge(renderer, float(now / audio_ms));
            field.SetBands(renderer, chart, judge, now, approach_ms);
        }
        scene.UpdateScreens(renderer, now);
        // Member Focus (kind 6, eboot 0xB6730; M23 T1/T2): while it lasts, her own camera clips (camera mode 3, LiveScene::Draw)
        const CameraRig* cam = opt.view ? &rig : nullptr;
        int focus_member = 0;
        LiveScene::Focus focus;
        for (const live::SkillEvent& b : opt.view ? std::vector<live::SkillEvent>{} : banners) {
            const live::Skill& s = judge.Skills()[size_t(b.skill)];
            if (s.kind != 6) continue;
            for (size_t d = 0; d < scene.dancers.size(); ++d) {
                if (scene.dancers[d]->member != s.card / 10000) continue;
                focus = {1, d, b.t_ms, 0}, focus_member = s.card / 10000;
            }
        }
        // Finale Focus (M20 F7, eboot 0xC2F60): with the finale on (all nine icons) and an HR card, the played member's
        // tag 0x31 key launches it: its sound, then the key's camera (mode 5) to the song's end. In View Live Show L1
        // (Page Up, MV camera, HR card only) opens the finale instead of the icons (the live's +0x95, M23 T1). A launch
        // goes to LiveResult::finale_focus for the save's FinaleFocusCnt (member record +0xAC; mission kind 25)
        if (opt.focus_member && (opt.view ? view_finale : judge.finale) && !finale_focus) {
            const int key = scene.focus_frames[size_t(live::FaceSlot(opt.focus_member))];
            if (key >= 0 && live::FaceFrame(now, song.chart.lead_in_ms) >= key) {  // the face timeline's clock (M22)
                finale_focus = true;
                audio.PlayEffect(&focus_sound);
                LogInfo("live: finale focus: member {} at {:.0f} ms (key frame {})", opt.focus_member, now, key);
            }
        }
        for (size_t d = 0; finale_focus && d < scene.dancers.size(); ++d) {
            if (scene.dancers[d]->member != opt.focus_member) continue;
            focus = {2, d, now, live::FaceSlot(opt.focus_member)}, focus_member = opt.focus_member;
        }
        if (focus.mode != scene.focus.mode || focus.dancer != scene.focus.dancer) scene.focus = focus;  // keeps its start
        if (focus_member != focus_logged) {
            LogInfo("live: member focus {}", focus_member ? "on member " + std::to_string(focus_member) : std::string("off"));
            focus_logged = focus_member;
        }
        if (renderer.BeginFrame()) {
            const uint64_t draw_start = SDL_GetTicksNS();
            scene.Draw(renderer, now, song.dance_start_frame, cam);
            skill_effects.Draw(renderer, scene, now, float(frame_s * 60));
            // Live Show Background Brightness (M26 T3, FUN_000ADEE0): black over the stage and members, alpha from
            // s_CommonParam +0x1C4 (Dark 0x80, Medium Dark 0x60, Medium Bright 0x3C, Bright none); the game skips it
            // when its scene's +0x90 is set (shortcut: taken as View Live Show; the layer's exact place is not traced)
            if (!opt.view && opt.brightness < 3) {
                static constexpr float kShade[3] = {128 / 255.0f, 96 / 255.0f, 60 / 255.0f};
                const float shade[4] = {0, 0, 0, kShade[std::clamp(opt.brightness, 0, 2)]};
                const float w = float(renderer.Width()), h = float(renderer.Height());
                renderer.DrawCircle(w / 2, h / 2, std::hypot(w, h), 0, shade);
            }
            if (take_photo) renderer.CaptureFrame();  // the 3D view only: the HUD is drawn after the copy
            if (opt.view && opt.medley) {
                if (has_hud && title_left > 0) hud.DrawLayout(renderer, "uil0003_LiveTitle00", 1.0f);
                else if (has_hud && show_info) hud.DrawLayout(renderer, kMedleyHud, 1.0f);
            } else if (opt.view) {
                if (has_hud && show_info) hud.DrawLayout(renderer, kLiveViewHud, 1.0f);
            } else if (field.loaded) {
                for (int l = 0; l < kLanes; ++l) {
                    if (!field.Shown(l)) continue;
                    const auto& p = field.lane[size_t(l)];
                    field.Draw(renderer, field.Blue(l) ? field.indicator_blue : field.indicator, field.mark, p[0], p[1],
                               Playfield::kCell, {1, 1, 1, 1});
                    field.DrawIcons(renderer, l, p[0], p[1], 1.0f, false);
                }
                // a Miss breaks the lane's ring (shortcut: the trigger is a guess from the animation's name and its
                // ring-sized shards; the game's use is not traced)
                for (int l = 0; l < kLanes; ++l) {
                    const auto& p = field.lane[size_t(l)];
                    field.DrawFad(renderer, field.ring_break, now - missed[size_t(l)], p[0], p[1]);
                }
                // notes fly from the centre circle to their ring, growing (far notes first, nearer ones on top)
                const auto at = [&](int lane, double t, float& x, float& y, float& size) {
                    field.Path(lane, t, now, approach_ms, x, y, size);
                };
                field.DrawBands(renderer);  // hold bands and their end discs, under every note
                for (size_t i = chart.notes.size(); i-- > 0;) {
                    const live::Note& n = chart.notes[i];
                    if (!judge.Active(i) || n.time_ms - now > approach_ms) continue;
                    float x, y, size;
                    at(n.lane, judge.Held(i) ? now : n.time_ms, x, y, size);
                    field.DrawNote(renderer, n.lane, x, y, size, 1.0f, judge.finale && n.time_ms >= chart.finale_ms);
                    // a simultaneous note wears the brackets, orange and blue by turns per group; a held one keeps them
                    // on its ring (the user's "vertical line"), drawn kBracketScale x the note
                    if (n.icon) field.Draw(renderer, field.icon_mark, field.atlas, x, y, size, {1, 1, 1, 1});
                    // a timed skill's note wears its icon (the game gives untimed skills no skill note, 0xAE3F0)
                    if (const live::Skill* s = SkillOfSlot(judge.Skills(), n.skill); s && s->duration_ms > 0) {
                        field.Draw(renderer, field.skill_mark[size_t(std::clamp(s->icon, 0, 2))], field.atlas, x, y, size, {1, 1, 1, 1});
                    }
                    if (n.group >= 0) {
                        field.Draw(renderer, field.bracket[size_t(n.group % 2)], field.atlas, x, y,
                                   size * Playfield::kBracketScale, {1, 1, 1, 1});
                    }
                    if (judge.Held(i)) {  // a held long note: a glowing ring over it, pulsing (pulse rate is a guess)
                        const auto& p = field.lane[size_t(n.lane)];
                        const float pulse = float(0.7 + 0.3 * std::sin(now / 60.0));
                        field.Draw(renderer, unit_quad, field.hold_glow, p[0], p[1], field.ring_size * 1.58f, {1, 1, 1, pulse});
                    }
                }
            }
            // the HUD and the centre circle (gauge track, fan, mic) over the notes: notes come out from under the mic
            if (has_hud && !opt.view) hud.DrawLayout(renderer, "uil0001_Ingame00", 1.0f);
            if (has_hud && !banners.empty()) hud.DrawLayout(renderer, kSkillHud, 1.0f);
            if (field.loaded) {
                field.Draw(renderer, field.gauge_fan, field.center_gauge, field.center[0], field.center[1], Playfield::kGaugeSize, {1, 1, 1, 1});
                field.Draw(renderer, unit_quad, field.center_mic, field.center[0], field.center[1], field.center_size * 0.55f, {1, 1, 1, 1});
                if (judge.combo > combo_seen) combo_grew_ms = now;
                combo_seen = judge.combo;
                field.DrawCombo(renderer, judge.combo, 960, 720, 0.4f, Playfield::ComboPop(now - combo_grew_ms));
                // each lane's latest judgement at its own ring: the animation's canvas centre (its ring bursts' centre)
                // on the ring centre, so the text arches over the ring as in the game
                for (int l = 0; l < kLanes; ++l) {
                    const auto& p = field.lane[size_t(l)];
                    field.DrawFad(renderer, field.judge_fad[size_t(flash_grade[size_t(l)])], now - flash[size_t(l)], p[0], p[1]);
                }
                // the ending texts on the full-combo banner's spot, over the combo (Hypothesis)
                if (end_ticks) {
                    const double since = double(SDL_GetTicksNS() - end_ticks) / 1e6;
                    if (award >= 0) field.DrawFad(renderer, field.live_clear, since, field.banner[0], field.banner[1], award);
                    field.DrawFad(renderer, field.live_clear, since - clear_at, field.banner[0], field.banner[1]);
                }
            } else if (!opt.view) {  // placeholder lanes when the game's play field cannot be loaded
            layout.Fit(renderer.Width(), renderer.Height());
            const float ring[4] = {0.85f, 0.85f, 0.95f, 0.9f};
            for (int l = 0; l < kLanes; ++l) {
                float x, y;
                layout.Lane(l, x, y);
                renderer.DrawCircle(x, y, layout.button, 0.82f, ring);
                if (now - flash[size_t(l)] < 150) {
                    float c[4];
                    std::copy(kGradeColor[int(flash_grade[size_t(l)])], kGradeColor[int(flash_grade[size_t(l)])] + 4, c);
                    c[3] = float(1.0 - (now - flash[size_t(l)]) / 150.0);
                    renderer.DrawCircle(x, y, layout.button * 1.25f, 0.6f, c);
                }
            }
            const auto point = [&](int lane, double t, float& x, float& y, float& r) {
                const float p = float(std::clamp(1.0 - (t - now) / approach_ms, 0.0, 1.0));
                float lx, ly;
                layout.Lane(lane, lx, ly);
                x = layout.cx + (lx - layout.cx) * p;
                y = layout.cy + (ly - layout.cy) * p;
                r = layout.button * (0.2f + 0.75f * p);
            };
            // far notes first, so nearer ones are drawn on top
            for (size_t i = chart.notes.size(); i-- > 0;) {
                const live::Note& n = chart.notes[i];
                if (!judge.Active(i) || n.time_ms - now > approach_ms) continue;
                float x, y, r;
                if (n.IsHold()) {
                    const float trail[4] = {0.95f, 0.95f, 1.0f, 0.35f};
                    const double head = judge.Held(i) ? now : n.time_ms;
                    for (double t = n.end_ms; t > head; t -= 40) {  // trail: discs from the tail to the head
                        if (t - now > approach_ms) continue;
                        point(n.lane, t, x, y, r);
                        renderer.DrawCircle(x, y, r * 0.7f, 0, trail);
                    }
                    point(n.lane, n.end_ms, x, y, r);
                    renderer.DrawCircle(x, y, r * 0.8f, 0.5f, ring);
                }
                point(n.lane, judge.Held(i) ? now : n.time_ms, x, y, r);
                const float body[4] = {1.0f, 0.55f, 0.75f, 1.0f};
                renderer.DrawCircle(x, y, r, 0, body);
            }
            }
            if (end_ticks) {  // the ending's fade to white
                const float white[4] = {1, 1, 1, float(std::clamp((double(SDL_GetTicksNS() - end_ticks) / 1e6 - clear_at -
                                                                   kClearToWhite) / kWhiteMs, 0.0, 1.0))};
                const float w = float(renderer.Width()), h = float(renderer.Height());
                if (white[3] > 0) renderer.DrawCircle(w / 2, h / 2, std::hypot(w, h), 0, white);
            }
            if (opt.lyrics_debug) lyrics.Draw(renderer, hud_text, scene, now);
            fade.Draw(renderer);
            renderer.EndFrame();
            LiveResult::Photo shot;
            if (take_photo && renderer.TakeCapture(shot.rgba, shot.width, shot.height)) {
                // the HUD thumbnail: every 4th pixel (shortcut: no filtering; it is 164 px wide on screen)
                const uint32_t tw = std::max(1u, shot.width / 4), th = std::max(1u, shot.height / 4);
                std::vector<uint8_t> small(size_t(tw) * th * 4);
                for (uint32_t y = 0; y < th; ++y) {
                    for (uint32_t x = 0; x < tw; ++x) {
                        std::memcpy(&small[(size_t(y) * tw + x) * 4], &shot.rgba[(size_t(y) * 4 * shot.width + x * 4) * 4], 4);
                    }
                }
                const size_t k = photos.size();
                if (renderer.CreateTexture(tw, th, thumbs[k], nullptr) && renderer.UpdateTexture(thumbs[k], small) && has_hud) {
                    hud.SetMaterialTexture(kLiveViewHud + "/uip0016_ScreenShot00", "screen_shot_0" + std::to_string(k) + "_M",
                                           &thumbs[k]);
                }
                LogInfo("live view: photo {} taken ({}x{}, camera {})", k + 1, shot.width, shot.height,
                        kCameraModeNames[rig.mode]);
                shot.camera_member = rig.mode == 1 && size_t(rig.member) < dancing.size() ? dancing[size_t(rig.member)] : 0;
                photos.push_back(std::move(shot));
                if (has_hud) ApplyLiveViewHud(hud, rig.mode, int(photos.size()), dancing, rig.member, opt.focus_member ? int(view_finale) : -1);
            }
            take_photo = false;
            const double cpu_ms = double(SDL_GetTicksNS() - draw_start) / 1e6;  // CPU cost of one frame, without the vsync wait
            frame_cpu_ms.push_back(cpu_ms);
        } else {
            SDL_Delay(5);
        }

        if (frame % 15 == 0 && !opt.view) {
            char title[256];
            std::snprintf(title, sizeof(title), "SIF port - %s [%02d]  combo %d  P %d / Gr %d / Go %d / B %d / M %d  score %.0f",
                          song.title.c_str(), opt.variant, judge.combo, judge.counts[0], judge.counts[1], judge.counts[2],
                          judge.counts[3], judge.counts[4], judge.score);
            SDL_SetWindowTitle(window, title);
        }
        // after the last judgement the ending plays (wall clock: the audio clock stops with the music), then the
        // screen fades out
        if (opt.view && title_left <= 0) played_ms = std::max(played_ms, now);
        if (opt.view && !view_ending && title_left <= 0 && !audio.Playing()) {  // the song is over: back to the song select (P4d: End screen)
            view_ending = true;
            LogInfo("live view end");
            fade.Leave(hud);
        }
        if (!opt.view && judge.Finished() && !end_ticks) {
            end_ticks = SDL_GetTicksNS();
            const bool all_perfect = judge.counts[1] + judge.counts[2] + judge.counts[3] + judge.counts[4] == 0;
            award = all_perfect ? 1 : judge.full_combo ? 0 : -1;
            const double music_left = audible_end_ms - audio.PlayheadMs(end_ticks);
            clear_at = std::max(award >= 0 ? kAwardToClear : 0.0, music_left);
            LogInfo("live end: {}LIVE CLEAR in {:.1f} s", award == 1 ? "ALL PERFECT, " : award == 0 ? "FULL COMBO, " : "",
                    clear_at / 1000);
        }
        if (end_ticks && double(SDL_GetTicksNS() - end_ticks) / 1e6 > clear_at + kClearToWhite + kWhiteMs) fade.Leave(hud);
    }

    audio.StopEffects();  // hit_sound is about to go away
    for (Texture& t : thumbs) renderer.Release(t);
    scene.Release(renderer);
    lyrics.Release(renderer);
    field.Release(renderer);
    hud.Release(renderer);
    renderer.Release(unit_quad);
    if (!frame_cpu_ms.empty()) {
        std::sort(frame_cpu_ms.begin(), frame_cpu_ms.end());
        double total = 0;
        for (double t : frame_cpu_ms) total += t;
        LogInfo("live frame cost (CPU, {} members): mean {:.2f} ms, median {:.2f} ms, 99th percentile {:.2f} ms over {} frames",
                scene.dancers.size(), total / double(frame_cpu_ms.size()), frame_cpu_ms[frame_cpu_ms.size() / 2],
                frame_cpu_ms[frame_cpu_ms.size() * 99 / 100], frame_cpu_ms.size());
        if (scene.screen_updates) {  // decoded outside the measured draw: reported on its own, per frame shown
            LogInfo("live stage screens: {} pictures, decode + upload {:.2f} ms each, {:.2f} ms per frame on average",
                    scene.screen_updates, scene.screen_ms / double(scene.screen_updates),
                    scene.screen_ms / double(frame_cpu_ms.size()));
        }
    }
    double sum = 0, sum2 = 0;
    int n = 0;
    for (const live::Judgement& j : judge.Log()) {
        if (j.release || j.grade == Grade::Miss) continue;
        sum += j.offset_ms;
        sum2 += j.offset_ms * j.offset_ms;
        ++n;
    }
    const double mean = n ? sum / n : 0, sd = n ? std::sqrt(std::max(0.0, sum2 / n - mean * mean)) : 0;
    SetPadLayout(PadLayout::Menu);
    SetLiveHome(false);
    LogInfo("live result: Perfect {} Great {} Good {} Bad {} Miss {}, max combo {}, score {:.0f} + combo bonus {:.0f} "
            "(max {:.0f}); press offset mean {:+.1f} ms, sd {:.1f} ms over {} hits",
            judge.counts[0], judge.counts[1], judge.counts[2], judge.counts[3], judge.counts[4], judge.max_combo,
            judge.score, judge.Bonus(), judge.MaxScore(), mean, sd, n);
    if (result) {
        // a viewed live has no judging: it is finished when its music ended (M16 R4; before, never)
        // the result adds the combo bonus to the score and rates it (eboot 0xAADB0); the HUD showed the score alone
        *result = {opt.song, opt.variant, {}, judge.max_combo, judge.FinalScore(), opt.view ? view_ending : judge.Finished(),
                   closed, judge.ClearRate(true), judge.Rank(true)};
        result->skip = skip;
        result->full_combo = judge.full_combo;
        result->played_ms = std::max(0.0, played_ms);
        std::copy(judge.counts.begin(), judge.counts.end(), result->counts.begin());
        result->costume = dressed.costume;
        result->photos = std::move(photos);
        result->camera_seconds = std::move(camera_seconds);
        result->finale_focus = finale_focus ? opt.focus_member : 0;
    }
    return 0;
}

bool RunCalibration(SDL_Window* window, Renderer& renderer, AudioOutput& audio, AppSettings& settings, long max_frames) {
    route::SetScreen("calibrate");
    menu_sound::Mute(true);  // a tap is a timing tap, not a menu key
    struct Unmute {
        ~Unmute() { menu_sound::Mute(false); }
    } unmute;
    // click track: 2 s silence, then 24 clicks at 120 BPM (a 15 ms 1 kHz tone burst each)
    constexpr int kRate = 48000, kClicks = 24;
    constexpr double kFirst = 2000, kBeat = 500;
    cri::Pcm pcm{kRate, 2, std::vector<int16_t>(size_t(kRate * (kFirst + kBeat * (kClicks + 2)) / 1000) * 2)};
    for (int c = 0; c < kClicks; ++c) {
        const size_t start = size_t((kFirst + kBeat * c) * kRate / 1000);
        for (size_t i = 0; i < size_t(kRate * 15 / 1000); ++i) {
            const double env = 1.0 - double(i) / (kRate * 0.015);
            const auto s = int16_t(12000 * env * std::sin(2 * 3.14159265358979 * 1000 * double(i) / kRate));
            pcm.samples[(start + i) * 2] = pcm.samples[(start + i) * 2 + 1] = s;
        }
    }
    SDL_SetWindowTitle(window, "SIF port - calibration: press Space on every click");
    LogInfo("calibration: {} clicks at {:.0f} ms intervals", kClicks, kBeat);
    audio.Play(std::move(pcm));
    std::vector<double> taps;
    double last_tap = -1e9;
    long frame = 0;
    for (bool running = true; running && (max_frames < 0 || frame < max_frames); ++frame) {
        SDL_Event e;
        while (PollEvent(e)) {
            if (e.type == SDL_EVENT_QUIT || (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_ESCAPE)) {
                running = false;
            } else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_SPACE) {
                const double t = audio.PlayheadMs(e.key.timestamp);  // no offset: this measures it
                const double nearest = kFirst + kBeat * std::round((t - kFirst) / kBeat);
                if (nearest >= kFirst && std::abs(t - nearest) < kBeat / 2) taps.push_back(t - nearest);
                last_tap = t;
            }
        }
        const double now = audio.PlayheadMs(SDL_GetTicksNS());
        if (renderer.BeginFrame()) {
            const float cx = float(renderer.Width()) / 2, cy = float(renderer.Height()) / 2;
            const double phase = std::fmod(std::max(0.0, now - kFirst), kBeat) / kBeat;  // visual beat
            const float beat[4] = {1, 0.85f, 0.2f, float(now >= kFirst ? 1.0 - phase : 0.0)};
            const float tap[4] = {0.4f, 0.8f, 1.0f, float(std::max(0.0, 1.0 - (now - last_tap) / 200))};
            renderer.DrawCircle(cx, cy, 80, 0.8f, beat);
            renderer.DrawCircle(cx, cy, 50, 0, tap);
            renderer.EndFrame();
        }
        if (!audio.Playing()) running = false;
    }
    if (taps.size() < 8) {
        LogWarn("calibration: only {} taps, nothing stored", taps.size());
        return false;
    }
    std::sort(taps.begin(), taps.end());
    const double median = taps[taps.size() / 2];
    settings.timing.audio_offset_ms = int(std::lround(median));
    LogInfo("calibration: {} taps, median offset {:+.1f} ms (range {:+.1f} .. {:+.1f}); stored as audio_offset_ms",
            taps.size(), median, taps.front(), taps.back());
    return true;
}

}
