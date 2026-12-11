// Headless autoplay test for the live (song play) rules. Synthetic: window edges, combo, holds. With the CUSA24620
// dump folder as the first argument: song 0010 (ac_challenge chart) autoplayed at fixed input offsets.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>

#include "game/live/chart.h"
#include "game/live/effect.h"
#include "game/live/face.h"
#include "game/live/judge.h"
#include "game/live/song.h"
#include "game/save/save.h"
#include "engine/formats/blbn.h"
#include "engine/formats/efx.h"
#include "engine/fs/vfs.h"
#include "engine/platform/os.h"

using namespace sif::live;

static int failures = 0;
static void Check(bool ok, const std::string& what) {
    if (!ok) {
        ++failures;
        std::fprintf(stderr, "FAIL %s\n", what.c_str());
    }
}

// Presses every note `offset` ms late (negative = early) and releases holds `release_offset` ms late.
static Judge Autoplay(const Chart& chart, const WindowSet& w, double offset, double release_offset = 0,
                      const ScoreRules& rules = {}) {
    Judge j;
    j.Reset(chart, w, rules);
    struct Input { double t; int lane; bool press; };
    std::vector<Input> inputs;
    for (const Note& n : chart.notes) {
        inputs.push_back({n.time_ms + offset, n.lane, true});
        inputs.push_back({(n.IsHold() ? n.end_ms + release_offset : n.time_ms + offset + 30), n.lane, false});
    }
    std::stable_sort(inputs.begin(), inputs.end(), [](const Input& a, const Input& b) { return a.t < b.t; });
    for (const Input& in : inputs) {
        j.Update(in.t);
        in.press ? j.Press(in.lane, in.t) : j.Release(in.lane, in.t);
    }
    j.Update(chart.notes.empty() ? 0 : chart.notes.back().time_ms + 100000);
    return j;
}

static WindowSet GameWindows() {  // the values of s_EvaluateRangeDatas groups 0 and 1 (live_params.bin)
    WindowSet w;
    w.press.early = w.press.late = {40, 133, 200, 267};
    w.release.early = w.release.late = {133, 200, 267, 333};
    return w;
}

static void Synthetic() {
    Chart c;
    for (int i = 0; i < 10; ++i) c.notes.push_back({i % kLanes, 1000.0 + 500 * i, -1});
    c.notes.push_back({4, 7000, 8000});  // one hold
    const WindowSet w = GameWindows();
    const Judge perfect = Autoplay(c, w, 0);
    Check(perfect.counts[0] == 12 && perfect.max_combo == 12 && perfect.Finished(), "autoplay: 12 Perfect (11 notes + 1 release)");
    // the 1000 ms hold has floor(1000 / (1000 / 24)) + 1 ticks (M20 F3; no beat length here, so its real one) of
    // round(0.033 x 100) = 3 points (eboot 0x9ECC0, 0xA9D80)
    const int ticks = int(std::floor(1000.0 / ScoreRules{}.tick_interval_ms)) + 1;
    Check(perfect.score == 1200 + ticks * 3, "autoplay: 12 x 100 points + the ticks x 3");
    Check(Autoplay(c, w, 0, 0, {3.0}).score == 12 * 300 + ticks * 10, "difficulty multiplier 3.0 (ac_challenge)");
    Check(Autoplay(c, w, 0, -400).score == 11 * 100 + 10 + 14 * 3, "hold let go at 600 ms: 14 ticks, Bad release");
    // window edges are strict except the Bad bound (eboot 0xA0070)
    Check(Autoplay(c, w, 39).counts[0] == 12, "+39 ms is Perfect");
    Check(Autoplay(c, w, 40).counts[1] == 11, "+40 ms is Great (strict edge)");
    Check(Autoplay(c, w, -132).counts[1] == 11, "-132 ms is Great");
    Check(Autoplay(c, w, -133).counts[2] == 11, "-133 ms is Good (strict edge)");
    const Judge late = Autoplay(c, w, 250);
    Check(late.counts[3] == 11 && late.max_combo == 0, "+250 ms: 11 Bad, a Bad hold press ends the hold, combo broken");
    Check(late.score == 11 * 10, "Bad scores 10 points (weight 0.1), no ticks");
    // the result's max keeps floor(length / 41) ticks (eboot FUN_000a94f0), so a play can pass it (the game's too)
    Check(perfect.MaxScore() == 1200 + 24 * 3, "maximum score: judgements + floor(1000 / 41) = 24 ticks");
    // M19 V1 (eboot 0xAADB0, 0xA94F0): the combo bonus = max combo / judgements x max x 0.2; a hold counts its press and
    // release in both, so a full combo adds 20 %
    Check(perfect.Bonus() == std::round(perfect.MaxScore() * 0.2) && perfect.FinalScore() == perfect.score + perfect.Bonus(),
          "combo bonus: a full combo adds 20 % of the max");
    Check(late.Bonus() == 0, "no combo, no bonus");
    Check(perfect.Rank() == 4 && late.Rank() == 0, "rank: clear rate 1.0 is the 4th threshold (0.925), 0.09 below the 1st");
    const Judge none = Autoplay(c, w, 400);  // outside every window: inputs ignored, all notes time out
    Check(none.counts[4] == 11, "no hit: 11 Misses (an unpressed hold is one Miss)");
    Check(Autoplay(c, w, 0, 150).counts[1] == 1, "hold released 150 ms late: Great release");
    Check(Autoplay(c, w, 0, -400).counts[3] == 1, "hold released before its release window: Bad");
}

static void Groups() {
    Chart c;
    for (double t : {100.0, 100.0, 200.0, 300.0, 300.5, 301.0, 400.0, 500.0, 500.0}) c.notes.push_back({0, t, -1});
    GroupNotes(c);
    std::string got;
    for (const Note& n : c.notes) got += std::to_string(n.group) + " ";
    Check(got == "0 0 -1 1 1 1 -1 2 2 ", "simultaneous groups numbered in song order, lone notes -1: " + got);
    // heads and hold tails are numbered together in time order (H4, rule A)
    const auto groups = [](std::initializer_list<Note> notes) {
        Chart h;
        h.notes = notes;
        GroupNotes(h);
        std::string s;
        for (const Note& n : h.notes) s += std::to_string(n.group) + "/" + std::to_string(n.end_group) + " ";
        return s;
    };
    got = groups({{0, 100, 200}, {1, 100, 200}, {0, 300, 400}, {1, 300, 400}});
    Check(got == "0/1 0/1 2/3 2/3 ", "two hold pairs: heads orange (even), tails blue (odd): " + got);
    got = groups({{0, 100, 300}, {1, 100, 300}, {2, 200, -1}, {3, 200, -1}});
    Check(got == "0/2 0/2 1/-1 1/-1 ", "a tap pair between a hold pair's heads and tails takes the next number: " + got);
    got = groups({{0, 100, 200}, {1, 100, 250}});
    Check(got == "0/-1 0/-1 ", "holds that start together but end apart: no tail group: " + got);
    // a hold that ends as another note is pressed: the tail and the press share one group (the user's PS4 still)
    got = groups({{0, 100, 300}, {2, 300, -1}});
    Check(got == "-1/0 0/-1 ", "a tail and a tap at one time: one group: " + got);
    got = groups({{0, 100, 300}, {2, 300, -1}, {3, 300, -1}});
    Check(got == "-1/0 0/-1 0/-1 ", "a tail and two taps at one time: one group: " + got);
    got = groups({{0, 100, 300}, {1, 100, 300}, {2, 300, -1}, {3, 400, -1}});
    Check(got == "0/1 0/1 1/-1 -1/-1 ", "a hold pair's tails and a tap: one group after the heads' group: " + got);
}

// Live skills (M11 S5): a chart with one icon note per phase (the first is phase 0's skill note), then plain taps.
static void Skills() {
    WindowSet w = GameWindows();
    w.press_wide.early = w.press_wide.late = {60, 153, 220, 287};  // groups 2-3: +20 ms (live_params.bin)
    w.release_wide.early = w.release_wide.late = {153, 220, 287, 353};
    Chart c;
    c.phase_ms = {0, 20000, 30000};
    // the icon channels of phases 1-3 are 2, 4, 3 (V4)
    for (auto [t, ch] : {std::pair{1000.0, 2}, {1500.0, 2}, {20000.0, 4}, {30000.0, 3}}) c.notes.push_back({0, t, -1, -1, -1, ch});
    c.notes.push_back({1, 2000, -1});
    c.notes.push_back({2, 3000, 3500});  // a hold
    c.notes.push_back({1, 8000, -1});    // after a 5 s skill fired at 1000
    std::stable_sort(c.notes.begin(), c.notes.end(), [](const Note& a, const Note& b) { return a.time_ms < b.time_ms; });
    MarkSkillNotes(c, {true, false, true});
    std::string got;
    for (const Note& n : c.notes) got += std::to_string(n.skill) + " ";
    Check(got == "0 -1 -1 -1 -1 -1 2 ", "skill notes: the first icon note of each set slot's phase: " + got);
    {
        // the Rhythm Icon bag (0xA0D80): 9 minus the set cards; a channel-2 note in phase 3 is no icon
        Chart b;
        b.phase_ms = {0, 20000, 30000};
        for (int i = 0; i < 12; ++i) b.notes.push_back({0, 100.0 * i, -1, -1, -1, 2});
        b.notes.push_back({0, 30000, -1, -1, -1, 2});
        MarkSkillNotes(b, {true, true, false});
        int icons = 0;
        for (const Note& n : b.notes) icons += n.icon;
        Check(icons == 8 && b.notes[0].skill == 0 && b.notes[0].icon && b.notes[7].icon && !b.notes[8].icon,
              "the bag: one skill note + 7 drawn icons, then none: " + std::to_string(icons));
    }
    const auto play = [&](std::vector<Skill> skills, bool hit_skill_note, double tap_offset) {
        Judge j;
        j.Reset(c, w, {}, std::move(skills));
        if (hit_skill_note) {
            j.Press(0, 1000);
            j.Press(0, 1500);
        }
        j.Update(1990);
        j.Press(1, 2000 + tap_offset);
        j.Update(7990);
        j.Press(1, 8000 + tap_offset);
        return j;
    };
    const auto grade = [](const Judge& j, int note) {
        for (const Judgement& g : j.Log()) {
            if (g.note == note && !g.release) return g.grade;
        }
        return Grade::Miss;
    };
    // +150 ms late: Good in the normal windows (Great < 133), Great in the wide ones (< 153)
    const Skill support{0, 11000, 13, 5000, 82};
    Judge j = play({support}, true, 150);
    Check(grade(j, 2) == Grade::Great && grade(j, 4) == Grade::Good, "Judge Support: +20 ms windows for 5 s from the hit");
    Check(j.SkillLog().size() == 1 && j.SkillLog()[0].t_ms == 1000 && j.SkillLog()[0].until_ms == 6000, "Judge Support fired once, 1000-6000 ms");
    j = play({support}, false, 150);
    Check(grade(j, 2) == Grade::Good && j.SkillLog().empty(), "a missed skill note fires nothing");
    j = play({{0, 11001, 0, 5000, 82}}, true, 150);
    Check(grade(j, 2) == Grade::Great && grade(j, 4) == Grade::Good, "Judge Plus: Good -> Great while active");
    j = play({{0, 11001, 0, 5000, 82}}, true, 50);
    Check(grade(j, 2) == Grade::Perfect, "Judge Plus: Great -> Perfect");
    j = play({{0, 11002, 1, 5000, 82}}, true, 150);
    Check(grade(j, 2) == Grade::Good && j.combo == 0 && j.max_combo == 3, "Combo Support: a Good keeps the combo while active");
    // M29 T2: FULL COMBO is cleared by a combo break only (the live's flag bit 1)
    j = play({}, true, 150);
    Check(!j.full_combo, "FULL COMBO: a Good with no skill breaks the combo and clears it");
    j = play({{0, 11009, 38, 5000, 82}}, true, 160);
    Check(grade(j, 2) == Grade::Good && j.max_combo == 3, "Judge Support +: wide windows, and a Good keeps the combo");
    // Starting Combo Support: wide windows from the start until the first combo break
    j = play({{1, 11010, 17, 0, 1}}, true, 150);
    Check(grade(j, 2) == Grade::Great, "Starting Combo Support: wide windows from the start");
    Check(grade(j, 4) == Grade::Good && j.SkillLog().size() == 1, "Starting Combo Support: ends at the first combo break (the missed hold)");
    // Finale Support: missed icons are collected, `amount` times
    j = play({{1, 11003, 14, 0, 2}}, false, 0);
    j.Update(100000);
    Check(j.icons == 2 && j.SkillLog().size() == 2, "Finale Support (2): 2 of 4 missed icons collected");
    // Long Notes Support: a hold pressed while active ends Perfect without a release
    {
        Judge h;
        h.Reset(c, w, {}, {{0, 11005, 15, 5000, 82}});
        h.Press(0, 1000);
        h.Update(2990);
        h.Press(2, 3000);
        h.Release(2, 3100);  // let go early: ignored
        h.Update(3600);
        bool perfect_end = false;
        for (const Judgement& g : h.Log()) perfect_end |= g.note == 3 && g.release && g.grade == Grade::Perfect;
        Check(perfect_end && !h.Held(3), "Long Notes Support: the hold ends Perfect at its end without a release");
        Judge plain;
        plain.Reset(c, w);
        plain.Press(2, 3000);
        plain.Release(2, 3100);
        Check(plain.counts[3] == 1, "without it, letting go early is a Bad release");
    }
}

static void Real(const char* root) {
    sif::Vfs vfs;
    Check(vfs.Mount(sif::os::PathFromUtf8(root)), "mount");
    Song song;
    std::string error;
    Check(LoadSong(vfs, 10, 4, song, &error), "load song 0010 variant 04: " + error);
    std::printf("chart %s: %zu notes, lead-in %.0f ms, %.0f BPM, %d skipped\n", song.chart_name.c_str(),
                song.chart.notes.size(), song.chart.lead_in_ms, song.chart.first_bpm, song.chart.skipped);
    Check(song.chart.notes.size() == 466 + 27 && song.chart.lead_in_ms == 3428, "song 0010/04: 466 + 27 extra notes, lead-in 3428 ms");
    // stage-screen movies (M8 V3; shadPS4: song 0340 opened monitor_006, 0120 monitor_005, on stage 1)
    Check(song.monitor == 5, "song 0010: stage screens play monitor 5 (s_music_datas +0x124)");
    for (const auto& [id, want] : {std::pair{340, 6}, {120, 5}, {1010, 9}}) {
        Song s;
        Check(LoadMusicRecord(vfs, id, s) && s.monitor == want, "song " + std::to_string(id) + ": monitor " + std::to_string(want));
    }
    Check(MonitorMoviePath(vfs, 6, 1) == "movie/monitor_006.usm", "stage 1: movie/monitor_006.usm");
    Check(MonitorMoviePath(vfs, 6, 6) == "movie/monitor_006_b.usm", "stage 6 (byte +0x2F = 1): the _b strip");
    Check(MonitorMoviePath(vfs, 0, 1).empty(), "no monitor number: no movie");
    for (int n : {1, 2, 3, 4, 5, 6, 7, 9, 51, 52, 53}) {
        Check(vfs.Exists(MonitorMoviePath(vfs, n, 17)), "movie for monitor " + std::to_string(n) + " is in the dump");
    }
    // M29 T3: the medley's interval shots, s_stage_datas +0x44 (st102: the first shot's eye, fov 15, its drift 3 back)
    std::array<IntervalShot, 5> shots;
    Check(LoadIntervalShots(vfs, 102, shots) && std::abs(shots[0].eye[0] + 27.03f) < 0.01f && shots[0].fov_deg == 15.0f &&
              shots[0].eye_drift[2] == -3.0f && shots[4].eye[0] > 28.0f,
          "interval shots read from stage_datas.bin (st102)");
    const WindowSet& w = song.windows;
    Check(w.press.early[0] == 40 && w.press.late[3] == 267 && w.release.late[3] == 333, "windows read from live_params.bin");
    Check(w.press_wide.early[0] == 60 && w.press_wide.late[3] == 287 && w.release_wide.late[3] == 353, "groups 2-3: the same +20 ms (Judge Support)");
    for (double off : {0.0, 30.0, -100.0, 180.0}) {
        const Judge j = Autoplay(song.chart, w, off);
        std::printf("offset %+5.0f ms: P %d  Gr %d  Go %d  B %d  M %d  max combo %d  score %.0f\n", off, j.counts[0],
                    j.counts[1], j.counts[2], j.counts[3], j.counts[4], j.max_combo, j.score);
        Check(j.Finished(), "autoplay finishes");
        Check(j.full_combo == (j.counts[2] + j.counts[3] + j.counts[4] == 0), "FULL COMBO: set unless a Good, Bad or Miss broke the combo");
    }
    const Judge p = Autoplay(song.chart, w, 0, 0, song.rules);
    Check(p.counts[1] + p.counts[2] + p.counts[3] + p.counts[4] == 0, "song 0010 autoplay: all Perfect");
    Check(song.rules.multiplier == 3.0f && song.rules.tick_ms == 41, "song 0010/04 (ac_challenge): multiplier 3.0");
    Check(song.rules.rank_rates[0] == 0.45f && song.rules.rank_rates[5] == 1.2f, "rank thresholds read (+0x138..+0x14C)");
    // M19 V1: the maximum includes the finale (eboot 0xA94F0), so an all-Perfect play with it reaches about the maximum
    Check(p.finale && std::abs(p.score - p.MaxScore()) < 0.01 * p.MaxScore(), "song 0010/04: all Perfect with the finale ~ the maximum");
    Check(song.group == 0, "song 0010: group 0 (mu's)");
    Check(song.dance_start_frame == 972, "song 0010: music starts at dance frame 972 (s_music_datas +0x104)");
    std::printf("song 0010/04 all Perfect: score %.0f\n", p.score);
    // song 0340 ac_easy: the chart measured on the game's result screens in shadPS4
    Song easy;
    Check(LoadSong(vfs, 340, 0, easy, &error), "load song 0340 variant 00: " + error);
    // channels 2-4 are played: the game's result counts 101 + 27 = 128 (Easy) and 167 + 27 = 194 (Normal) notes
    Check(easy.chart.notes.size() == 128, "song 0340/00: 101 + 27 extra notes = 128, got " + std::to_string(easy.chart.notes.size()));
    // M22 T2: the lip clock is the chart's, 180 ms ahead: 0340's first syllable (frame 288) plays at 9.42 s, just before
    // its first note at 9.6 s (lead-in 4.8 s)
    Check(easy.chart.lead_in_ms == 4800 && std::abs(LipFrame(9420, easy.chart.lead_in_ms) - 288) < 0.01f &&
              easy.chart.notes.front().time_ms == 9600,
          "lip clock: 0340 frame 288 at 9.42 s");
    Song normal;
    Check(LoadSong(vfs, 340, 1, normal, &error) && normal.chart.notes.size() == 194, "song 0340/01: 167 + 27 = 194 notes");
    int icons = 0;
    for (const Note& n : normal.chart.notes) icons += n.icon;
    Check(icons == kFinaleIcons, "song 0340/01: nine icon notes, got " + std::to_string(icons));
    std::printf("song 0340/01 phases %.0f %.0f %.0f ms, finale %.0f ms\n", normal.chart.phase_ms[0], normal.chart.phase_ms[1],
                normal.chart.phase_ms[2], normal.chart.finale_ms);
    // G0: finale at audio 108.7 s; phases in order before it
    const auto& ph = normal.chart.phase_ms;
    Check(ph[0] > 0 && ph[0] < ph[1] && ph[1] < ph[2] && ph[2] < normal.chart.finale_ms &&
              std::abs(normal.chart.finale_ms - 108700) < 500,
          "song 0340: phase 1 and finale times from channel 5");
    const Judge all = Autoplay(normal.chart, w, 0, 0, normal.rules);
    Check(all.icons == kFinaleIcons && all.finale, "autoplay collects all nine icons and plays the finale");
    Check(Autoplay(normal.chart, w, 1000).icons == 0, "no hit, no icon");
    Check(normal.rules.finale_multiplier == 3.0f, "finale multiplier 3.0 (s_CommonParam +0x120)");
    // M10 K1: home-version charts. 0340 HYPER with no input: the game's result counts MISS 414 (389 ch1 events, 2 of
    // them note 0, plus 27 extra notes); every home note is on one of the six home lanes
    Check(!normal.chart.home, "song 0340/01 is an arcade chart");
    for (int v : {10, 11, 12, 13}) {
        Song home;
        Check(LoadSong(vfs, 340, v, home, &error), "load song 0340/" + std::to_string(v) + ": " + error);
        Check(home.chart.home, "song 0340/" + std::to_string(v) + " is a home chart");
        std::array<int, kLanes> per_lane{};
        for (const Note& n : home.chart.notes) ++per_lane[size_t(n.lane)];
        int off_home = 0;
        for (int l = 0; l < kLanes; ++l) {
            if (std::find(kHomeLanes.begin(), kHomeLanes.end(), l) == kHomeLanes.end()) off_home += per_lane[size_t(l)];
        }
        Check(off_home == 0, "song 0340/" + std::to_string(v) + ": every note on a home lane");
        if (v <= 11) {
            Check(per_lane[2] == 0 && per_lane[6] == 0, "song 0340/" + std::to_string(v) + ": BEGINNER/STANDARD use L1 Down Cross R1 only");
        }
        std::printf("song 0340/%d: %zu notes, %d note-0 events skipped, difficulty index %d\n", v, home.chart.notes.size(),
                    home.chart.skipped, home.rules.difficulty);
        if (v == 12) {
            Check(home.chart.notes.size() == 414 && home.chart.skipped == 2, "song 0340/12: 387 + 27 = 414 notes, 2 note-0 events");
            const Judge none = Autoplay(home.chart, w, 1e6, 0, home.rules);
            Check(none.counts[4] == 414, "song 0340/12 with no hit: MISS 414, got " + std::to_string(none.counts[4]));
            Check(home.rules.difficulty == 7 && home.rules.approach_ms[2] == 1000, "song 0340/12: difficulty 7, Normal 1000 ms");
        }
    }
    // Rhythm Icon Speed (F3): s_CommonParam +0x00, row = difficulty index, Slow .. Fast; Normal measured in shadPS4 (about
    // 1.6 s visible on Easy, 1.3 s on Normal, the start hidden under the mic)
    Check(easy.rules.difficulty == 0 && easy.rules.approach_ms == std::array<double, 5>{2300, 2100, 1900, 1650, 1300},
          "song 0340/00: difficulty 0, travel 2300 .. 1300 ms");
    Check(normal.rules.difficulty == 1 && normal.rules.approach_ms[2] == 1600, "song 0340/01: difficulty 1, Normal 1600 ms");
    Check(song.rules.difficulty == 4 && song.rules.approach_ms[0] == 1200 && song.rules.approach_ms[4] == 650,
          "song 0010/04: difficulty 4, Slow 1200 .. Fast 650 ms");
    // the same play without the finale (icons taken off): every point before the finale is equal, after it x3
    Chart plain = normal.chart;
    for (Note& n : plain.notes) n.icon = false;
    const Judge no_finale = Autoplay(plain, w, 0, 0, normal.rules);
    Check(!no_finale.finale && no_finale.score < all.score, "no icons: no finale, below the play with it");
    std::printf("song 0340/01 all Perfect: %.0f without the finale, %.0f with it (clear rate %.3f); game run 1: HUD 49865\n",
                no_finale.score, all.score, all.ClearRate());
    // G0 run 1 (all Perfect): the result added 9,350 to the HUD score; the max and the bonus match it
    std::printf("song 0340/01: max %.0f, max combo %d of %zu notes, combo bonus %.0f (game: 9350), final %.0f\n", all.MaxScore(),
                all.max_combo, normal.chart.notes.size(), all.Bonus(), all.FinalScore());
    Check(all.MaxScore() == 46750 && all.Bonus() == 9350, "song 0340/01: max 46,750 and combo bonus 9,350, as the game");
    // M20 F3 (shadPS4 ALL PERFECT, the HUD read per frame): 49,865 before the bonus, 59,215 after it; hold ticks are
    // counted in beat time (floor(beat / 1/24 s) + 1); within 0.1 % (the long 165-BPM holds read one or two more)
    Check(std::abs(all.score - 49865) <= 50, "song 0340/01 all Perfect: within 50 of the game's 49,865, got " +
                                                 std::to_string(int(all.score)));
    Check(all.score > no_finale.score && all.ClearRate() <= 1.2, "the finale raises the score; clear rate capped at 1.2");
    std::vector<SongInfo> list;
    Check(LoadSongList(vfs, 1, list), "song list");
    for (const SongInfo& i : list) {
        if (i.id == 10) Check(i.group == 0 && i.unit == 0 && i.members.size() == 9 && i.stars[4] == 11, "list: 0010 mu's, 9 members, CHALLENGE level 11");
        if (i.id == 1940) Check(i.group == 2 && i.unit == 10 && i.members == std::vector<int>{21, 22}, "list: 1940 Saint Snow, members 21 and 22");
    }
    // M21 check: every listed song's lip-sync file gives syllables (the key area is header +8 x 8, not the last track
    // record's offset; Saint Snow's parts are slots 11-12)
    int lip_songs = 0;
    for (const SongInfo& i : list) {
        LipTracks l;
        bool any = false;
        if (LoadLipSync(vfs, i.id, l, &error)) for (const auto& part : l) any |= !part.empty();
        lip_songs += any;
        if (!any) std::printf("song %04d: no syllables\n", i.id);
    }
    Check(lip_songs == int(list.size()), "lip sync in every song: " + std::to_string(lip_songs) + " of " + std::to_string(list.size()));
    std::vector<StageInfo> stages;
    Check(LoadStageList(vfs, 1, stages) && stages.size() == 30 && stages[0].id == 1 && stages[0].name == "Live Show Stage" &&
              stages.back().id == 112 && stages.back().name == "HAKODATE",
          "stage list: 30 stages, Live Show Stage .. HAKODATE");
    {  // M30 T4: stage locks (s_stage_datas +0x28 group, +0x2E locked) and the unlock after a live
        const auto find = [&](int id) { return std::find_if(stages.begin(), stages.end(), [&](const StageInfo& s) { return s.id == id; }); };
        Check(find(3) != stages.end() && !find(3)->locked && find(4)->locked && find(101)->locked && !find(102)->locked &&
                  find(101)->group == 1 && find(19)->group == 0,
              "stage locks: 3 and 102 open, 4 and 101 locked; groups 0 and 1");
        sif::save::SaveData old_save, fresh;
        sif::save::Mark(fresh, "stage_open", 0);
        Check(!sif::save::StageLocked(old_save, 4, true) && sif::save::StageLocked(fresh, 4, true), "stage locks: only a new save locks");
        Check(UnlockNextStage(old_save, stages, "st001") == 0, "stage unlock: an old save has nothing to open");
        const int a = UnlockNextStage(fresh, stages, "st001"), b = UnlockNextStage(fresh, stages, "st001");
        const int c = UnlockNextStage(fresh, stages, "st102");
        Check(a == 4 && b == 5 && c == 101 && !sif::save::StageLocked(fresh, 4, true),
              "stage unlock: st001 opens 4 then 5; st102 opens 101 (Aqours' order)");
    }
    std::vector<DressInfo> dresses;
    Check(LoadDressList(vfs, 1, dresses) && dresses.size() == 70 && dresses[0].id == 31, "costume list: 70 costumes, first 31");
    for (const SongInfo& i : list) {
        if (i.id == 20) Check(PickCostume(vfs, i, dresses) == "d004", "costume: Snow Halation wears its own (d004)");
        if (i.id == 30) Check(PickCostume(vfs, i, dresses) == "d000", "costume: a song without its own costume -> d000");
        if (i.id == 30) Check(CostumesFor(vfs, i, dresses).front().id == 0, "costume list for 0030 starts with the uniform");
        if (i.id == 1940) {
            std::vector<int> ids;
            for (const DressInfo& d : CostumesFor(vfs, i, dresses)) ids.push_back(d.id);
            Check(ids.size() == 3 && ids[0] / 100 == 2 && ids[1] / 100 == 2 && ids[2] / 100 == 2, "costume list for 1940: the 3 Saint Snow costumes");
        }
        if (i.id == 1940) Check(PickCostume(vfs, i, dresses).starts_with("d2"), "costume: Saint Snow -> one of theirs (d2xx)");
    }
    Song aqours;
    Check(LoadSong(vfs, 1020, 4, aqours, &error) && aqours.group == 1, "song 1020 (Aozora Jumping Heart): group 1 (Aqours)");
    int holds = 0, ticks = 0;
    for (const Note& n : easy.chart.notes) {
        if (!n.IsHold()) continue;
        ++holds;
        ticks += int(std::round((n.end_ms - n.time_ms) / easy.rules.tick_ms));
    }
    const Judge e = Autoplay(easy.chart, w, 0, 0, easy.rules);
    std::printf("song 0340/00: %zu notes, %d holds, %d ticks, %d skipped, multiplier %.1f, all Perfect %.0f\n",
                easy.chart.notes.size(), holds, ticks, easy.chart.skipped, easy.rules.multiplier, e.score);

    // faces (M19 V7): song 0010's slot 1 has 45 face keys, the second preset 73 at frame 357 for 28 frames; preset 73
    // is brow 221 + eyes 125; song 1320 (Chika, Riko, You) uses slots 1, 2 and 5 only
    FaceTracks faces;
    FacePresets presets;
    Check(LoadFaceTimeline(vfs, 10, faces, &error) && LoadFacePresets(vfs, presets, &error), "faces load: " + error);
    Check(faces[1].size() == 45 && faces[1][1].frame == 357 && faces[1][1].length == 28 && faces[1][1].preset == 73,
          "song 0010 slot 1: 45 keys, preset 73 at 357 for 28");
    const auto numbers = [](const std::vector<FaceClip>& v) {
        std::vector<int> n;
        for (const FaceClip& c : v) n.push_back(c.clip);
        return n;
    };
    Check(numbers(presets[73]) == std::vector<int>{221, 125} && numbers(presets[72]) == std::vector<int>{211, 115}, "presets 72, 73");
    // M22 T6 part 5: keys are in full from their start (the live's 0-frame fade-in; presets 72, 73, 56 all weight 1)
    const std::vector<FaceClip> at360 = FaceClipsAt(faces[1], presets, 360);
    Check(numbers(at360) == std::vector<int>{221, 125, 11} && at360[0].weight == 1 && at360[2].weight == 1 &&
              at360[0].start == 357 && at360[2].start == 360,
          "frame 360: preset 73 from 357 and 56 (happy) from 360, both in full");
    // the key's float is its clips' speed, not a weight: 0340 slot 3's preset 72 at 1158 (0.6) closes the eyes in full
    FaceTracks f340k;
    Check(LoadFaceTimeline(vfs, 340, f340k, &error) && f340k[3].size() > 1 && f340k[3][1].frame == 1158 &&
              std::abs(f340k[3][1].speed - 0.6f) < 1e-6f && FaceClipsAt(f340k[3], presets, 1200).back().weight == 1 &&
              std::abs(FaceClipsAt(f340k[3], presets, 1200).back().speed - 0.6f) < 1e-6f,
          "song 0340 slot 3 at 1200: eyes 115 at weight 1, speed 0.6");
    // M22 T8: a key ends 10.8 frames (180 ms) early and fades out over its blend (12), eased: 1158 + 168 - 10.8 =
    // 1315.2; at 1320 (0.4 of the way) 0.6^2 = 0.36; gone by 1327.2
    Check(std::abs(FaceClipsAt(f340k[3], presets, 1320).back().weight - 0.36f) < 1e-4f &&
              FaceClipsAt(f340k[3], presets, 1315).back().weight == 1 && FaceClipsAt(f340k[3], presets, 1328).empty(),
          "song 0340 slot 3: the key at 1158 fades out over 1315.2-1327.2");
    // M20 F7: Finale Focus keys (tag 0x31), one per slot of the line-up; song 0340: slots 1, 3, 4 at frame 6895
    FaceTracks f340;
    FocusFrames focus;
    Check(LoadFaceTimeline(vfs, 340, f340, &error, &focus) && focus[1] == 6895 && focus[3] == 6895 && focus[4] == 6895 &&
              focus[2] == -1, "song 0340: Finale Focus keys at 6895 for slots 1, 3, 4");
    // M23 T4: the effect reader: every effect in effect/ef.pac parses to its size; ef_032_flowershower (T3): one
    // emitter "FlowerShower", a 15 x 4 x 2 box, 10 per 1 + 1 frames, life 200 +-30 %, speed 0.5, texture
    // ef_00_sakura_mono on an 8 x 8 sheet at 30 fps with random flips, and the ejection curve 3.5 -> 0
    {
        std::vector<sif::pac::ArcEntry> entries;
        int effects = 0, parsed = 0;
        sif::efx::Effect shower;
        Check(vfs.List("effect/ef.pac", entries), "effect/ef.pac lists");
        for (const sif::pac::ArcEntry& e : entries) {
            const std::string name = e.name.substr(0, e.name.find(".efxa"));
            std::vector<uint8_t> file;
            sif::efx::Effect fx;
            if (!vfs.Read("effect/ef.pac/" + e.name + "/" + name, file)) continue;
            ++effects;
            if (sif::efx::Parse(file, fx, &error)) ++parsed;
            if (name == "ef_032_flowershower") shower = fx;
        }
        Check(effects > 300 && parsed == effects, "efx: " + std::to_string(parsed) + " of " + std::to_string(effects) + " parse");
        const sif::efx::Emitter* fs = shower.emitters.empty() ? nullptr : &shower.emitters[0];
        Check(fs && fs->name == "FlowerShower" && fs->shape == 3 && fs->box[0] == 15 && fs->count.value == 10 &&
                  fs->interval.value == 1 && fs->life.value == 200 && fs->life.percent && fs->speed.value == 0.5f &&
                  shower.textures.size() == 1 && shower.textures[0] == "ef_00_sakura_mono" && fs->columns == 8 &&
                  fs->sheet_mode == 2 && fs->sheet_fps == 30 && fs->flip[0] == 2 && fs->Find(0x000) &&
                  std::abs(fs->Find(0x000)->At(0) - 3.5f) < 1e-4f && std::abs(fs->Find(0x000)->At(0.5f) - 1.75f) < 1e-4f,
              "efx: ef_032_flowershower's emitter");
        // M24 T3: its blend (alpha), radial speed 1, size 0.2 x 0.3 x scale 0.3, forces 0 / 1 / 2 (gravity 1 +-50 %)
        Check(fs && fs->blend == 0 && fs->radial.value == 1 && std::abs(fs->width.value - 0.2f) < 1e-4f &&
                  std::abs(fs->scale.value - 0.3f) < 1e-4f && fs->forces.slots == std::vector<int>{0, 1, 2} &&
                  fs->forces.gravity.value == 1 && std::abs(fs->forces.speed[2].value + 0.05f) < 1e-4f,
              "efx: ef_032_flowershower's blend, radial speed, size and forces");
    }
    // M23 T2: the whole 0x31 key: 0340 slot 1's eye (0.02, 1.15, 1.45), offset (0.02, 0.07, 0), a 16 degree lens
    FocusKeys fkeys;
    Check(LoadFaceTimeline(vfs, 340, f340, &error, nullptr, nullptr, nullptr, nullptr, &fkeys) && fkeys[1].frame == 6895 &&
              std::abs(fkeys[1].eye[1] - 1.15f) < 0.01f && std::abs(fkeys[1].eye[2] - 1.45f) < 0.01f &&
              std::abs(fkeys[1].offset[1] - 0.07f) < 0.01f && fkeys[1].fov == 16.0f && fkeys[2].frame == -1,
          "song 0340 slot 1: the Finale Focus key's eye, offset and lens");
    // M22: the face timeline runs on the chart's clock: 0340's Finale Focus key (6895) falls at its last note
    {
        const double key_ms = 6895 / 0.06 + easy.chart.lead_in_ms, last_ms = easy.chart.notes.back().time_ms;
        Check(std::abs(FaceFrame(key_ms, easy.chart.lead_in_ms) - 6895) < 0.01f && std::abs(key_ms - last_ms) < 6000,
              "face clock: 0340 Finale Focus at " + std::to_string(int(key_ms)) + " ms, last note " + std::to_string(int(last_ms)));
    }
    // M22 T5: tag 0x15, the gaze: 1320 slot 1 starts with a direction (kind 2, direction 0), looks at the camera
    // (kind 0) from 205, at direction 7 from 4575 and at slot 5 from 5560
    {
        FaceTracks faces1320;
        GazeTracks gaze;
        Check(LoadFaceTimeline(vfs, 1320, faces1320, &error, nullptr, &gaze) && gaze[1].size() > 20, "1320 gaze keys");
        const GazeKey* g0 = GazeAt(gaze[1], 10), *g1 = GazeAt(gaze[1], 300), *g2 = GazeAt(gaze[1], 4600), *g3 = GazeAt(gaze[1], 5570);
        Check(g0 && g0->kind == 2 && g0->direction == 0 && g0->flag == 'd' && g1 && g1->frame == 205 && g1->kind == 0 &&
                  g1->flag == 'e' && g2 && g2->kind == 2 && g2->direction == 7 && g3 && g3->kind == 1 && g3->target == 5 &&
                  !GazeAt(gaze[1], -1),
              "1320 slot 1 gaze: direction 0, camera, direction 7, slot 5");
        // M22 T6 part 7: keys end (the eyes rest between them). 0320 slot 8 (Hanayo): slot 2 at 1434 for 84 and 1530
        // for 42, then nothing until 4758; slot 3 (Kotori): the camera at 2129 for 67, 'd'
        GazeTracks g320;
        Check(LoadFaceTimeline(vfs, 320, faces1320, &error, nullptr, &g320) && GazeAt(g320[8], 1500) &&
                  GazeAt(g320[8], 1500)->kind == 1 && GazeAt(g320[8], 1500)->target == 2 && GazeAt(g320[8], 1500)->bone == 0 &&
                  !GazeAt(g320[8], 1600) && !GazeAt(g320[8], 3000) && GazeAt(g320[3], 2150) &&
                  GazeAt(g320[3], 2150)->kind == 0 && GazeAt(g320[3], 2150)->flag == 'd' && !GazeAt(g320[3], 2196),
              "0320 gaze: Hanayo at slot 2 until 1572, then at rest; Kotori at the camera 2129-2196");
        // M22 T8: 0070 slot 1: tag 0x16 (the gaze's strength) 40 % 'd' at 3865 for 577, beside the direction key there;
        // tag 0x14 (blinks off) over the whole song; 0010 slot 1's 0x14 keys leave gaps (0-432, then 438)
        GazeTracks g70;
        SpanTracks scale70, blinks70, scale10, blinks10;
        Check(LoadFaceTimeline(vfs, 70, faces1320, &error, nullptr, &g70, &scale70, &blinks70) && SpanAt(scale70[1], 4000) &&
                  SpanAt(scale70[1], 4000)->value == 40 && SpanAt(scale70[1], 4000)->flag == 'd' &&
                  GazeAt(g70[1], 4000) && GazeAt(g70[1], 4000)->kind == 2 && GazeAt(g70[1], 4000)->direction == 0 &&
                  SpanAt(blinks70[1], 0) && SpanAt(blinks70[1], 9000),
              "0070 slot 1: 0x16 40 % at 4000, direction 0; 0x14 all song");
        Check(LoadFaceTimeline(vfs, 10, faces1320, &error, nullptr, nullptr, &scale10, &blinks10) && SpanAt(blinks10[1], 100) &&
                  !SpanAt(blinks10[1], 425) && !SpanAt(blinks10[1], 436) && SpanAt(blinks10[1], 440),
              "0010 slot 1: blinks off 0-421.2, on until 438");
        EyeControl honoka, chika;
        Check(LoadEyeControl(vfs, 1, honoka, &error) && std::abs(honoka.max_a - 0.349066f) < 1e-5f &&
                  std::abs(honoka.min_a + 0.279253f) < 1e-5f && std::abs(honoka.b - 0.959931f) < 1e-5f && honoka.scale == 0.25f &&
                  LoadEyeControl(vfs, 11, chika, &error) && std::abs(chika.scale - 0.15f) < 1e-6f,
              "eye limits: Honoka 20 / -16 / 55 degrees x 0.25, Chika x 0.15: " + error);
    }
    FaceTracks k;
    Check(LoadFaceTimeline(vfs, 1320, k, &error) && !k[1].empty() && !k[2].empty() && !k[5].empty() && k[3].empty() &&
              k[9].empty(), "song 1320: slots 1, 2, 5");
    // M21 W2: song 1320's lip-sync file: parts in slots 2, 3, 6 (160, 131, 132 syllables); slot 2 starts "ha" (a) at 640
    // for 19 frames, "i" at 659
    LipTracks lips;
    Check(LoadLipSync(vfs, 1320, lips, &error) && lips[2].size() == 160 && lips[3].size() == 131 && lips[6].size() == 132 &&
              lips[1].empty(), "song 1320 lip sync: " + error);
    Check(!lips[2].empty() && lips[2][0].frame == 640 && lips[2][0].length == 19 && lips[2][0].mouth == 1 &&
              lips[2][1].mouth == 2 && lips[2][0].romaji == "ha" && lips[2][1].romaji == "i" && SyllableAt(lips[2], 650) == &lips[2][0] && !SyllableAt(lips[2], 630),
          "song 1320 slot 2 starts \"ha\" (a), \"i\"");
    Check(LipPart(11) == 2 && LipPart(15) == 6 && LipPart(8) == 9 && LipPart(21) == 11 && LipPart(22) == 12,
          "lip parts: Chika 2, You 6, Hanayo 9, Saint Snow 11 and 12");
    FaceTracks snow_faces;
    Check(FaceSlot(11) == 1 && FaceSlot(21) == 10 && FaceSlot(22) == 11 && LoadFaceTimeline(vfs, 1940, snow_faces, &error) &&
              !snow_faces[10].empty() && !snow_faces[11].empty(), "song 1940 faces: Saint Snow in slots 10 and 11");
    LipTracks snow;
    Check(LoadLipSync(vfs, 1940, snow, &error) && snow[11].size() > 50 && snow[12].size() > 50 && snow[1].empty(),
          "song 1940 lip sync: Saint Snow's parts 11 and 12");
    // M22 T2 part 2, the game's mouth mixer: "ha" (a) 640-659, then "i" from 659. A start fades its clip in over 16
    // frames and the default out over 12; an end fades the mouths out over 12; every fade eases out, 1 - (1 - p)^2
    const auto near = [](float a, float b) { return std::abs(a - b) < 1e-4f; };
    const MouthWeights m630 = MouthAt(lips[2], 630), m648 = MouthAt(lips[2], 648), m656 = MouthAt(lips[2], 656),
                       m665 = MouthAt(lips[2], 665);
    Check(near(m630[0], 1) && near(m630[1], 0) && near(m648[1], 0.75f) && near(m648[0], 1.0f / 9) &&
              near(m656[1], 1) && near(m656[0], 0) && near(m665[1], 0.25f) && near(m665[2], 1 - 0.625f * 0.625f) &&
              near(m665[0], 0),
          "mouth mixer at 630 / 648 / 656 / 665");
    // M22 T6 part 4: "su su" (u, u back to back): the second, while the first is at 1, dips to 0 over 6 and comes back
    // over 6 (ease in-out); after a gap the clip still fading out goes back to 1 over 6 from where it is
    const std::vector<Syllable> susu{{0, 20, 4, "su", 2}, {20, 20, 4, "su", 2}};
    Check(near(MouthAt(susu, 19)[4], 1) && near(MouthAt(susu, 23)[4], 0.25f) && near(MouthAt(susu, 26)[4], 0) &&
              near(MouthAt(susu, 29)[4], 0.5f) && near(MouthAt(susu, 32)[4], 1),
          "a repeated mouth dips: 1, 0.25, 0, 0.5, 1 at 19 / 23 / 26 / 29 / 32");
    const std::vector<Syllable> gap{{0, 10, 4, "su", 2}, {14, 10, 4, "su", 2}};
    // 0-10: up to 1 - (6/16)^2 = 0.859; 10-14: out, x (2/3)^2 = 0.382; then back to 1 by 20
    const float at14 = (1 - 0.375f * 0.375f) * (2 / 3.0f) * (2 / 3.0f);
    Check(near(MouthAt(gap, 14)[4], at14) && near(MouthAt(gap, 20)[4], 1), "after a gap: back to 1 over 6 from where it is");
    // a face key at frame 0 is in full from the live's start (lives open on it)
    FacePresets one{{7, {{115, 1}}}};
    const std::vector<FaceKey> start{{0, 100, 7, 12, 1}};
    Check(FaceClipsAt(start, one, -200).size() == 1 && near(FaceClipsAt(start, one, -200)[0].weight, 1) &&
              near(FaceClipsAt(start, one, 5)[0].weight, 1) &&
              FaceClipsAt(start, one, 5)[0].start < -1000 && FaceClipsAt({{30, 100, 7, 12, 1}}, one, 40)[0].start == 30,
          "a key at frame 0 is in full before and at the start, its clips at their end; others start at their key");
    // M22 T8: a fade-in (+0x15) eases in from the clip's weight now; 'e' is in at once, its clips at their end; a key
    // starting while the same clip fades out picks it up from where it is
    const std::vector<FaceKey> fades{{30, 100, 7, 12, 1, 10}};
    Check(near(FaceClipsAt(fades, one, 35)[0].weight, 0.75f) && near(FaceClipsAt(fades, one, 40)[0].weight, 1),
          "a 10-frame fade-in: 0.75 at 5, 1 at 10");
    const std::vector<FaceKey> held{{30, 100, 7, 12, 1, 10, true}};
    Check(near(FaceClipsAt(held, one, 31)[0].weight, 1) && FaceClipsAt(held, one, 31)[0].start < -1000, "'e': at once, at its end");
    // the first ends at 30 - 10.8 = 19.2 and fades over 12; the second starts at 25 (0.4833 of the way: weight
    // (1 - 0.4833)^2) and fades in over 10 from there
    const std::vector<FaceKey> overlap{{0 + 1, 29, 7, 12, 1}, {25, 50, 7, 12, 1, 10}};
    const float from = (1 - 5.8f / 12) * (1 - 5.8f / 12);
    Check(FaceClipsAt(overlap, one, 25).size() == 1 && near(FaceClipsAt(overlap, one, 25)[0].weight, from) &&
              near(FaceClipsAt(overlap, one, 30)[0].weight, from + (1 - from) * 0.75f),
          "one entry per clip: a new key picks up the fading clip");
    // M22 T6 part 3 / T8: the game's generator and the timed blink (first at 300, then clamp(-60 + 240 r) = 60 later)
    Xorshift128 random;
    Check(std::abs(Xorshift128{}.Next() - 0.4425f) < 1e-3f, "xorshift128: first r 0.4425");
    Blinker blink;
    for (int f = 0; f < 299; ++f) blink.Step(1, true, random);
    const bool before = blink.ClipFrame() < 0;
    blink.Step(1, true, random);
    const bool at300 = blink.ClipFrame() == 0;
    for (int f = 0; f < 59; ++f) blink.Step(1, true, random);
    const bool gone = blink.ClipFrame() < 0;
    blink.Step(1, true, random);
    Check(before && at300 && gone && blink.ClipFrame() == 0, "blinks at 300, then 60 later");
    blink.Step(1, false, random);
    Check(blink.ClipFrame() < 0 && blink.timer == 0, "off removes the blink and resets the timer");
}

// M23 T4: the effect player: 10 per 1 + 1 frames = 5 a frame; life 30 frames; a 2 x 2 sheet looping at 60 fps
static void Effects() {
    using namespace sif;
    efx::Effect fx;
    efx::Emitter e;
    e.shape = 3, e.box = {2, 2, 2};
    e.count.value = 10, e.interval.value = 1, e.life.value = 30, e.speed.value = 60;  // 1 metre per frame
    e.columns = 2, e.rows = 2, e.sheet_mode = 2, e.sheet_fps = 60;
    fx.emitters.push_back(e);
    live::EffectPlayer player;
    player.Start(&fx, 1);
    for (int f = 0; f < 10; ++f) player.Step(1, 0.5f, true);
    const size_t at10 = player.Particles().size();
    bool inside = true;
    for (const live::Particle& p : player.Particles()) inside &= std::abs(p.pos[0]) <= 1 && std::abs(p.pos[2]) <= 1;
    Check(at10 == 50 && inside, "effect: 5 a frame for 10 frames, inside the box (" + std::to_string(at10) + ")");
    for (int f = 0; f < 40; ++f) player.Step(1, 0.5f, f < 5);
    Check(player.Particles().empty() && player.Done(), "effect: particles die at 30 frames once emitting stops");
    live::Particle p;
    p.age = 3;
    Check(live::EffectPlayer::Cell(e, p) == 3 && (p.age = 5, live::EffectPlayer::Cell(e, p)) == 1, "effect: sheet loop at 60 fps");
    // M24 T4: the quad is width / height x scale
    e.width.value = 2, e.height.value = 3, e.scale.value = 0.5f;
    Check(live::EffectPlayer::Size(e, p) == std::array<float, 2>{1, 1.5f}, "effect: size is width / height x scale");

    // one particle from a point in the first step, moved by the `frames` - 1 steps after it; returns it
    const auto run = [](const efx::Emitter& em, int frames) {
        efx::Effect one;
        one.emitters.push_back(em);
        live::EffectPlayer player;
        player.Start(&one, 7);
        for (int f = 0; f < frames; ++f) player.Step(1, 0.5f, f == 0);
        return player.Particles().empty() ? live::Particle{} : player.Particles()[0];
    };
    efx::Emitter base;
    base.count.value = 1, base.life.value = 1000;
    // the radial speed: from a box, away from its centre at 60 a second
    efx::Emitter radial = base;
    radial.shape = 3, radial.box = {2, 2, 2}, radial.radial.value = 60;
    const live::Particle pr = run(radial, 1);
    const float pl = std::sqrt(pr.pos[0] * pr.pos[0] + pr.pos[1] * pr.pos[1] + pr.pos[2] * pr.pos[2]);
    Check(std::abs(pr.speed - 60) < 1e-3f && pl > 0 && std::abs(pr.dir[0] - pr.pos[0] / pl) < 0.03f,
          "effect: the radial speed points away from the centre");
    // gravity (mode 0) bends a still particle downward: 60 a second per second, 1 a second after a frame
    efx::Emitter gravity = base;
    gravity.forces.slots = {1}, gravity.forces.gravity_dir = {0, -2, 0}, gravity.forces.gravity.value = 60;
    const live::Particle pg = run(gravity, 2);
    Check(std::abs(pg.speed - 1) < 1e-3f && pg.dir[1] < -0.99f, "effect: gravity bends the velocity");
    // the speed change: x 0.5 a frame
    efx::Emitter decay = base;
    decay.speed.value = 60, decay.forces.slots = {0}, decay.forces.speed[0].value = 0.5f;
    Check(std::abs(run(decay, 3).speed - 15) < 1e-3f, "effect: the speed change halves the speed each frame");
    // wind drifts 1 a frame along x at 60 a second
    efx::Emitter wind = base;
    wind.forces.slots = {2}, wind.forces.wind_dir = {3, 0, 0}, wind.forces.wind = 60;
    Check(std::abs(run(wind, 4).pos[0] - 3) < 1e-3f, "effect: wind drifts");
    // a floor at y = 0 bounces a falling particle back up at half its speed
    efx::Emitter floor = base;
    floor.speed.value = -60, floor.forces.slots = {4}, floor.forces.bounce = 0.5f, floor.forces.friction = 1;
    const live::Particle pf = run(floor, 2);
    Check(pf.dir[1] > 0.99f && std::abs(pf.pos[1] - 0.5f) < 1e-3f, "effect: the plane reflects with its bounce");
    // the node's transform: a point emitter at (0, 450) turned 90 degrees fires along -x
    efx::Emitter node = base;
    node.speed.value = 60, node.node_flags = 3, node.node_position[1].value = 450, node.node_rotation[2].value = 90;
    const live::Particle pn = run(node, 1);
    Check(std::abs(pn.pos[1] - 450) < 1e-3f && pn.dir[0] < -0.99f, "effect: the node's position and turn");
    // the random force stays within its amplitude (strength / 60 x axis)
    efx::Emitter wander = base;
    wander.forces.slots = {7}, wander.forces.wander_period = 10, wander.forces.wander.value = 60;
    wander.forces.wander_axis = {1, 1, 0};
    bool within = true;
    for (int f = 1; f < 60; f += 7) {
        const live::Particle pw = run(wander, f);
        within &= std::abs(pw.pos[0]) <= 1.5f && std::abs(pw.pos[1]) <= 1.5f && pw.pos[2] == 0;
    }
    Check(within, "effect: the random force wanders within its amplitude");
}

// Shoutout's call (M23 T5): only the first `amount` ids of the member's row can play
static void Shoutout(const char* root) {
    using namespace sif;
    Vfs vfs;
    std::vector<uint8_t> file;
    std::vector<blbn::Symbol> symbols;
    Check(vfs.Mount(os::PathFromUtf8(root)) && vfs.Read("common/common.pac/live_common.pac/live_params.bin", file) &&
              blbn::Parse(file, symbols), "shoutout: live_params.bin");
    const blbn::Symbol* t = blbn::Find(symbols, "s_skillVoiceCues");
    Check(t && t->data.size() >= 20 * 30 * 4, "shoutout: s_skillVoiceCues has 20 rows of 30");
    if (!t) return;
    Check(live::ShoutoutCue(t->data, 1, 1, 0.99f) == 10020, "shoutout: Honoka, amount 1 -> her first line 10020");
    Check(live::ShoutoutCue(t->data, 1, 2, 0.5f) == 10035, "shoutout: amount 2, r 0.5 -> her second line 10035");
    Check(live::ShoutoutCue(t->data, 11, 1, 0) / 10000 == 4, "shoutout: Chika's row holds her lines (4xxxx)");
    Check(live::ShoutoutCue(t->data, 1, 0, 0.5f) == 0 && live::ShoutoutCue(t->data, 10, 5, 0.5f) == 0, "shoutout: none without amount or row");
}

// Filter / Sort (M31 T3): any set filter of the mode that matches keeps a song; bit 1 sorts by title
static void SortRules() {
    using namespace sif::live;
    SongInfo nine{1, "Zeta", {}, {}, 0, 0, {1, 2, 3, 4, 5, 6, 7, 8, 9}};
    SongInfo solo{2, "alpha", {}, {}, 0, 5, {1}};
    SongInfo printemps{3, "Mid", {}, {}, 0, 1, {1, 3, 8}};
    SongInfo snow{4, "Snow", {}, {}, 2, 10, {21, 22}};
    Check(sort::Passes(nine, 0, 0) && sort::Passes(nine, sort::kNine, 0) && !sort::Passes(solo, sort::kNine, 0),
          "sort: no filter keeps all; Songs for Nine keeps 9 singers only");
    Check(sort::Passes(solo, sort::kSolo, 0) && sort::Passes(solo, 1u << 10, 0) && !sort::Passes(solo, 1u << 11, 0),
          "sort: Solo Songs, and Honoka's bit (10) keeps her song, Eli's (11) not");
    Check(sort::Passes(printemps, 1u << 4, 0) && !sort::Passes(printemps, 1u << 5, 0) &&
              sort::Passes(printemps, (1u << 5) | (1u << 12), 0),
          "sort: Printemps (bit 4) matches unit 1, lily white (5) not; filters are or-ed (Kotori, bit 12)");
    Check(sort::Passes(snow, 1u << 28, 1) && !sort::Passes(snow, 1u << 19, 1) && sort::Passes(snow, 1u << 19, 0),
          "sort: Sarah's bit 28 in the Aqours mode; µ's mode ignores the Aqours bits");
    std::vector<SongInfo> list{nine, solo, printemps};
    sort::Apply(list, sort::kAlphabetical, 0);
    Check(list.size() == 3 && list[0].id == 2 && list[1].id == 3 && list[2].id == 1, "sort: alphabetical, case folded");
    list = {nine, solo, printemps};
    sort::Apply(list, 1u << 10 | sort::kSolo, 0);
    Check(list.size() == 3 && list[0].id == 1, "sort: Honoka's bit keeps her three songs in the default order");
}

int main(int argc, char** argv) {
    Effects();
    SortRules();
    Synthetic();
    Groups();
    Skills();
    if (argc > 1) Real(argv[1]), Shoutout(argv[1]);
    std::printf("%s\n", failures ? "live_test FAILED" : "live_test ok");
    return failures ? 1 : 0;
}
