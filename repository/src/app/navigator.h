#pragma once
// The 3D member of the menus (M13 N4): the top menu's navigator, later the costume screen's member. Her model in her
// costume, the game's idle loop (stand, a wait of 2-5 s, a weighted idle clip; N1 §3) and a talk motion with a voice
// line. analysis/202611172106-navigator-and-try-on/.

#include <memory>
#include <string>
#include <vector>

#include "engine/formats/bmar.h"
#include "engine/render/scene_model.h"
#include "game/member/member.h"
#include "game/profile/profile.h"
#include "game/talk/talk.h"

namespace sif {

class AudioOutput;
class Renderer;
class Vfs;
namespace cri {
class CueSheet;
}

class Navigator {
public:
    // `costume`: dNNN (-1 = the group's default), `special`: its _v1 colours.
    bool Load(Renderer& renderer, const Vfs& vfs, int member, int costume, bool special, std::string* error = nullptr);
    // Advance by `seconds` (motions run at 60 frames per second, as the game's).
    void Update(double seconds);
    // A talk: its motion (talk::Motion; -1 = one of talk1-4 at random) once, then back to standing, and the voice's
    // mouth keys (talk::MouthKeys) from now (M18 U6).
    void Talk(int motion = -1, std::vector<talk::MouthKey> mouth = {});
    // A voice line's mouth keys from now, the motion unchanged (Prepare's lines, Speak).
    void Mouth(std::vector<talk::MouthKey> mouth);
    // Play motion `number` once (e.g. 518 dresschk, 519 dressfix), then back to standing.
    void Play(int number);
    bool idles = true;  // the idle loop (off on Create/Change Costumes)
    int stand = member::kStandMotion;  // the looping stand (Create/Change Costumes: 521 stand0, 0xEC98C)
    // Holds facial clip `number` (1 "a" .. 252 brows; -1 none) at its last frame over the body motion: its blend
    // shapes at their full weight (M18 U4). `TestFace` (the --face option) gives every navigator that face.
    void Face(int number);
    static void TestFace(int number);
    // `view_proj`: the camera; she is drawn at the origin, facing -Y (Z-up), as in lives.
    void Draw(Renderer& renderer, const Mat4& view_proj);
    void Release(Renderer& renderer);
    int Member() const { return member_; }
    int Motion() const { return playing_ ? playing_->number : 0; }  // the motion playing (0 none)
    // The top menu's camera: she stands in the right half, head to thighs (fitted to the N2 shots).
    static Mat4 MenuCamera(float aspect);
    // Create/Change Costumes: her whole figure on the left (fitted to the N2 shots cs2.png-cs6.png).
    static Mat4 CostumeCamera(float aspect);
    // Prepare for the Live Show: her whole figure in the middle, head to shoes (fitted to work/m14/shad/p2.png).
    static Mat4 PrepareCamera(float aspect);
    // The results and View Live Show's End the Live Show: her figure on the right, head to knees (M31 T2).
    static Mat4 ResultCamera(float aspect);

private:
    struct Clip {
        int number = 0;
        std::vector<uint8_t> file;
        bmar::Motion motion;
        std::vector<talk::FaceKey> faces;  // its timeline's face presets (tag 0x09)
    };
    const Clip* Get(int number);
    void Start(int number);

    const Vfs* vfs_ = nullptr;
    int member_ = 0;
    SceneModel model_;
    bool loaded_ = false;
    std::vector<std::unique_ptr<Clip>> clips_;  // loaded on first use
    member::IdleTable idle_;
    profile::XorShift128 random_;  // the eboot's generator and seed (its own instance, as the game's idle code)
    const Clip* Facial(int number);
    const Clip* playing_ = nullptr;
    const Clip* face_ = nullptr;
    const Clip* default_ = nullptr;  // facial 0: the closed neutral mouth, held under everything (M18 U5)
    const Clip* blink_ = nullptr;    // facial 100 while a blink plays
    int preset_ = 0;                 // the playing motion's face preset now (s_facial_preset_datas; 0 none)
    int from_preset_ = 0;            // the one it blends from (M31 T4)
    float preset_blend_ = 1;         // 0..1 of the blend into preset_
    float frame_ = 0;
    float blink_frame_ = 0;
    float blink_wait_ = 0;  // frames to the next blink
    std::vector<talk::MouthKey> mouth_;
    float mouth_frame_ = 0;  // frames since the voice started
    float wait_ = 0;  // frames left standing before the next idle
};

// Talk `id` (talk/talk.pac): the navigator's voice line, her talk motion and the line's mouth keys (the top menu,
// Prepare); logs and returns false when it has no voice.
bool Say(const Vfs& vfs, const cri::CueSheet& voice, AudioOutput& audio, Navigator& nav, int member, int id);
// Voice line `number` of the member (talk::VoiceBase + number, e.g. 798 = vo_ps_001_098 for Honoka) with its mouth keys
// and no motion: the game's FUN_00019280(nav, number) (Prepare, M26 T1). False when the cue is missing.
bool Speak(const Vfs& vfs, const cri::CueSheet& voice, AudioOutput& audio, Navigator& nav, int member, int number);
// The same line on a screen with no 3D member (the result's Items Obtained, M29 T2): the voice alone.
bool SpeakVoice(const Vfs& vfs, const cri::CueSheet& voice, AudioOutput& audio, int member, int number);

}
