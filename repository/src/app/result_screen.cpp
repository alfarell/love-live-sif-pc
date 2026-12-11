#include "app/result_screen.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "app/fade.h"
#include "app/input.h"
#include "app/menu_sound.h"
#include "app/navigator.h"
#include "app/popup.h"
#include "app/route.h"
#include "app/skill_screen.h"
#include "app/top_menu.h"
#include "engine/audio/sound_bank.h"
#include "engine/core/log.h"
#include "engine/render/renderer.h"
#include "engine/ui/ui_screen.h"
#include "game/live/song.h"
#include "game/member/member.h"
#include "game/text/messages.h"

namespace sif {
namespace {

// View Live Show's end screen: the keys it uses, default sounds (M28 T1)
constexpr menu_sound::Table kViewEndKeys{.left_right = menu_sound::kCursor, .enter = menu_sound::kDecide,
                                         .square = menu_sound::kButton};

constexpr const char* kRoot = "uil0001_ResultTop00";
constexpr const char* kLayout = "uil0001_ResultTop00/uil0002_ResultLayout00";
// The Items Obtained page (shadPS4, M11 S2 s22): drawn instead of uil0002_ResultLayout00
const std::string kReward = "uil0003_RewardLayout00";

// The played member in the live's costume on the right (M31 T2; shadPS4 work/m19/shad/res1.png, work/m12/shad2/v13.png).
// The game draws her into the page's _charaImage render target (uip0007_ResChara00, uip0042_ViewChara00;
// FUN_0015CDE0, FUN_00155430); the port hides that part and draws her in 3D with Navigator::ResultCamera.
void LoadMember(Renderer& renderer, const Vfs& vfs, const LiveResult& r, Navigator& nav, const char* screen) {
    if (r.member <= 0) return;
    const int costume = r.costume.size() == 4 && r.costume[0] == 'd' ? std::atoi(r.costume.c_str() + 1) : -1;
    std::string error;
    if (nav.Load(renderer, vfs, r.member, costume, r.special, &error)) {
        LogInfo("{}: member {} in costume {}{}", screen, r.member, costume, r.special ? " (special colour)" : "");
    } else {
        LogWarn("{}: member {}: {}", screen, r.member, error);
    }
}

void DrawMember(Renderer& renderer, Navigator& nav) {
    renderer.Use3D();
    nav.Draw(renderer, Navigator::ResultCamera(float(renderer.Width()) / float(std::max(1, renderer.Height()))));
}
// the birthday event plate on the score page (M30 T3)
constexpr const char* kPlate = "uil0032_Res_BDPlateSet00";
// the list scrolls inside a stencil: _00 sits under the left arrow, so the visible icons are _01-_08 (as in s22)
constexpr int kIcons = 7, kKeySlots = 2, kStandardSlots = 16;  // item icons: slots 01-07 on the panel (00, 08 off it)

std::string Two(const char* format, int k) {
    char s[96];
    std::snprintf(s, sizeof(s), format, k);
    return s;
}
std::string IconPath(int k) { return kReward + "/uil0011_RewNomalList00" + Two("/uip0020_RewIcon00_%02d", k + 1); }

// Fills a message's "%s" places in order.
std::string Fill(std::string text, std::initializer_list<std::string> values) {
    for (const std::string& v : values) {
        const size_t at = text.find("%s");
        if (at == std::string::npos) break;
        text.replace(at, 2, v);
    }
    return text;
}

// "Lv. 3", "Lv.MAX" (messages 555, 556)
std::string LevelText(const Messages& m, int level, int max_level) {
    if (level >= max_level) return m.Get(556);
    char s[32];
    std::snprintf(s, sizeof(s), m.Get(555).c_str(), level);
    return s;
}

// Friendship (M14 F4; shadPS4 work/m14/shad/items): "Friendship Points Obtained 197", "Lv. 1", the bar and
// "To Next Level 197/ 250" at `total` points (the gauge runs from the old total to the new one)
void ShowFriendship(UiScreen& ui, const LiveResult& r, const ResultItems& items, const Messages& m, int total) {
    const std::string level = kReward + "/uip0010_PlayerLevel00";
    const bool bond = items.friendship && r.friendship.member;
    ui.HideInstance(level, !bond);
    if (bond) {
        const int lv = friendship::LevelOf(*items.friendship, total);
        const int from = friendship::PointsFor(*items.friendship, lv), to = friendship::PointsFor(*items.friendship, lv + 1);
        ui.SetInstanceNumber(level, 0, std::to_string(lv));
        // "Lv." for two digits (lv_text00) or three (lv_text01, from level 100; FUN_00162480, M30 T1 D)
        ui.HideNode(level, "lv_text00", lv >= 100);
        ui.HideNode(level, "lv_text01", lv < 100);
        // the boxes by name (probed): 0 the label, 1 the gain, 2 "To Next Level", 3 the total, 4 the next level's total
        ui.SetInstanceText(level, 0, m.Get(546));  // Friendship Points Obtained
        ui.SetInstanceText(level, 1, std::to_string(r.friendship.gained));
        ui.SetInstanceText(level, 2, m.Get(547));  // To Next Level
        ui.SetInstanceText(level, 3, std::to_string(total) + "/");
        ui.SetInstanceText(level, 4, to > from ? std::to_string(to) : std::string());
        // the meter quad (x -425 .. 599) is wider than its stencil window (-266 .. 440): the fill runs over U 0.155 .. 0.845
        const float fill = to > from ? std::clamp(float(total - from) / float(to - from), 0.0f, 1.0f) : 1.0f;
        ui.SetMaterialClip(level, "level_meter00_M", 0.155f + 0.69f * fill);
    }
}

// An item row's kind (the save's +0xC): 0 skill card, 1 badge, 2 Wai-Wai! Booster, in the order of LiveResult::Rows
int RowKind(const LiveResult& r, int k) {
    if (k < int(r.skills.size())) return 0;
    return r.booster && k == int(r.skills.size()) ? 2 : 1;
}
int BadgeOf(const LiveResult& r, int k) { return r.badges[size_t(k - int(r.skills.size()) - (r.booster ? 1 : 0))]; }

// The row icon's picture (FUN_00166450 -> FUN_001f2a90): ui_reward_icon reward_0002 for a skill card, 0007 a badge,
// 5003 a booster (0x5F6654)
std::string RowIconPath(int kind) {
    static constexpr int kIcon[3] = {2, 7, 5003};
    char s[96];
    std::snprintf(s, sizeof(s), "ui/ui_reward_icon.pac/texture.pac/reward_%04d", kIcon[kind]);
    return s;
}

// The parts the reveal shows one by one, in their order on the page
struct RevealParts {
    std::vector<std::string> icons, standard, keys;
};

// The item icons from row `first` on, seven at a time (slots 01-07); the list's arrows show while rows lie beyond the
// seven (M31 T5; FUN_002575F0 brings them in with clip 1, then loops clip 5). Left / Right move the window with the focus
void ShowIcons(UiScreen& ui, const LiveResult& r, int first) {
    const std::string list = kReward + "/uil0011_RewNomalList00";
    ui.HideInstance(list + "/uip0020_RewIcon00_00", true);
    ui.HideInstance(list + "/uip0020_RewIcon00_08", true);
    for (int k = 0; k < kIcons; ++k) {
        const int row = first + k;
        ui.HideInstance(IconPath(k), row >= r.Rows());
        ui.HideNode(IconPath(k), "icon_frame00_eff", true);
        if (row < r.Rows()) ui.SetMaterialTexture(IconPath(k), "item_icon00_M", RowIconPath(RowKind(r, row)));
    }
    const std::string left = list + "/common_uip0006_ArrowLeft00", right = list + "/common_uip0007_ArrowRight00";
    const bool more = r.Rows() > kIcons;
    for (const auto& [arrow, on] : {std::pair{left, more && first > 0}, std::pair{right, more && first + kIcons < r.Rows()}}) {
        ui.HideInstance(arrow, !on);
        if (on) ui.Play(arrow, UiScreen::ClipName(5), true);  // their loop
    }
}

// Items Obtained: one icon per item row (uil0011_RewNomalList00: skill cards, the booster, badges), the materials split
// into key materials (two slots) and standard ones (16) with "x amount" and the new total (uil0012_RewMaterialList00).
// Received profile cards (row kind 3) come only from the network (M30 T1 A1) and are not built.
RevealParts FillRewards(UiScreen& ui, const LiveResult& r, const ResultItems& items, const Messages& m) {
    RevealParts parts;
    ShowFriendship(ui, r, items, m, r.friendship.before + r.friendship.gained);
    ShowIcons(ui, r, 0);
    for (int k = 0; k < std::min(kIcons, r.Rows()); ++k) parts.icons.push_back(IconPath(k));  // the reveal's 7
    const std::string mats = kReward + "/uil0012_RewMaterialList00";
    ui.SetInstanceText(mats + "/uip0012_RewMaterialWin00", 0, m.Get(548));  // [Key Materials]
    ui.SetInstanceText(mats + "/uip0012_RewMaterialWin00", 1, m.Get(549));  // [Standard Materials]
    int keys = 0, standard = 0;
    for (const auto& [item, amount] : r.materials) {
        const costume::Item* i = items.costumes ? costume::FindItem(*items.costumes, item) : nullptr;
        const bool key = i && (i->type == 1 || i->type == 2);  // key_ms, key_aq
        if (key ? keys >= kKeySlots : standard >= kStandardSlots) continue;
        const std::string row = key ? mats + Two("/common_uip0018_MaterialChange00_%02d", keys++)
                                    : mats + Two("/common_uip0019_MaterialChange01_%02d", standard++);
        if (i) ui.SetMaterialTexture(row, "icon_materiai00_M", costume::IconPath(*i));
        ui.SetInstanceNumber(row, 0, "x" + std::to_string(amount));  // "x1 (17)": the gain and the new total
        if (items.save) ui.SetInstanceNumber(row, 1, "(" + std::to_string(costume::ItemCount(*items.save, item)) + ")");
        (key ? parts.keys : parts.standard).push_back(row);
    }
    for (int k = keys; k < kKeySlots; ++k) ui.HideInstance(mats + Two("/common_uip0018_MaterialChange00_%02d", k), true);
    for (int k = standard; k < kStandardSlots; ++k) ui.HideInstance(mats + Two("/common_uip0019_MaterialChange01_%02d", k), true);
    return parts;
}

// The sound a skill card plays as it comes in (FUN_00166190: the item row's old and new levels)
menu_sound::Cue ItemCue(const LiveResult::Skill& s, const card::SkillCard* c) {
    if (s.level_before == 0 || s.level_before == s.level) return menu_sound::kItemNew;
    return c && s.level >= c->max_level ? menu_sound::kItemMax : menu_sound::kItemLevel;
}

// The Items Obtained page's reveal (FUN_0015A3A0 and its panels; analysis/202612101223-m29-rewards-medley-and-faces/
// 202612101257-analysis.md A1): her line 0x32A as the page is in; the skill cards one by one (ItemCue); the standard
// materials one by one under the looping se045; the key materials with se044 each; her line 0x32C (0x32B without key
// materials); then the Friendship gauge runs from the old total to the new one in 100 frames (0x5F066C) under the
// looping se047, se048 at each level and her line 87-89 at the first. Keys wait until it is done (the page's state 3).
// M30 T5: each item row and key material plays its part's in-clip a001 at rate 1.0 and the next waits for its end
// (FUN_00166190 states 1-2, FUN_00165460 via FUN_0025c870 / FUN_0025c8e0), one frame for the state change. The standard
// material part has no a001, so each takes two frames (Hypothesis: FUN_0024be60 reports a missing clip as ended).
// shortcut: the page's own in-wait (state 0 waits for the clip of the instance at +0xB0 -> +0x130, not identified)
// stays kPageIn
struct Reveal {
    static constexpr double kPageIn = 0.5, kFrame = 1.0 / 60, kGaugeFrames = 100;
    enum Step { kIn, kItems, kStandard, kKeys, kGauge, kDone };
    UiScreen* ui = nullptr;
    const LiveResult* r = nullptr;
    const ResultItems* items = nullptr;
    const Messages* m = nullptr;
    std::function<void(int)> say;  // her voice line by number
    RevealParts parts;
    Step step = kDone;
    size_t next = 0;
    double wait = 0, frames = 0;
    int loop = -1, level = 0;
    bool spoke = false;

    bool Done() const { return step == kDone; }
    void Start(RevealParts p) {
        parts = std::move(p);
        for (const auto* list : {&parts.icons, &parts.standard, &parts.keys}) {
            for (const std::string& part : *list) ui->HideInstance(part, true);
        }
        ShowFriendship(*ui, *r, *items, *m, r->friendship.before);  // the gauge starts at the old total
        step = kIn, wait = kPageIn, next = 0;
        LogInfo("result: reveal: item in-clip {} frames, key material {}, standard {}", ui->ClipFrames("uip0020_RewIcon00", "a001"),
                ui->ClipFrames("uip0018_MaterialChange00", "a001"), ui->ClipFrames("uip0019_MaterialChange01", "a001"));
    }
    ~Reveal() { menu_sound::Stop(loop); }
    void Update(double dt) {
        if (step == kDone) return;
        if (step == kGauge) return Gauge(dt);
        if ((wait -= dt) > 0) return;
        if (step == kIn) {
            say(0x32A);
            step = kItems;
        }
        if (step == kItems) {
            if (next < parts.icons.size()) {
                // a skill card by its levels; a badge or a booster se039 (FUN_00166190)
                if (next < r->skills.size()) {
                    const LiveResult::Skill& s = r->skills[next];
                    menu_sound::Play(ItemCue(s, items->cards ? card::FindSkill(*items->cards, s.card) : nullptr));
                } else {
                    menu_sound::Play(menu_sound::kItemNew);
                }
                Show(parts.icons[next++]);
                wait = ui->ClipFrames("uip0020_RewIcon00", "a001") * kFrame + kFrame;
                return;
            }
            step = kStandard, next = 0;
            if (!parts.standard.empty()) menu_sound::Stop(loop), loop = menu_sound::Loop(menu_sound::kRewards, 2 * kFrame * double(parts.standard.size()) + 1);
        }
        if (step == kStandard) {
            if (next < parts.standard.size()) {
                Show(parts.standard[next++]);
                wait = ui->ClipFrames("uip0019_MaterialChange01", "a001") * kFrame + 2 * kFrame;
                return;
            }
            menu_sound::Stop(loop), loop = -1;
            step = kKeys, next = 0;
        }
        if (next < parts.keys.size()) {
            Show(parts.keys[next++]);
            menu_sound::Play(menu_sound::kKeyMaterial);
            wait = ui->ClipFrames("uip0018_MaterialChange00", "a001") * kFrame + kFrame;
            return;
        }
        say(parts.keys.empty() ? 0x32B : 0x32C);
        if (!items->friendship || !r->friendship.member) return Finish();
        step = kGauge, frames = 0;
        level = friendship::LevelOf(*items->friendship, r->friendship.before);
        ShowFriendship(*ui, *r, *items, *m, r->friendship.before);
        loop = menu_sound::Loop(menu_sound::kGauge, kGaugeFrames / 60 + 1);
    }
    void Show(const std::string& part) {  // shown, with its in-clip from the start
        ui->HideInstance(part, false);
        ui->Play(part, UiScreen::ClipName(1), false);
    }
    void Gauge(double dt) {
        frames = std::min(kGaugeFrames, frames + dt * 60);
        const int total = r->friendship.before + int(double(r->friendship.gained) * frames / kGaugeFrames);
        if (const int lv = friendship::LevelOf(*items->friendship, total); lv > level) {
            level = lv;
            menu_sound::Play(menu_sound::kLevelUp);
            if (!spoke) say(87 + int(SDL_rand(3))), spoke = true;  // 0x57 + rand x 3 (0x5F0664, 0x5F0668)
        }
        ShowFriendship(*ui, *r, *items, *m, total);
        if (frames >= kGaugeFrames) Finish();
    }
    void Finish() {
        menu_sound::Stop(loop), loop = -1;
        step = kDone;
        LogInfo("result: reveal done");
    }
};

// The focused item row (FUN_0015B400): the heading by kind (0x5F0220: 550 Skill Card, 553 Badge, 552 Wai-Wai!
// Booster), its picture (uil0013_RewPreview00) and the window's text. A skill card: its picture and member, skill and
// level (message 560; a duplicate shows "old → new", message 554). A badge: the badge plate with its name and "Archive
// Badge" (562). A booster: boost_item00 with reward_5003 and message 561.
void ShowCard(UiScreen& ui, const LiveResult& r, const ResultItems& items, const Messages& m, int language,
              const std::string& lang, int focus, int first = 0) {
    const std::string preview = kReward + "/uil0013_RewPreview00", window = kReward + "/uip0015_RewWindow00";
    const std::string reward = preview + "/uip0013_Reward00", badge = preview + "/ctg03_uip0006_Badge00";
    const int kind = focus < r.Rows() ? RowKind(r, focus) : -1;
    const card::SkillCard* c =
        kind == 0 && items.cards ? card::FindSkill(*items.cards, r.skills[size_t(focus)].card) : nullptr;
    const mission::Award* a = kind == 1 && items.badges ? mission::FindAward(*items.badges, BadgeOf(r, focus)) : nullptr;
    const bool shown = c || a || kind == 2;
    ui.HideInstance(preview, !shown);
    ui.HideInstance(window, !shown);
    for (int k = 0; k < kIcons; ++k) {
        ui.HideNode(IconPath(k), "icon_frame00_on", first + k != focus);
        ui.HideNode(IconPath(k), "icon_frame00_off", first + k == focus);
    }
    if (!shown) return;
    for (const char* node : {"rew_card_frame01", "rew_card01"}) ui.HideNode(reward, node, true);
    for (const char* node : {"rew_card00", "rew_card_frame00"}) ui.HideNode(reward, node, kind != 0);
    ui.HideNode(reward, "boost_item00", kind != 2);
    ui.HideInstance(badge, kind != 1);
    for (const char* inst : {"/common_uip0020_CheckMark00_00", "/common_uip0020_CheckMark00_01"}) {
        ui.HideInstance(preview + inst, true);
    }
    static constexpr int kHeading[3] = {550, 553, 552};
    ui.SetInstanceText(preview + "/uip0014_RewName00", 0, m.Get(kHeading[kind]));
    ui.SetInstanceText(reward, 0, "");  // a profile card's caption
    ui.SetInstanceText(window, 1, "");  // the profile card note (message 563)
    if (kind == 1) {
        ui.SetMaterialTexture(badge, "badge00_M", BadgePlatePath(a->group));
        ui.SetInstanceText(badge, 0, a->name);
        ui.SetInstanceText(window, 0, m.Get(562));  // Archive Badge
        return;
    }
    if (kind == 2) {
        ui.SetMaterialTexture(reward, "boost_item00_M", RowIconPath(2));
        ui.SetInstanceText(window, 0, m.Get(561));
        return;
    }
    const LiveResult::Skill& s = r.skills[size_t(focus)];
    ui.SetMaterialTexture(reward, "rew_card00_M", SkillThumbPath(c->id, lang, false));
    std::string level = LevelText(m, s.level, c->max_level);
    if (s.level_before > 0 && s.level_before != s.level) level = Fill(m.Get(554), {LevelText(m, s.level_before, c->max_level), level});
    // member names: messages 197-216 in the drop table's member order (µ's 1-9, Aqours 11-19, Saint Snow 21-22)
    const int index = c->member <= 9 ? c->member - 1 : c->member <= 19 ? c->member - 2 : c->member - 3;
    ui.SetInstanceText(window, 0, Fill(m.Get(560), {m.Get(197 + index), c->name[size_t(language)], level}));
}

}

// "What will you do next?" after a live (M17 T4): the M16 popup's four-row form
struct WhatNext {
    Popup popup;
    const Messages* messages = nullptr;
    void Open() {
        popup.OpenChoices(Popup::kWhatNext, {messages->Get(574), messages->Get(564), messages->Get(565), messages->Get(566)});
        LogInfo("what next: open");
    }
    // A key while it is open: 1-3 a choice, 0 none yet (Close the Window and Esc close it; Hypothesis: the game's
    // key to open it again is not seen, the port's is any key)
    int Key(SDL_Scancode key) {
        const int r = popup.Key(key);
        if (r == Popup::kOpen) return 0;
        LogInfo("what next: {}", r > 0 ? messages->Get(564 + r - 1) : std::string("closed"));
        return r > 0 ? r : 0;
    }
};

bool RunLiveViewEnd(SDL_Window* window, Renderer& renderer, const Vfs& vfs, const std::string& lang, const LiveResult& r,
                    const std::string& stage, int member_card, long max_frames, std::vector<bool>& favourites,
                    int* next) {
    route::SetScreen("live_end");
    favourites.assign(r.photos.size(), false);
    UiText text;
    std::string error;
    if (!text.Load(vfs, lang, &error)) LogWarn("live end: text: {}", error);
    UiScreen ui;
    if (!ui.Load(renderer, vfs, "ui2/95_result", lang, &error, &text)) {
        LogError("live end: {}", error);
        return true;
    }
    ui.HideNode("new00", true);
    ui.HideNode("complete00", true);
    // the header: "View Live Show:" (res_title_text00_T row 3 of 4) and "End the Live Show" (res_title_text01_T row 3)
    const std::string title = std::string(kRoot) + "/uip0001_ResuitTitle00";
    ui.SetMaterialUv(title, "title_mode00_M", 0, 0.5f);
    ui.SetMaterialUv(title, "title_page00_M", 0, 0.5f);
    ui.HideInstance(kLayout, true);
    const std::string end = "uil0020_LiveEndLayout00";
    ui.HideInstance(end + "/uip0042_ViewChara00", true);
    Navigator nav;
    LoadMember(renderer, vfs, r, nav, "live end");
    // the song plate: cover, title (box 0), "Stage / Costume:" (box 1), the stage thumbnail and the member card
    const int language = lang == "en" ? 1 : lang == "cn" ? 2 : lang == "tw" ? 3 : 0;
    const std::string plate = end + "/uip0040_SondData01";
    std::vector<live::SongInfo> songs;
    if (live::LoadSongList(vfs, language, songs)) {
        for (const live::SongInfo& s : songs) {
            if (s.id != r.song) continue;
            ui.SetInstanceText(plate, 0, s.title);
            const bool aqours = s.group != 0;
            const std::string bg = std::string(kRoot) + "/common_uil0101_ComBGGroup_Member01";
            ui.HideInstance(bg + "/common_uip0400_ComTopBG_Ms00", aqours);
            ui.HideInstance(bg + "/common_uip0410_ComTopBG_Aqours00", !aqours);
            ui.HideNode(std::string(kRoot) + "/common_uip0008_GroupTab00", "select_group00", aqours);
            ui.HideNode(std::string(kRoot) + "/common_uip0008_GroupTab00", "select_group01", !aqours);
            char cover[96];
            std::snprintf(cover, sizeof(cover), "ui/ui_music_thumbnail.pac/texture.pac/cd_cover_%04d", s.id);
            ui.SetMaterialTexture(plate, "cd_jacket00_M", cover);
        }
    }
    std::vector<live::StageInfo> stages;
    int model = 0;
    std::sscanf(stage.c_str(), "st%d", &model);
    if (live::LoadStageList(vfs, language, stages)) {
        for (const live::StageInfo& s : stages) {
            if (s.model != model) continue;
            char thumb[80];
            std::snprintf(thumb, sizeof(thumb), "ui/ui_stage_thumbnail.pac/texture.pac/stage_%03d", s.id);
            ui.SetMaterialTexture(plate, "stage_preview00_M", thumb);
        }
    }
    if (member_card > 0) {
        ui.SetMaterialTexture(plate, "card_preview00_M",
                              "ui/ui_member_card_thumbnail.pac/texture.pac/mbc_" + std::to_string(member_card));
    }
    // the photos: textures made from the pictures (the large preview and the five small ones show the same picture)
    std::vector<Texture> textures(r.photos.size());
    for (size_t k = 0; k < r.photos.size(); ++k) {
        const LiveResult::Photo& p = r.photos[k];
        if (!renderer.CreateTexture(p.width, p.height, textures[k], &error) || !renderer.UpdateTexture(textures[k], p.rgba)) {
            LogWarn("live end: photo {}: {}", k + 1, error);
        }
    }
    const std::string list = end + "/uip0041_PhotoList00";
    // message 575 "Photos taken this time: " + n, 567 "Stage / Costume:" (the plate's box 1 is a JP placeholder)
    Messages messages;
    if (!messages.Load(vfs, language, &error)) LogWarn("live end: messages: {}", error);
    const auto msg = [&](int id, const char* fallback) {
        const std::string& m = messages.Get(id);
        return m.empty() ? std::string(fallback) : m;
    };
    ui.SetInstanceText(list, 0, msg(575, "Photos taken this time: ") + std::to_string(r.photos.size()));
    ui.SetInstanceText(plate, 1, msg(567, "Stage / Costume:"));
    WhatNext box{{}, &messages};
    if (next) box.popup.Load(renderer, vfs, lang);
    int focus = 0;
    const auto apply = [&] {
        for (int k = 0; k < 5; ++k) {
            char node[40];
            std::snprintf(node, sizeof(node), "photo_preview_S%02d", k);
            const bool on = size_t(k) < r.photos.size();
            ui.HideNode(list, node, !on);
            ui.HideNode(list, std::string(node) + "_eff", k != focus);
            if (on) ui.SetMaterialTexture(list, std::string(node) + "_ss", &textures[size_t(k)]);
            const std::string mark = end + "/uil0021_LiveEndCheckMark/common_uip0020_CheckMark00_0" + std::to_string(k);
            ui.HideInstance(mark, !on);
            if (on) ui.SetMaterialUv(mark, "check00_M", favourites[size_t(k)] ? 0.5f : 0.0f, 0);
        }
        // shortcut: no photo shows the layout's "no image" text; the game skips this screen then (not seen)
        if (!r.photos.empty()) ui.SetMaterialTexture(list, "photo_preview_L00_ss", &textures[size_t(focus)]);
    };
    apply();
    ui.Play("*", UiScreen::ClipName(1), false);  // "in"
    SDL_SetWindowTitle(window, "SIF port - end the live show");
    LogInfo("live end: {} photos", r.photos.size());
    bool open = true;
    ScreenFade fade;
    uint64_t last = SDL_GetTicksNS();
    menu_sound::Scope keys(kViewEndKeys);
    for (long frame = 0; open && !fade.Left() && (max_frames < 0 || frame < max_frames); ++frame) {
        SDL_Event e;
        while (PollEvent(e)) {
            if (e.type == SDL_EVENT_QUIT) open = false;
            if (e.type != SDL_EVENT_KEY_DOWN || e.key.repeat || fade.leaving) continue;
            if (box.popup.IsOpen()) {
                if (const int c = box.Key(e.key.scancode)) *next = c, fade.Leave(ui);
                continue;
            }
            const int n = std::max(1, int(r.photos.size()));
            switch (e.key.scancode) {
                case SDL_SCANCODE_LEFT: focus = (focus + n - 1) % n; break;
                case SDL_SCANCODE_RIGHT: focus = (focus + 1) % n; break;
                case SDL_SCANCODE_Q:
                    if (size_t(focus) < favourites.size()) {
                        favourites[size_t(focus)] = !favourites[size_t(focus)];
                        LogInfo("live end: photo {} favourite {}", focus + 1, favourites[size_t(focus)] ? "on" : "off");
                    }
                    break;
                case SDL_SCANCODE_RETURN:
                case SDL_SCANCODE_SPACE:
                    if (next) {
                        box.Open();
                    } else {
                        fade.Leave(ui);
                    }
                    break;
                default: break;
            }
            apply();
        }
        const uint64_t now = SDL_GetTicksNS();
        ui.Update(double(now - last) / 1e9);
        nav.Update(double(now - last) / 1e9);
        box.popup.Update(double(now - last) / 1e9);
        fade.Update(double(now - last) / 1e9);
        last = now;
        if (!renderer.BeginFrame()) {
            SDL_Delay(5);
            continue;
        }
        ui.DrawLayout(renderer, kRoot, 1.0f);
        ui.DrawLayout(renderer, end, 1.0f);
        DrawMember(renderer, nav);
        box.popup.Draw(renderer);
        fade.Draw(renderer);
        renderer.EndFrame();
    }
    box.popup.Release(renderer);
    nav.Release(renderer);
    ui.Release(renderer);
    for (Texture& t : textures) renderer.Release(t);
    return open;
}

// shortcut: the result screen's own logic (eboot) is not traced: the combo result (FULL COMBO), records and rewards
// show their parts' defaults; the values the port knows are filled in (score, counts, max combo, clear rate, rank,
// title, cover)
bool RunResult(SDL_Window* window, Renderer& renderer, const Vfs& vfs, const std::string& lang, const LiveResult& r,
               long max_frames, const save::NewBests& news, const ResultItems* items, int* next) {
    route::SetScreen("result");
    UiText text;
    std::string error;
    if (!text.Load(vfs, lang, &error)) LogWarn("result: text: {}", error);
    UiScreen ui;
    if (!ui.Load(renderer, vfs, "ui2/95_result", lang, &error, &text)) {
        LogError("result: {}", error);
        return true;
    }
    ui.HideNode("new00", true);
    ui.HideNode("complete00", true);
    ui.TextBoxesByName("uip0010_PlayerLevel00");  // its five boxes go by their _textNN names (M14 F4)
    ui.HideInstance(std::string(kLayout) + "/uip0007_ResChara00", true);
    Navigator nav;  // on the score page only (shadPS4 res3.png: not on Items Obtained)
    LoadMember(renderer, vfs, r, nav, "result");
    // the play-score window: number boxes 0 score, 1 max combo, 2 clear rate (its digit row has '.' and '%'; the
    // two-decimal format is a guess)
    const std::string score = std::string(kLayout) + "/uil0005_PlayScoreWin00/uip0003_PlayScore00";
    ui.SetInstanceNumber(score, 0, std::to_string(long(r.score)));
    ui.SetInstanceNumber(score, 1, std::to_string(r.max_combo));
    char rate[16];
    std::snprintf(rate, sizeof(rate), "%.2f%%", std::floor(r.clear_rate * 10000) / 100);
    ui.SetInstanceNumber(score, 2, rate);
    // the rank letter: res_result_evaluation00 holds D C B A over S SS SSS in cells of 1/4 x 1/2
    const std::string rank = std::string(kLayout) + "/uil0007_ScoreRateGroup00/uip0005_ScoreRate00";
    for (const char* material : {"score_rate_M", "score_rate_eff_M"}) {
        ui.SetMaterialUv(rank, material, 0.25f * float(r.rank % 4), 0.5f * float(r.rank / 4));
    }
    // the FULL COMBO banner: only when nothing broke the combo (Good, Bad and Miss do, unless a skill kept it)
    if (!r.full_combo) ui.HideInstance(std::string(kLayout) + "/uip0004_ComboResult00", true);
    // "NEW" by the score, max combo and clear rate rows (Hypothesis: New_00..02 follow the rows top to bottom)
    const bool is_new[3] = {news.score, news.combo, news.rate};
    for (int k = 0; k < 3; ++k) {
        ui.HideInstance(std::string(kLayout) + "/uil0005_PlayScoreWin00/common_uip0017_New_0" + std::to_string(k), !is_new[k]);
    }
    // the judgement list, top to bottom (Hypothesis: Perfect .. Miss, as on the result screens seen in shadPS4)
    for (int k = 0; k < 5; ++k) {
        char path[160];
        std::snprintf(path, sizeof(path), "%s/uil0006_JudgNumberList00/uip0006_JudgNumber00_%02d", kLayout, k);
        ui.SetInstanceNumber(path, 0, std::to_string(r.counts[size_t(k)]));
        // res_judge_text00 stacks the five labels (PERFECT .. MISS) in rows of 1/5 of the texture (code-set, Hypothesis)
        ui.SetMaterialUv(path, "Judg_text00_M", 0, 0.2f * float(k));
    }
    // song data: cover and title; the "records so far" lines need a save
    std::vector<live::SongInfo> songs;
    const int language = lang == "en" ? 1 : lang == "cn" ? 2 : lang == "tw" ? 3 : 0;
    const std::string song_data = std::string(kLayout) + "/uip0002_SongData00";
    if (live::LoadSongList(vfs, language, songs)) {
        for (const live::SongInfo& s : songs) {
            if (s.id != r.song) continue;
            ui.SetInstanceText(song_data, 0, s.title);
            // the group header (00_common parts) follows the song, as in the song select (it showed Aqours always)
            const bool aqours = s.group != 0;
            const std::string bg = std::string(kRoot) + "/common_uil0101_ComBGGroup_Member01";
            ui.HideInstance(bg + "/common_uip0400_ComTopBG_Ms00", aqours);
            ui.HideInstance(bg + "/common_uip0410_ComTopBG_Aqours00", !aqours);
            ui.HideNode(std::string(kRoot) + "/common_uip0008_GroupTab00", "select_group00", aqours);
            ui.HideNode(std::string(kRoot) + "/common_uip0008_GroupTab00", "select_group01", !aqours);
            char cover[96];
            std::snprintf(cover, sizeof(cover), "ui/ui_music_thumbnail.pac/texture.pac/cd_cover_%04d", s.id);
            ui.SetMaterialTexture(song_data, "cd_jacket00_M", cover);
            // difficulty: res_difficulty_level00 has the song select's label order (4 x 4: home BEGINNER .. ADVENTURE,
            // then EASY(AC) .. CHALLENGE(AC)); res_difficulty_star_plate00 one colour per arcade difficulty (5 x 1);
            // the level badge is 00_common's (cell = level - 1). Variants 00-04 are difficulty indexes 0-4, 10-13 are 5-8
            const bool home = r.variant >= 10;
            const int label = home ? r.variant - 10 : 4 + r.variant, index = home ? r.variant - 5 : r.variant;
            const int level = index >= 0 && index < 9 ? s.stars[size_t(index)] : 0;
            const int cell = std::clamp(level, 1, 15) - 1;
            const std::string window = std::string(kLayout) + "/uil0005_PlayScoreWin00";
            for (const std::string& part : {song_data, score}) {
                ui.SetMaterialUv(part, "diff_plate00_M", 0.25f * float(label % 4), 0.25f * float(label / 4));
            }
            ui.SetMaterialUv(score, "star_bg00_M", 0.2f * float(std::clamp(home ? r.variant - 10 : r.variant, 0, 4)), 0);
            ui.SetMaterialUv(window + "/common_uip0010_DifficultyStar00", "difficulty_star00", 0.25f * float(cell % 4),
                             0.25f * float(cell / 4));
        }
    }
    for (int box = 1; box < 5; ++box) ui.SetInstanceText(song_data, box, "");
    ui.HideNode(song_data, "old_rate00", true);
    ui.Play("*", UiScreen::ClipName(1), false);  // "in"
    menu_sound::Play(menu_sound::kResultOpen);    // FUN_0015CDE0's end, as the score page is built
    SDL_SetWindowTitle(window, "SIF port - result");
    LogInfo("result: song {:04d}/{:02d}, score {:.0f}, max combo {}, clear rate {}, rank {}", r.song, r.variant, r.score,
            r.max_combo, rate, r.rank);
    Messages messages;
    if ((items || next) && !messages.Load(vfs, language, &error)) LogWarn("result: messages: {}", error);
    WhatNext box{{}, &messages};
    if (next) box.popup.Load(renderer, vfs, lang);
    // states 5-6 (M30 T4): the stage, then the chart this live unlocked, each closed with OK before the next state.
    // State 7 (the ranking upload) is online and skipped. shortcut: the pop-ups' own sound, if any, is not traced
    struct Unlock {
        std::string message, name;
        bool stage = false;
        int id = 0;
    };
    std::vector<Unlock> unlocks;
    if (next && r.unlocked_stage) {
        std::vector<live::StageInfo> stages;
        std::string name;
        if (live::LoadStageList(vfs, language, stages)) {
            for (const live::StageInfo& s : stages) {
                if (s.id == r.unlocked_stage) name = s.name;
            }
        }
        unlocks.push_back({messages.Get(582), name, true, r.unlocked_stage});
    }
    if (next && r.unlocked_chart) {  // 583 ADVENTURE (difficulty index above 4: the home charts), 584 CHALLENGE
        std::string title;
        for (const live::SongInfo& s : songs) {
            if (s.id == r.song) title = s.title;
        }
        unlocks.push_back({messages.Get(r.unlocked_chart >= 10 ? 583 : 584), title, false, r.song});
    }
    UnlockPopup unlock;
    if (!unlocks.empty()) unlock.Load(renderer, vfs, lang);
    size_t unlocks_shown = 0;
    const auto open_next = [&] {  // the next unlock pop-up, else "What will you do next?"
        if (unlocks_shown < unlocks.size()) {
            const Unlock& u = unlocks[unlocks_shown++];
            unlock.Open(u.message, u.name, u.stage, u.id);
            if (unlock.IsOpen()) return;
        }
        box.Open();
    };
    bool rewards = false;  // the Items Obtained page is showing
    int focus = 0, first = 0;  // the focused item row and the first of the seven shown
    cri::CueSheet voice;
    const bool speaks = items && items->audio && r.friendship.member && cri::LoadCueSheet(vfs, "voice", voice, &error);
    Reveal reveal;
    reveal.ui = &ui, reveal.r = &r, reveal.items = items, reveal.m = &messages;
    reveal.say = [&](int number) {
        if (speaks) SpeakVoice(vfs, voice, *items->audio, r.friendship.member, number);
    };
    // the keys are silent while the reveal runs (the page's states 0-2 ask for none)
    static constexpr menu_sound::Table kSilent{};
    menu_sound::Scope keys(menu_sound::kDefault);
    const auto turn_page = [&] {
        rewards = true;
        route::SetScreen("result_items");
        ui.HideInstance(kLayout, true);
        ui.SetMaterialUv(std::string(kRoot) + "/uip0001_ResuitTitle00", "title_page00_M", 0.5f, 0);  // "Items Obtained"
        reveal.Start(FillRewards(ui, r, *items, messages));
        keys.Use(kSilent);
        ShowCard(ui, r, *items, messages, language, lang, focus);
        ui.Play("*", UiScreen::ClipName(1), false);
        std::string cards;
        for (const LiveResult::Skill& s : r.skills) cards += " " + std::to_string(s.card);
        std::string badges;
        for (const int b : r.badges) badges += " " + std::to_string(b);
        LogInfo("result: items obtained: {} skill cards{}, {} boosters, {} badges{}, {} materials", r.skills.size(), cards,
                r.booster ? 1 : 0, r.badges.size(), badges, r.materials.size());
    };
    // the score page's sounds on the game's schedule (FUN_0015E4D0: steps at 0x5F0340's frames, 60 per second): the
    // score window se030 (190), a NEW mark se033 (260), FULL COMBO se031 or ALL PERFECT se032 (290; the live's flags:
    // a non-Perfect clears ALL PERFECT, a combo break FULL COMBO), the rank (390), the birthday plate se079 (490).
    const bool any_new = news.score || news.combo || news.rate;
    const bool all_perfect = r.counts[1] + r.counts[2] + r.counts[3] + r.counts[4] == 0;
    // Step 5 is the birthday event (M30 T1 B; FUN_0015E4D0 case 5 -> FUN_001608A0 / FUN_00160900): while her event runs
    // and her points before this live were under the goal, uil0032_Res_BDPlateSet00 slides in at the bottom right (its
    // clip a022: x 2295 -> 1552 at y 912 in 15 frames) with "Participating in BD Event", "+n points", "Current
    // Progress", "n/1000", her chibi (mem_icon, a 5 x 4 sheet by member index, 0x5F05C8) and "Achieved!" once the goal
    // is reached. Hypothesis: it stays until the page turns (the game keeps it in the score page's object).
    const LiveResult::Birthday& bd = r.birthday;
    const bool plate = bd.member > 0 && bd.points - bd.gained < bd.goal &&
                       [&] { const auto l = ui.Layouts(); return std::ranges::find(l, std::string(kPlate)) != l.end(); }();
    if (plate) {
        const std::string part = std::string(kPlate) + "/uip0060_Res_BDPlate00";
        const auto number = [](std::string text, int n) {
            if (const size_t at = text.find("%d"); at != std::string::npos) text.replace(at, 2, std::to_string(n));
            return text;
        };
        ui.SetInstanceText(part, 0, messages.Get(577));
        ui.SetInstanceText(part, 1, number(messages.Get(578), bd.gained));
        ui.SetInstanceText(part, 2, messages.Get(579));
        ui.SetInstanceText(part, 3, messages.Get(580));
        ui.SetInstanceText(part, 4, number(messages.Get(581), bd.points));
        const int index = member::Index(bd.member);
        ui.SetMaterialUv(part, "lambert4", 0.2f * float(index % 5), 0.25f * float(index / 5));
        ui.HideInstance(std::string(kPlate) + "/common_uip0023_com_clear_text00", bd.points < bd.goal);
    }
    const std::array<std::pair<int, menu_sound::Cue>, 5> steps = {{
        {190, menu_sound::kResultIn},
        {260, any_new ? menu_sound::kNewRecord : menu_sound::kNone},
        {290, all_perfect ? menu_sound::kAllPerfect : r.full_combo ? menu_sound::kFullCombo : menu_sound::kNone},
        {390, menu_sound::RankCue(r.rank)},
        {490, plate ? menu_sound::kBadge : menu_sound::kNone},
    }};
    double plate_frames = -1;  // the plate's slide, from step 5 (-1 = not in)
    size_t step = 0;
    bool open = true;
    ScreenFade fade;
    const uint64_t opened = SDL_GetTicksNS();
    uint64_t last = opened;
    for (long frame = 0; open && !fade.Left() && (max_frames < 0 || frame < max_frames); ++frame) {
        for (; !rewards && step < steps.size() && double(SDL_GetTicksNS() - opened) / 1e9 * 60 >= steps[step].first; ++step) {
            menu_sound::Play(steps[step].second);
            if (plate && step == 4) {
                plate_frames = 0;
                LogInfo("result: birthday plate: member {} +{} points, {}/{}", bd.member, bd.gained, bd.points, bd.goal);
            }
        }
        SDL_Event e;
        while (PollEvent(e)) {
            if (e.type == SDL_EVENT_QUIT) open = false;
            if (!((e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) || e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN)) continue;
            if (fade.leaving || (rewards && !reveal.Done())) continue;
            if (unlock.IsOpen()) {
                if (e.type == SDL_EVENT_KEY_DOWN) {
                    unlock.Key(e.key.scancode);
                    if (!unlock.IsOpen()) open_next();
                }
                continue;
            }
            if (box.popup.IsOpen()) {
                if (e.type == SDL_EVENT_KEY_DOWN) {
                    if (const int c = box.Key(e.key.scancode)) *next = c, fade.Leave(ui);
                }
                continue;
            }
            const bool left = e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_LEFT;
            const bool right = e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_RIGHT;
            if (!rewards) menu_sound::Replace(menu_sound::kResultNext);  // FUN_0015E470: leaving the score page
            if (items && !rewards) {
                turn_page();
            } else if (rewards && (left || right)) {
                const int n = std::max(1, r.Rows());
                focus = (focus + (right ? 1 : n - 1)) % n;
                first = std::clamp(first, focus - kIcons + 1, focus);  // keep the focus among the seven
                ShowIcons(ui, r, first);
                ShowCard(ui, r, *items, messages, language, lang, focus, first);
                if (focus < r.Rows()) {
                    const int kind = RowKind(r, focus);
                    if (kind == 0) LogInfo("result: skill card {}", r.skills[size_t(focus)].card);
                    if (kind == 1) LogInfo("result: badge {}", BadgeOf(r, focus));
                    if (kind == 2) LogInfo("result: booster");
                }
            } else if (next) {
                open_next();
            } else {
                fade.Leave(ui);
            }
        }
        const uint64_t now = SDL_GetTicksNS();
        ui.Update(double(now - last) / 1e9);
        nav.Update(double(now - last) / 1e9);
        box.popup.Update(double(now - last) / 1e9);
        unlock.Update(double(now - last) / 1e9);
        fade.Update(double(now - last) / 1e9);
        if (plate_frames >= 0) plate_frames = std::min(15.0, plate_frames + double(now - last) / 1e9 * 60);
        if (!reveal.Done()) {
            reveal.Update(double(now - last) / 1e9);
            if (reveal.Done()) keys.Use(menu_sound::kDefault);
        }
        last = now;
        if (!renderer.BeginFrame()) {
            SDL_Delay(5);
            continue;
        }
        ui.DrawLayout(renderer, kRoot, 1.0f);
        if (!rewards) DrawMember(renderer, nav);
        if (rewards) ui.DrawLayout(renderer, kReward, 1.0f);
        if (!rewards && plate_frames >= 0) {
            ui.DrawLayout(renderer, kPlate, 1.0f, float(2295 + (1552 - 2295) * plate_frames / 15), 912);
        }
        box.popup.Draw(renderer);
        unlock.Draw(renderer);
        fade.Draw(renderer);
        renderer.EndFrame();
    }
    box.popup.Release(renderer);
    unlock.Release(renderer);
    nav.Release(renderer);
    ui.Release(renderer);
    return open;
}

}
