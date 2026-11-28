#pragma once
// A playable SIF chart: the `ch1` Scor file of a song (spec: docs/formats/scd.md). Times are in milliseconds of
// *audio* time: chart time + header 0x14 (the lead-in; verified against audio onsets of songs 0010, 0020, 0050).

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace sif::live {

constexpr int kLanes = 9;
// lanes 0..8 left to right: L2 L1 Left Down Right/Square Cross Circle R1 R2. Note numbers run the other way: 63 is L2
// and 55 is R2, lane = 63 - note (M21 W4: a fresh save in shadPS4 put 0340 Easy's first notes 57, 61 on Circle, Left;
// M4's "55 is the leftmost" came from a misread picture)
constexpr int kFirstNoteNumber = 55;
// Home-version charts (variants 10-13, "Play Live Show") use six of those lanes, L1 Left Down Cross Circle R1 (note
// numbers 56 57 58 60 61 62; BEGINNER and STANDARD only 56 58 60 62), the game's 6-lane Button Controls default. They
// keep the arcade lane numbers, so keys and pad buttons need no remapping (analysis/202611141918-home-charts/)
constexpr std::array<int, 6> kHomeLanes = {1, 2, 3, 5, 6, 7};
constexpr bool IsHomeVariant(int variant) { return variant >= 10; }

struct Note {
    int lane = 0;
    double time_ms = 0;     // audio time of the press
    double end_ms = -1;     // audio time of the release for holds, < 0 for taps
    int group = -1;         // simultaneous group of the press; -1 for a note alone (see GroupNotes)
    int end_group = -1;     // simultaneous group of a hold's release; -1 if the tail ends alone or for taps
    int channel = 1;        // chart file _chN: 1 the main notes, 2-4 the extra notes of the three phases
    bool icon = false;      // carries the Finale Rhythm Icon (one of the nine LOVELIVE! letters)
    int skill = -1;         // a skill note: hitting it fires the skill card of this slot (0-2); see MarkSkillNotes
    double beat_ms = 0;     // a hold's length in beat time: its chart ticks at the chart's first tempo (tick count)
    bool IsHold() const { return end_ms >= 0; }
};

struct Chart {
    std::vector<Note> notes;  // sorted by time
    double lead_in_ms = 0;    // header 0x14
    double first_bpm = 0;
    // events outside lanes 55..63: note number 0, only in home charts; the game does not count them (0340 HYPER: 389
    // events - 2 + 27 extra notes = the result's 414), so they are cues of another kind, not notes
    int skipped = 0;
    bool home = false;        // a home-version chart: its notes use only kHomeLanes (6-lane field)
    // from channel 5 (ParseTimeline): the start of phases 1-3 and of the finale section; < 0 when absent
    std::array<double, 3> phase_ms{-1, -1, -1};
    double finale_ms = -1;
};

bool ParseChart(std::span<const uint8_t> scor, Chart& out, std::string* error = nullptr);

// Sets Note::group and Note::end_group. Presses and hold releases (tails) within 1 ms of the previous one form a
// group, numbered 0, 1, 2 ... in time order, so brackets coloured by number % 2 alternate: a hold pair's heads and
// tails get opposite colours (user feedback, image 4; analysis 202611082306, rule A). A tail that ends with another
// note's press shares that press's group, and both wear the same brackets (the user's PS4 still, analysis
// 202611072212-gameplay-feedback/202611151457; in the game's charts such a press is never on the tail's own lane).
// ParseChart calls it; call it again after adding notes.
void GroupNotes(Chart& chart);

// Channel 5, the timeline: notes 60-68 start phases 1-3 (60/63/66, 61/64/67, 62/65/68), note 69 the finale. Sets
// chart.phase_ms and chart.finale_ms; the notes are left alone.
bool ParseTimeline(std::span<const uint8_t> scor, Chart& chart, std::string* error = nullptr);
// After channels 2-4 are appended (Note::channel set): sorts the notes by time, marks the icons as
// MarkSkillNotes(chart, {}) does, and regroups.
void MarkIcons(Chart& chart);
// The eboot's chart setup (0xA1DF0; M19 V4) for the played member offline (player record +0xd4 = 0, index 0):
// - phases 1-3 take their icons from channels 2, 4, 3 (0xCA580 with the tables at 0x5E9F44/0x5E9F50);
// - in a phase whose slot k has a set card, the phase's first icon-channel note is the player's (0x99280: its
//   position in the section's note list) and becomes the skill note (Note::skill = k, also an icon);
// - every other icon-channel note draws from the Rhythm Icon bag (0xA0D80): 9 minus the set cards, all real icons
//   with one human player; notes past the bag get no icon.
void MarkSkillNotes(Chart& chart, const std::array<bool, 3>& slots);

// Chart names carry the song's short title ("score_0010_04_bokurara_ch1.scd"), so callers list
// live/<id>/<id>.pac/score.pac and pick the entry that starts with this prefix and ends with "_ch1.scd".
std::string ChartPrefix(int song_id, int variant);

}
