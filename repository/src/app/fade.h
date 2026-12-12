#pragma once
// Screen changes: a screen fades in from black when it opens; when it is left it plays its parts' "out" clips and
// fades to black. shortcut: the game's own screen-change sequence (loading layouts uil0002/uil0003 in 00_common) is
// not traced and 0.3 s is a guess; replace once the eboot's screen manager is read.

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "app/input.h"
#include "engine/core/log.h"
#include "engine/render/renderer.h"
#include "engine/ui/ui_screen.h"
#include "engine/ui/ui_text.h"
#include "game/member/member.h"
#include "game/profile/profile.h"
#include "game/save/save.h"
#include "game/text/messages.h"
#include "game/tips/tips.h"

namespace sif {

// The autosave icon (M31 T4; 00_common uip0073_AutoSaveIcon00: FUN_00079FE0 saves, then FUN_00263410 shows it for 60
// frames, again from the start on another save). The game's loader draws it over every screen; the port draws it from
// ScreenFade::Draw, which screens call last each frame, with the loading screen's 00_common (main sets `screen`)
namespace autosave {
inline const UiScreen* screen = nullptr;
inline int seen = 0;          // save::WriteCount() when last noticed
inline uint64_t until = 0;    // shown until this SDL tick (ns)
inline void Draw(Renderer& r) {
    if (!screen) return;
    const uint64_t now = SDL_GetTicksNS();
    if (const int n = save::WriteCount(); n != seen) seen = n, until = now + 1'000'000'000ull;  // 60 frames
    // the part is placed at the canvas origin, as the loader adds it (its node puts it at the top right)
    if (now < until) screen->DrawPart(r, "uip0073_AutoSaveIcon00", 0, 0, 1.0f);
}
}  // namespace autosave

struct ScreenFade {
    static constexpr double kSeconds = 0.3;
    double t = 0;  // seconds since the current fade began
    bool leaving = false;

    void Leave(UiScreen& ui) {
        if (leaving) return;
        leaving = true;
        t = 0;
        ui.Play("*", UiScreen::ClipName(2), false);  // "out"
    }
    void Update(double seconds) { t += seconds; }
    // How much of the screen shows: 0 = black, 1 = fully visible
    float Alpha() const {
        const float k = float(std::min(1.0, t / kSeconds));
        return leaving ? 1 - k : k;
    }
    bool Left() const { return leaving && t >= kSeconds; }
    // Black over the whole finished frame (one layer, so overlapping parts do not show through each other); the
    // disc's radius is the window diagonal so it covers every corner
    void Draw(Renderer& r) const {
        const float black[4] = {0, 0, 0, 1 - Alpha()};
        const float w = float(r.Width()), h = float(r.Height());
        if (black[3] > 0) r.DrawCircle(w / 2, h / 2, std::hypot(w, h), 0, black);
        autosave::Draw(r);
    }
};


// The game's "Loading" layout (00_common uil0002_LoadingLayout00: the word in the bottom-right corner on a dark
// screen), shown between a screen's fade-out and the next screen's blocking load.
struct LoadingScreen {
    UiText text;  // must outlive `ui`
    UiScreen ui;
    bool loaded = false;

    void Load(Renderer& r, const Vfs& vfs, const std::string& lang) {
        std::string error;
        if (!text.Load(vfs, lang, &error)) LogWarn("loading screen: text: {}", error);
        loaded = ui.Load(r, vfs, "ui2/00_common", lang, &error, &text);
        if (!loaded) LogWarn("loading screen: {}", error);
    }
    // Presents it twice, so it is on screen while the caller blocks on its load
    void Show(Renderer& r) const {
        for (int i = 0; loaded && i < 2; ++i) {
            if (!r.BeginFrame()) return;
            ui.DrawLayout(r, "uil0002_LoadingLayout00", 1.0f);
            r.EndFrame();
        }
    }
    // The "Tips" screen instead (M31 T4; 00_common uip0075_LoadingTips00, the loader's modes 2 / 5, FUN_00262DB0): a tip
    // drawn by the game's weights for transition `kind` (tips::Pick), as com_tips_pic_mu/aqNN_T and its number, for
    // `group` (0 µ's, 1 Aqours), with `member`'s SD chibi (uil0003_LoadingLayout01's uip0074_Loading_SD01, its
    // sd_character10: sd_loading_<group x 100>_<member>, FUN_00289040's default set). The port's load blocks after the
    // hold, so the order is turned round: "○ Skip" (uil0004_LoadingSkipLayout00) while it holds, then "Loading" on the
    // frame left up while the load blocks (the PS4: Loading, then Skip once loaded). shortcut: the kind is the top menu's 0
    // for every screen that shows it (the screens' own codes are not mapped); the "first time" tip 3 rule
    // (FUN_00262DB0, a record's +4) and the add-on tip are left out
    void ShowTips(Renderer& r, const Vfs& vfs, const std::string& lang, int kind, int group, int member) {
        if (loaded && !tips_tried) {
            tips_tried = true;
            std::string error;
            if (!tips::Load(vfs, tips_table, &error)) LogWarn("loading screen: tips: {}", error);
            const int language = lang == "en" ? 1 : lang == "cn" ? 2 : lang == "tw" ? 3 : 0;
            if (!messages.Load(vfs, language, &error)) LogWarn("loading screen: messages: {}", error);
        }
        const int tip = loaded && !tips_table.rows.empty() ? tips::Pick(tips_table, kind, recency, random) : -1;
        const std::string pack = tip < 0 ? "" : tips::Pack(tip, group, lang == "jp" ? "" : lang);
        const std::string part = "uip0075_LoadingTips00";
        if (tip < 0 || !ui.SetMaterialTexture(part, "info_img00_M", pack + "/" + tips::Picture(tip, group))) {
            Show(r);
            return;
        }
        ui.SetMaterialTexture(part, "tips_number00_M", pack + "/" + tips::Number(tip));
        ui.SetText(part, 0, messages.Get(tips::Message(tip)));  // the tip's line under its picture
        if (const TextStyle* st = ui.BoxStyle(part, 0)) {  // centred, as the PS4 (s15_play); the style says left
            TextStyle centred = *st;
            centred.halign = 1;
            ui.SetInstanceTextStyle(part, 0, centred);
        }
        const std::string sd = "uil0003_LoadingLayout01/uip0074_Loading_SD01";
        char chibi[96];
        std::snprintf(chibi, sizeof(chibi), "ui/ui_sd_character_loading.pac/texture.pac/sd_loading_%03d_%02d",
                      member::Group(member) * 100, member % 10);
        for (int k = 0; k < 10; ++k) ui.HideNode(sd, "sd_character0" + std::to_string(k), true);  // one member here
        if (!ui.SetMaterialTexture(sd, "sd_character10_M", chibi)) LogWarn("loading screen: no chibi {}", chibi);
        const auto draw = [&](bool skip) {
            ui.DrawPart(r, part, 0, 0, 1.0f);  // placed at the canvas origin, as the loader adds it
            ui.HideInstance("uil0003_LoadingLayout01/uip0070_Loading00", skip);
            ui.DrawLayout(r, "uil0003_LoadingLayout01", 1.0f);
            if (skip) ui.DrawLayout(r, "uil0004_LoadingSkipLayout00", 1.0f);
        };
        LogInfo("loading screen: tip {} ({})", tip, pack);
        // the game holds it at least 30 frames (FUN_00263750 state 5: +0x270 up to +0x274 = 30) and ○ ends that early
        // (Enter / Esc here); it then stays on screen while the caller's load blocks
        const uint64_t start = SDL_GetTicksNS();
        for (bool done = false; !done && SDL_GetTicksNS() - start < 500'000'000ull;) {
            SDL_Event e;
            while (PollEvent(e)) {
                if (e.type == SDL_EVENT_QUIT) SDL_PushEvent(&e), done = true;  // for the next screen to see
                if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat &&
                    (e.key.scancode == SDL_SCANCODE_RETURN || e.key.scancode == SDL_SCANCODE_SPACE ||
                     e.key.scancode == SDL_SCANCODE_ESCAPE)) {
                    done = true;
                }
                if (done) break;
            }
            if (!r.BeginFrame()) {
                SDL_Delay(5);
                continue;
            }
            draw(true);
            r.EndFrame();
        }
        if (r.BeginFrame()) {  // up while the caller's load blocks
            draw(false);
            r.EndFrame();
        }
    }
    void Release(Renderer& r) { ui.Release(r); }

    tips::Table tips_table;
    Messages messages;
    tips::Recency recency;
    profile::XorShift128 random;
    bool tips_tried = false;
};

}
