#include "app/options_screen.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "app/fade.h"
#include "app/input.h"
#include "app/menu_sound.h"
#include "app/popup.h"
#include "app/route.h"
#include "engine/audio/audio_output.h"
#include "engine/core/log.h"
#include "engine/render/renderer.h"
#include "engine/ui/ui_screen.h"
#include "game/text/messages.h"

namespace sif {
namespace {

// Options (M28 T1): the button page (0x121270) and the control page (0x1248F0: Left / Right se004) with the keys
// they use; Game Settings (0x11DFA0) changes a value with se004; the sound page (0x127310) keeps Left / Right
// silent and plays the volume sample se021 from the code. Enter and Back are 0 in these tables (the code's se002
// / se003 kept).
constexpr menu_sound::Table kButtonPageKeys{.up_down = menu_sound::kCursor, .left_right = menu_sound::kCursor,
                                            .enter = menu_sound::kDecide, .back = menu_sound::kBack,
                                            .triangle = menu_sound::kButton};
constexpr menu_sound::Table kControlKeys{.up_down = menu_sound::kCursor, .left_right = menu_sound::kButton,
                                         .enter = menu_sound::kDecide, .back = menu_sound::kBack};
constexpr menu_sound::Table kGameKeys{.up_down = menu_sound::kCursor, .left_right = menu_sound::kButton,
                                      .enter = menu_sound::kDecide, .back = menu_sound::kBack};
constexpr menu_sound::Table kSoundKeys{.up_down = menu_sound::kCursor, .enter = menu_sound::kDecide,
                                       .back = menu_sound::kBack};

// A row: a label plate and a value, both by placed-part path. Sound rows are one part (uip0021_sound_param00:
// boxes 0/1 label, 2/3 value, a volume gauge); game rows are a plate (uip0002_opt_setplate00: boxes 0/1) and a value
// box (uip0040_gameOpt_box00: boxes 0/1). Every text appears in two boxes (Hypothesis: normal and highlighted
// styles), so both are set.
struct Row {
    std::string plate, box;  // box empty: the value is in the plate (sound rows)
    std::string label;
};

void SetText(UiScreen& ui, const std::string& part, int first_box, const std::string& text) {
    ui.SetInstanceText(part, first_box, text);
    ui.SetInstanceText(part, first_box + 1, text);
}

void Focus(UiScreen& ui, const Row& row, bool on) {
    for (const char* node : {"select_plate_on", "select_eff00_on", "menu_borderline00_on", "volume_gauge_icon00_on",
                             "volume_gauge_icon01_on"}) {
        ui.HideNode(row.plate, node, !on);
    }
    for (const char* node : {"menu_borderline00_off", "volume_gauge_icon00_off", "volume_gauge_icon01_off"}) {
        ui.HideNode(row.plate, node, on);
    }
    if (row.box.empty()) return;
    for (const char* node : {"opt_box00_on", "arrow00_left_on", "arrow00_right_on"}) ui.HideNode(row.box, node, !on);
    for (const char* node : {"opt_box00_off", "arrow00_left_off", "arrow00_right_off"}) ui.HideNode(row.box, node, on);
}

// An on/off part (uip0003_opt_onoff_button00, FUN_001299E0): button00 is On, button01 Off; the chosen one's glow shows
// while its row has the focus
void ShowOnOff(UiScreen& ui, const std::string& part, bool on, bool focused) {
    for (int b = 0; b < 2; ++b) {
        const bool chosen = (b == 0) == on;
        char node[24];
        std::snprintf(node, sizeof(node), "button%02d_on", b);
        ui.HideNode(part, node, !chosen);
        std::snprintf(node, sizeof(node), "button%02d_off", b);
        ui.HideNode(part, node, chosen);
        std::snprintf(node, sizeof(node), "button%02d_ef", b);
        ui.HideNode(part, node, !(chosen && focused));
    }
}

// The Button Controls ring (uil0011_keyConfigLayout00 > uil0012_keySetting00): its "button_9" group has 10 button plates
// (uip0031_controllButton00_00-09) and 9 lane rings (uip0032_controllRing00_00-08); "button_6" (_10-_15) is the 6-lane
// form. The plate's icon is a 1/4 x 1/4 cell of opt_ope_ingame_button00 in PadButton order.
// `home`: the 6-lane form for one home config (plates and rings _10-_15, M10 K4), else the 9-lane AC form.
bool RunButtons(SDL_Window* window, Renderer& renderer, UiScreen& ui, AppSettings& settings, long max_frames,
                bool home = false, HomeConfig config = HomeConfig::Easy) {
    route::SetScreen("controls");
    const std::string root = "uil0011_keyConfigLayout00", ring = root + "/uil0012_keySetting00/";
    const auto slot_path = [&](int i) {
        char s[64];
        std::snprintf(s, sizeof(s), "uip0031_controllButton00_%02d", i);
        return ring + s;
    };
    const auto ring_path = [&](int i) {
        char s[64];
        std::snprintf(s, sizeof(s), "uip0032_controllRing00_%02d", i);
        return ring + s;
    };
    ui.SetMaterialUv(root + "/uil0001_option_set00/uip0001_opt_title_text00", "M_opt_title_text00", 0, 0.375f);
    // the game's 6-lane form is headed "Live Show Player Controller Settings" (work/m7/kc_other.png)
    SetText(ui, root + "/uip0020_menutitle_plate00", 0, home ? "Live Show Player Controller Settings" : "Live Show (AC)");
    // shortcut: Reset and OK are keys (T, Enter), not focusable buttons
    for (const char* b : {"common_uip0005_SelectButton00_00", "common_uip0005_SelectButton00_01"}) {
        ui.HideInstance(root + "/" + b, true);
    }
    for (int i = 0; i < 16; ++i) {  // the other form's plates and rings
        const bool mine = home ? i >= 10 : i < 10;
        ui.HideInstance(slot_path(i), !mine);
        if (i != 9) ui.HideInstance(ring_path(i), !mine);
    }
    PadSlots slots = DefaultPadSlots();
    PadSlotsFromText(settings.controls.pad_lanes, slots);
    std::string& home_text = config == HomeConfig::Easy ? settings.controls.pad_lanes_home_easy : settings.controls.pad_lanes_home_hard;
    HomeSlots home_slots = DefaultHomeSlots();
    HomeSlotsFromText(home_text, home_slots);
    const int count = home ? kHomeSlots : kPadSlots;
    const auto button = [&](int i) -> PadButton& { return home ? home_slots[size_t(i)] : slots[size_t(i)]; };
    int focus = 0;
    const auto show = [&] {
        for (int i = 0; i < count; ++i) {
            const std::string p = slot_path(home ? 10 + i : i);
            const int b = int(button(i));
            ui.SetMaterialUv(p, "cont_button00_M", 0.25f * float(b % 4), 0.25f * float(b / 4));
            ui.HideNode(p, "button_plate00_select", i != focus);
            ui.HideNode(p, "button_plate00_select_eff", i != focus);
            ui.HideNode(p, "button_plate00_on", true);
            ui.HideNode(p, "button_plate00_on_eff", true);
            ui.HideNode(p, "button_plate00_off", i == focus);
        }
        for (int l = 0; l < (home ? kHomeSlots : 9); ++l) {  // the focused slot's ring turns blue
            const bool lit = home ? l == focus : l == kLaneOfSlot[size_t(focus)];
            ui.HideNode(ring_path(home ? 10 + l : l), "judge_ring00_blue", !lit);
            ui.HideNode(ring_path(home ? 10 + l : l), "judge_ring00_eff", true);
        }
    };
    show();
    SDL_SetWindowTitle(window, "SIF port - options: button controls");
    bool open = true;
    ScreenFade fade;
    uint64_t last = SDL_GetTicksNS();
    menu_sound::Scope keys(kButtonPageKeys);
    for (long frame = 0; open && !fade.Left() && (max_frames < 0 || frame < max_frames); ++frame) {
        SDL_Event e;
        while (PollEvent(e)) {
            if (e.type == SDL_EVENT_QUIT) open = false;
            if (e.type != SDL_EVENT_KEY_DOWN || fade.leaving) continue;
            const int n = int(PadButton::Count);
            PadButton& b = button(focus);
            switch (e.key.scancode) {
                case SDL_SCANCODE_LEFT: focus = (focus + count - 1) % count; break;
                case SDL_SCANCODE_RIGHT: focus = (focus + 1) % count; break;
                case SDL_SCANCODE_UP: b = PadButton((int(b) + n - 1) % n); break;
                case SDL_SCANCODE_DOWN: b = PadButton((int(b) + 1) % n); break;
                case SDL_SCANCODE_T:
                    if (home) home_slots = DefaultHomeSlots();
                    else slots = DefaultPadSlots();
                    break;
                case SDL_SCANCODE_RETURN:
                case SDL_SCANCODE_SPACE:
                case SDL_SCANCODE_ESCAPE:
                case SDL_SCANCODE_BACKSPACE:
                    if (!e.key.repeat) fade.Leave(ui);
                    break;
                default: break;
            }
            show();
        }
        const uint64_t now = SDL_GetTicksNS();
        ui.Update(double(now - last) / 1e9);
        fade.Update(double(now - last) / 1e9);
        last = now;
        if (!renderer.BeginFrame()) {
            SDL_Delay(5);
            continue;
        }
        ui.DrawLayout(renderer, root, 1.0f);
        fade.Draw(renderer);
        renderer.EndFrame();
    }
    // shortcut: a button in two slots is kept (it plays the first slot's lane), as the game's own rule is not traced
    if (home) {
        home_text = home_slots == DefaultHomeSlots() ? std::string() : HomeSlotsToText(home_slots);
        SetHomeSlots(config, home_slots);
        LogInfo("options: pad lanes {} {}", config == HomeConfig::Easy ? "BEGINNER, STANDARD" : "HYPER, ADVENTURE",
                HomeSlotsToText(home_slots));
    } else {
        settings.controls.pad_lanes = slots == DefaultPadSlots() ? std::string() : PadSlotsToText(slots);
        SetPadSlots(slots);
        LogInfo("options: pad lanes {}", PadSlotsToText(slots));
    }
    return open;
}

// Control Settings (uil0010_controllerOpt_layout00, the game's screen in work/shadps4-run/kc-15.png): "Live Show
// Player Controller Settings" with three rows, each a label plate and a Modify button (uil0046_gameOpt_iinePlate00_00
// -02: uip0002_opt_setplate00, uip0004_opt_setplate01): "BEGINNER, STANDARD" and "HYPER, ADVENTURE" under Play Live
// Show, "EASY, NORMAL, HARD, EXTREME, CHALLENGE" under Play Live Show (AC) (messages 724-726). Up/Down pick a row,
// Enter opens its Button Controls, Esc leaves. Below them the Vibration row (uil0049_gameOpt_onoff_button00, message
// 727; M26 T3: one switch, S+0x558B4): Left/Right or Enter switch it, and switching it on vibrates once (kind 0).
// shortcut: the OK button is hidden (Esc is OK)
bool RunControlSettings(SDL_Window* window, Renderer& renderer, UiScreen& ui, const Messages& messages, AppSettings& settings,
                        long max_frames) {
    const std::string root = "uil0010_controllerOpt_layout00";
    const auto message = [&](int id, const char* fallback) {
        const std::string& m = messages.Get(id);
        return m.empty() ? std::string(fallback) : m;
    };
    static constexpr const char* kRowNames[3] = {"BEGINNER, STANDARD", "HYPER, ADVENTURE",
                                                 "EASY, NORMAL, HARD, EXTREME, CHALLENGE"};
    const auto row = [&](int r) {
        char s[96];
        std::snprintf(s, sizeof(s), "%s/uil0046_gameOpt_iinePlate00_%02d/", root.c_str(), r);
        return std::string(s);
    };
    int focus = 0;
    bool open = true;
    while (open) {
        route::SetScreen("controlset");
        ui.SetMaterialUv(root + "/uil0001_option_set00/uip0001_opt_title_text00", "M_opt_title_text00", 0, 0.25f);
        SetText(ui, root + "/uip0020_menutitle_plate00_00", 0, "Live Show Player Controller Settings");
        SetText(ui, root + "/uip0030_controllerItem00", 0, "Play Live Show");
        ui.SetInstanceText(root + "/uip0030_controllerItem00", 1, "Play Live Show (AC)");
        for (const char* hidden : {"uip0020_menutitle_plate00_01", "common_uip0005_SelectButton00"}) {
            ui.HideInstance(root + "/" + hidden, true);
        }
        for (int r = 0; r < 3; ++r) SetText(ui, row(r) + "uip0002_opt_setplate00", 0, message(724 + r, kRowNames[r]));
        const std::string vibration = root + "/uil0049_gameOpt_onoff_button00/";
        SetText(ui, vibration + "uip0002_opt_setplate00", 0, message(727, "Vibration"));
        const auto show = [&] {
            const std::string plate = vibration + "uip0002_opt_setplate00";
            ui.HideNode(plate, "select_plate_on", focus != 3);
            ui.HideNode(plate, "menu_borderline00_on", focus != 3);
            ui.HideNode(plate, "menu_borderline00_off", focus == 3);
            ShowOnOff(ui, vibration + "uip0003_opt_onoff_button00", settings.play.vibration, focus == 3);
            for (int r = 0; r < 3; ++r) {
                const std::string plate = row(r) + "uip0002_opt_setplate00", button = row(r) + "uip0004_opt_setplate01";
                ui.SetInstanceText(button, 0, "Modify");
                ui.HideNode(plate, "select_plate_on", r != focus);
                ui.HideNode(plate, "menu_borderline00_on", r != focus);
                ui.HideNode(plate, "menu_borderline00_off", r == focus);
                ui.HideNode(button, "opt_setplate01_on", r != focus);
                ui.HideNode(button, "opt_setplate01_ef", r != focus);
                ui.HideNode(button, "opt_setplate01_off", r == focus);
            }
        };
        show();
        SDL_SetWindowTitle(window, "SIF port - options: control settings");
        ScreenFade fade;
        int chosen = -1;
        uint64_t last = SDL_GetTicksNS();
        menu_sound::Scope keys(kControlKeys);
        for (long frame = 0; open && !fade.Left() && (max_frames < 0 || frame < max_frames); ++frame) {
            SDL_Event e;
            while (PollEvent(e)) {
                if (e.type == SDL_EVENT_QUIT) open = false;
                if (e.type != SDL_EVENT_KEY_DOWN || e.key.repeat || fade.leaving) continue;
                const bool toggle = focus == 3 && (e.key.scancode == SDL_SCANCODE_LEFT || e.key.scancode == SDL_SCANCODE_RIGHT ||
                                                   e.key.scancode == SDL_SCANCODE_RETURN || e.key.scancode == SDL_SCANCODE_SPACE);
                if (toggle) {
                    settings.play.vibration = !settings.play.vibration;
                    LogInfo("options: vibration {}", settings.play.vibration ? "on" : "off");
                    if (settings.play.vibration) Rumble(0.1f, 0.8f, 5);  // the game's test: kind 0
                    show();
                    continue;
                }
                switch (e.key.scancode) {
                    case SDL_SCANCODE_UP: focus = (focus + 3) % 4; break;
                    case SDL_SCANCODE_DOWN: focus = (focus + 1) % 4; break;
                    case SDL_SCANCODE_RETURN:
                    case SDL_SCANCODE_SPACE: chosen = focus, fade.Leave(ui); break;
                    case SDL_SCANCODE_ESCAPE:
                    case SDL_SCANCODE_BACKSPACE: fade.Leave(ui); break;
                    default: break;
                }
                show();
            }
            const uint64_t now = SDL_GetTicksNS();
            ui.Update(double(now - last) / 1e9);
            fade.Update(double(now - last) / 1e9);
            last = now;
            if (!renderer.BeginFrame()) {
                SDL_Delay(5);
                continue;
            }
            ui.DrawLayout(renderer, root, 1.0f);
            fade.Draw(renderer);
            renderer.EndFrame();
        }
        if (!open || chosen < 0) break;
        LogInfo("options: control settings row {}", kRowNames[chosen]);
        ui.Play("*", UiScreen::ClipName(1), false);  // the next screen's "in" (the fade played "out")
        open = chosen == 2 ? RunButtons(window, renderer, ui, settings, max_frames)
                           : RunButtons(window, renderer, ui, settings, max_frames, true,
                                        chosen == 0 ? HomeConfig::Easy : HomeConfig::Hard);
        ui.Play("*", UiScreen::ClipName(1), false);
    }
    return open;
}

}

// shortcut: the labels are the port's own English words where message.pac has none, and only the settings the port has
// are shown; the other rows (more sound channels, Audio Output from Controller, Like Display) and the two buttons are
// hidden
bool RunOptions(SDL_Window* window, Renderer& renderer, const Vfs& vfs, const std::string& lang, AudioOutput& audio,
                AppSettings& settings, OptionsPage page, long max_frames, const std::function<void()>& behind) {
    const bool popup = page == OptionsPage::kPrepare;
    route::SetScreen(popup ? "prepare_settings" : "options");
    UiText text;
    std::string error;
    if (!text.Load(vfs, lang, &error)) LogWarn("options: text: {}", error);
    // the Rhythm Icon Speed row in the game's words: message 711 and 728-732 (Slow .. Fast)
    Messages messages;
    const int language = lang == "en" ? 1 : lang == "cn" ? 2 : lang == "tw" ? 3 : 0;
    if (!messages.Load(vfs, language, &error)) LogWarn("options: messages: {}", error);
    const auto message = [&](int id, const char* fallback) {
        const std::string& m = messages.Get(id);
        return m.empty() ? std::string(fallback) : m;
    };
    const std::string speed_label = message(711, "Rhythm Icon Speed");
    static constexpr const char* kSpeedNames[5] = {"Slow", "A Bit Slow", "Normal", "A Bit Fast", "Fast"};
    static constexpr const char* kBrightNames[4] = {"Dark", "Medium Dark", "Medium Bright", "Bright"};
    UiScreen ui;
    if (!ui.Load(renderer, vfs, "ui2/60_option", lang, &error, &text)) {
        LogError("options: {}", error);
        return true;
    }
    if (page == OptionsPage::kButtons) {
        const bool open = RunControlSettings(window, renderer, ui, messages, settings, max_frames);
        ui.Release(renderer);
        return open;
    }
    const bool sound = page == OptionsPage::kSound;
    const std::string root = sound ? "uil0020_soundOpt_layout00" : popup ? "uil0060_Pop_LsOpt_layout00" : "uil0040_gameOpt_layout00";
    // the title atlas (opt_titile_test00): rows of 1/8, Sound, Game Settings, Control Settings, Button Controls; the
    // pop-up has the title part itself (FUN_0012CAA0 sets row 1 too)
    ui.SetMaterialUv(root + (popup ? "" : "/uil0001_option_set00") + "/uip0001_opt_title_text00", "M_opt_title_text00", 0,
                     sound ? 0 : 0.125f);
    for (const char* other : {"common_uip0005_SelectButton00_00", "common_uip0005_SelectButton00_01", "uip0020_menutitle_plate00_01"}) {
        ui.HideInstance(root + "/" + other, true);
    }
    SetText(ui, root + "/uip0020_menutitle_plate00_00", 0, sound ? "Sound" : "Live");
    std::vector<Row> rows;
    if (sound) {
        for (int k = 1; k < 6; ++k) ui.HideInstance(root + "/uip0021_sound_param00_0" + std::to_string(k), true);
        rows.push_back({root + "/uip0021_sound_param00_00", "", "Volume"});
    } else {
        // M26 T3: Rhythm Icon Speed, Timing, Live Show Background Brightness (733-736) and Rhythm Icon Button Display
        // (on/off). shortcut: Audio Output from Controller (715) plays sounds on the DualShock's speaker, which SDL does
        // not reach, so it is hidden with the Options page's Like Display boxes and language
        // M27 T4: Like Display Settings (716) shows the Likes other players send over the network (FUN_00267E50), so
        // it has nothing to show offline. shortcut: hidden, with its pop-up (uil0048_gameOpt_Pop00); build it if a
        // user wants the setting kept
        for (const char* other : {"uil0045_gameOpt_voicePlate00", "uil0046_gameOpt_iinePlate00"}) {
            ui.HideInstance(root + "/" + other, true);
        }
        for (const char* plate : {"uil0041_gameOpt_speedPlate00", "uil0042_gameOpt_timingPlate00", "uil0043_gameOpt_brightnessPlate00"}) {
            const std::string p = root + "/" + plate;
            rows.push_back({p + "/uip0002_opt_setplate00", p + "/uip0040_gameOpt_box00", ""});
        }
        const std::string marks = root + "/uil0044_gameOpt_judgeringPlate00";
        rows.push_back({marks + "/uip0002_opt_setplate00", marks + "/uip0003_opt_onoff_button00", ""});
        rows[0].label = speed_label;
        rows[1].label = "Timing offset";
        rows[2].label = message(713, "Live Show Background Brightness");
        rows[3].label = message(714, "Rhythm Icon Button Display");
        if (!popup) {  // M27 T4: Change Language (717; 738-741), on Options only (the pop-up layout has no such plate)
            const std::string p = root + "/uil0047_gameOpt_languagePlate00";
            rows.push_back({p + "/uip0002_opt_setplate00", p + "/uip0040_gameOpt_box00", message(717, "Change Language")});
        }
        // the brightness picture: µ's (shortcut: the game shows the current group's and darkens it with the setting)
        ui.HideNode(root + "/uil0043_gameOpt_brightnessPlate00/uip0042_gameOpt_brightness00", "brightness_pic_aq", true);
    }
    for (const Row& r : rows) SetText(ui, r.plate, 0, r.label);
    // the volume knob: clip a012 of the sound row, posed at the volume in percent (Hypothesis: 0-100 frames span it)
    if (sound) ui.Play(rows[0].plate, "a012", false, 1);

    // the language row's choice, in the game's order (S+0x558BE, message files): Japanese, English, Simplified and
    // Traditional Chinese
    static constexpr const char* kLanguageCodes[4] = {"jp", "en", "cn", "tw"};
    static constexpr const char* kLanguageNames[4] = {"Japanese", "English", "Simplified Chinese", "Traditional Chinese"};
    int language_choice = language;
    Popup confirm;  // a changed language: "Save the settings and return to the title screen." (754, FUN_0011F960)
    if (!popup && !confirm.Load(renderer, vfs, lang)) LogWarn("options: the confirmation pop-up did not load");
    int focus = 0;
    const auto show = [&] {
        for (size_t i = 0; i < rows.size(); ++i) Focus(ui, rows[i], int(i) == focus);
        char value[32];
        if (sound) {
            const int percent = int(std::lround(settings.audio.volume * 100));
            std::snprintf(value, sizeof(value), "%d", percent);
            SetText(ui, rows[0].plate, 2, value);
            ui.SetMaterialClip(rows[0].plate, "M_volume_gauge00_01", settings.audio.volume);  // the gauge's fill
            ui.SetClipTime(rows[0].plate, 1, float(percent));
        } else {
            SetText(ui, rows[0].box, 0, message(728 + settings.play.note_speed, kSpeedNames[settings.play.note_speed]));
            std::snprintf(value, sizeof(value), "%+d ms", settings.timing.audio_offset_ms);
            SetText(ui, rows[1].box, 0, value);
            SetText(ui, rows[2].box, 0, message(733 + settings.play.brightness, kBrightNames[settings.play.brightness]));
            ShowOnOff(ui, rows[3].box, settings.play.button_marks, focus == 3);
            if (rows.size() > 4) SetText(ui, rows[4].box, 0, message(738 + language_choice, kLanguageNames[language_choice]));
            // the preview (FUN_0012E310): notes with their button marks when on, plain when off
            const std::string preview = root + "/uil0044_gameOpt_judgeringPlate00/uip0043_gameOpt_judgering00";
            for (const char* node : {"note00_on", "note01_on"}) ui.HideNode(preview, node, !settings.play.button_marks);
            for (const char* node : {"note00_off", "note01_off"}) ui.HideNode(preview, node, settings.play.button_marks);
        }
    };
    show();
    if (popup) ui.Play("*", UiScreen::ClipName(1), false);  // "in"
    SDL_SetWindowTitle(window, sound ? "SIF port - options: sound" : popup ? "SIF port - prepare: game settings" : "SIF port - options: game");
    bool open = true, closed = false;  // closed: the pop-up was closed (the window stays open)
    ScreenFade fade;
    uint64_t last = SDL_GetTicksNS();
    menu_sound::Scope keys(kGameKeys);
    for (long frame = 0; open && !fade.Left() && (max_frames < 0 || frame < max_frames); ++frame) {
        keys.Use(sound ? kSoundKeys : kGameKeys);
        SDL_Event e;
        while (PollEvent(e)) {
            if (e.type == SDL_EVENT_QUIT) open = false, closed = false;
            if (e.type != SDL_EVENT_KEY_DOWN || fade.leaving) continue;  // held arrows repeat
            if (confirm.IsOpen()) {
                const int r = e.key.repeat ? Popup::kOpen : confirm.Key(e.key.scancode);
                if (r == 1) {  // Yes: saved by the caller, which goes back to the title (754) or the menu (743)
                    if (language_choice != language) {
                        settings.game.language = kLanguageCodes[language_choice];
                        LogInfo("options: language {} chosen", settings.game.language);
                    }
                    fade.Leave(ui);
                }
                continue;  // No: back on the page (the game's state 2)
            }
            int step = 0;
            switch (e.key.scancode) {
                case SDL_SCANCODE_UP: focus = (focus + int(rows.size()) - 1) % int(rows.size()); break;
                case SDL_SCANCODE_DOWN: focus = (focus + 1) % int(rows.size()); break;
                case SDL_SCANCODE_LEFT: step = -1; break;
                case SDL_SCANCODE_RIGHT: step = 1; break;
                case SDL_SCANCODE_RETURN:
                case SDL_SCANCODE_SPACE:
                case SDL_SCANCODE_ESCAPE:
                case SDL_SCANCODE_BACKSPACE:
                    if (e.key.repeat) break;
                    if (popup) open = false, closed = true;  // the pop-up closes at once: Prepare stays as it was
                    // FUN_0011F960: Game Settings asks before leaving, 754 when the language changed, else 743 (M28 T4).
                    // shortcut: the sound page's leaving (0x127310) is not traced and leaves at once
                    else if (language_choice != language) confirm.OpenMessage(Popup::kConfirm, message(754, "Save the settings and return to the title screen."), {Popup::kNo, Popup::kYes}, 1);
                    else if (!sound) {
                        confirm.OpenMessage(Popup::kConfirm, message(743, "Save settings and return to Main Menu?"), {Popup::kNo, Popup::kYes}, 1);
                        LogInfo("options: 743 save and return?");
                    }
                    else fade.Leave(ui);
                    break;
                default: break;
            }
            if (step && sound) {
                settings.audio.volume = std::clamp(std::round(settings.audio.volume * 20 + step) / 20, 0.0f, 1.0f);
                audio.SetVolume(settings.audio.volume);
                menu_sound::Play(menu_sound::kVolume);  // 0x127310's code plays se021 as the sample at the new volume
            } else if (step && focus == 0) {
                settings.play.note_speed = std::clamp(settings.play.note_speed + step, 0, 4);
            } else if (step && focus == 1) {
                settings.timing.audio_offset_ms = std::clamp(settings.timing.audio_offset_ms + 5 * step, -300, 300);
            } else if (step && focus == 2) {
                settings.play.brightness = std::clamp(settings.play.brightness + step, 0, 3);
            } else if (step && focus == 3) {
                settings.play.button_marks = !settings.play.button_marks;
            } else if (step && focus == 4) {
                language_choice = std::clamp(language_choice + step, 0, 3);
            }
            show();
        }
        const uint64_t now = SDL_GetTicksNS();
        ui.Update(double(now - last) / 1e9);
        fade.Update(double(now - last) / 1e9);
        last = now;
        if (!renderer.BeginFrame()) {
            SDL_Delay(5);
            continue;
        }
        if (behind) behind();
        if (popup) ui.DrawLayout(renderer, root, 1.0f, 960, 540);  // a pop-up layout is centred, as app/popup's
        else ui.DrawLayout(renderer, root, 1.0f);
        confirm.Draw(renderer);
        if (!popup) fade.Draw(renderer);
        renderer.EndFrame();
    }
    confirm.Release(renderer);
    ui.Release(renderer);
    if (closed) open = true;
    LogInfo("options: volume {:.2f}, note speed {}, timing offset {} ms, brightness {}, button marks {}",
            settings.audio.volume, kSpeedNames[settings.play.note_speed], settings.timing.audio_offset_ms,
            kBrightNames[settings.play.brightness], settings.play.button_marks ? "on" : "off");
    return open;
}

}
