#include "app/mission_screen.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <set>
#include <cstdio>

#include "app/fade.h"
#include "app/input.h"
#include "app/member_popup.h"
#include "app/menu_sound.h"
#include "app/navigator.h"
#include "app/route.h"
#include "app/skill_screen.h"
#include "app/top_menu.h"
#include "engine/audio/sound_bank.h"
#include "engine/core/log.h"
#include "engine/render/renderer.h"
#include "engine/ui/ui_screen.h"
#include "game/card/card.h"
#include "game/costume/costume.h"
#include "game/live/song.h"
#include "game/member/member.h"
#include "game/profile/profile.h"
#include "game/text/messages.h"

namespace sif {
namespace {

// The Task List's key table (FUN_00103070, 0x5EC380 patched; M28 T1): Left / Right (5 rows) se016, L1 / R1 (the tabs) se078,
// L2 Toggle Mode se013, R2 se015 (then the member box's se082), □ Change Order se014
constexpr menu_sound::Table kTaskKeys{.up_down = menu_sound::kCursor, .left_right = menu_sound::kPage,
                                      .enter = menu_sound::kDecide, .back = menu_sound::kBack, .l1 = menu_sound::kTab,
                                      .r1 = menu_sound::kTab, .l2 = menu_sound::kMode, .r2 = menu_sound::kCursor,
                                      .square = menu_sound::kOrder};

constexpr const char* kRoot = "uil0001_MisLayout00";
// uil0003_MisplateLayout00 places plates _00 .. _06; _00 sits above the list frame and _06 below it (the game scrolls
// them through the frame's stencil), so the port fills the 5 inside: shortcut: whole-row steps, no smooth scroll
constexpr int kFirstPlate = 1, kPlates = 5;
// eve_mis_gauge00_01 fills u 162..862 of 1024
constexpr float kGaugeU0 = 162.0f / 1024.0f, kGaugeU1 = 862.0f / 1024.0f;

// The tabs (uip0006_missonPageTab00 label atlas eve_mis_type_tab_text00_00_T, rows of 1/8: Member, Group, Songs,
// Costumes) and the frame layout drawn for each active tab (uil0002_MisframeLayout00 places all four)
constexpr int kTabs = 4;
constexpr std::array<const char*, kTabs> kTabLayouts = {"uil0006_missipntabOshi00", "uil0007_missipntabCom00",
                                                        "uil0008_missipntabMusic00", "uil0009_missipntabDress00"};
// The tab of a condition kind: member (recommended table, 20-34), group (common, 0-19), songs (35-39), costumes (40-48)
int TabOf(int kind) { return kind >= 40 ? 3 : kind >= 35 ? 2 : kind >= 20 ? 0 : 1; }

// A tab (eboot FUN_00114100, M25 T3): box 0 "Rewards" (660) and box 1 the number ready to claim, both only when there
// are some; its NEW mark while any of its missions is not seen yet
void ApplyTabs(UiScreen& ui, int active, const std::array<int, 4>& claimable, const std::array<bool, 4>& unseen,
               const std::string& rewards) {
    for (int v = 0; v < kTabs; ++v) {
        const std::string layout = std::string(kRoot) + "/uil0002_MisframeLayout00/" + kTabLayouts[size_t(v)];
        ui.HideInstance(layout, v != active);
        for (int k = 0; k < kTabs; ++k) {
            char holder[64];
            std::snprintf(holder, sizeof(holder), "/uil0005_missipntabAll00_%02d", k);
            const std::string tab = layout + holder + "/uip0006_missonPageTab00";
            ui.SetMaterialUv(tab, "M_tab_text00", 0.0f, 0.125f * float(k));
            ui.HideNode(tab, "missontab00_ON", k != active);
            ui.HideNode(tab, "missontab00_OFF", k == active);
            const int n = claimable[size_t(k)];
            ui.SetInstanceText(tab, 0, n ? rewards : "");
            ui.SetInstanceText(tab, 1, n ? std::to_string(n) : "");
            ui.HideInstance(layout + holder + "/common_uip0017_New00", !unseen[size_t(k)]);
        }
    }
}

std::string Holder(int i) {
    char s[128];
    std::snprintf(s, sizeof(s), "%s/uil0003_MisplateLayout00/uil0004_missionplateAll00_%02d", kRoot, i);
    return s;
}

struct Row {
    const mission::Mission* m = nullptr;
    int order = 0;  // the table's order: "Display by: Basic" (the eboot sorts the mission indexes, FUN_00105500)
    std::string title, text;
    mission::Progress progress;
    const mission::Award* accolade = nullptr;
    const char* node = nullptr;  // the reward picture's node and material, "" path = none (Q1 §3, eboot FUN_00112270)
    const char* material = nullptr;
    std::string picture;
    bool item_frame = false;     // reward_icon_frame00 behind an item or booster
};

// The reward picture of a row, by reward type (Q1 §3). shortcut: the item frame keeps the layout's own
// (material_iconframe00_00; the eboot picks one per item, FUN_0028d7a0, not traced); frames show portrait.
void RewardPicture(Row& row, const MissionData& data, const std::string& lang, int member) {
    const mission::Mission& m = *row.m;
    const mission::Context* c = data.context;
    char s[128];
    switch (m.reward_type) {
        case 1: row.node = "reward_iconB00", row.material = "M_reward_iconB00", row.picture = SkillThumbPath(m.reward_id, lang, true); break;
        case 2:
            if (const costume::Item* i = c && c->costumes ? costume::FindItem(*c->costumes, m.reward_id) : nullptr) {
                row.node = "reward_iconA00", row.material = "M_reward_icon00", row.picture = costume::IconPath(*i);
                row.item_frame = true;
            }
            break;
        case 3:
            std::snprintf(s, sizeof(s), "ui/ui_reward_icon.pac/texture.pac/reward_%d", m.reward_id);
            row.node = "reward_iconA00", row.material = "M_reward_icon00", row.picture = s, row.item_frame = true;
            break;
        case 4:
            if (row.accolade) {
                std::snprintf(s, sizeof(s), "ui/ui_honorific_title_s.pac/texture.pac/title_plate_s_%04d", row.accolade->group);
                row.node = "reward_icon_title00", row.material = "reward_icon_title00_M", row.picture = s;
            }
            break;
        case 5:
            if (data.frames) {
                for (const profile::Frame& f : data.frames->frames) {
                    if (f.id != m.reward_id) continue;
                    std::snprintf(s, sizeof(s), "ui/ui_profile_card.pac/texture.pac/pfc_frame_000_%03d", f.member);
                    row.node = "reward_iconB00", row.material = "M_reward_iconB00", row.picture = s;
                }
            }
            break;
        case 6: row.node = "reward_icon_name00", row.material = "reward_icon_name00_M", row.picture = NamePlatePath(m.reward_id); break;
        case 7: {  // her member card in that costume (mbc_<(member x 1000 + costume) x 10>, as the live intro); 117/217 by group
            int dress = m.reward_id;
            if (dress == 117 && member::Group(member) == 2) dress = 217;
            if (dress == 217 && member::Group(member) != 2) dress = 117;
            row.node = "reward_iconB00", row.material = "M_reward_iconB00";
            row.picture = "ui/ui_member_card_thumbnail.pac/texture.pac/mbc_" + std::to_string((member * 1000 + dress) * 10);
            break;
        }
        default: break;
    }
}

// The reward pop-up after a claim (FUN_00115F20 / FUN_00115FC0, M28 T4): 00_common's uil0061_Mispop00 "Achievement
// Reward", opened with se005, with the reward's picture (the row's, RewardPicture) and its name, "x amount" under an
// item or a booster; OK closes it and then she replies (FUN_00104790 step 1). shortcut: frames and name plates show no
// name, and accolades and name plates no picture (the game fills ctg03_uip0004_Title00 / ctg03_uip0005_NamePlate00,
// not traced); over the cap the game adds message 916, which the user's message.pac (816 messages) does not have.
struct RewardPopup {
    UiText text;  // must outlive `ui`
    UiScreen ui;
    bool open = false;
    mission::Reply reply;  // said when it closes
    static constexpr const char* kLayout = "uil0061_Mispop00";
    static constexpr const char* kPanel = "uil0061_Mispop00/uip1013_ComPopType03";
    // its key table (0x5ECD80): Enter is 0 (the code's se002 kept), Back se003
    static constexpr menu_sound::Table kKeys{.enter = menu_sound::kDecide, .back = menu_sound::kBack};

    void Open(Renderer& renderer, const Vfs& vfs, const std::string& lang, const Row& row, const std::string& name,
              mission::Reply r) {
        std::string error;
        if (!ui.Layouts().size() && (!text.Load(vfs, lang, &error) ||
                                     !ui.Load(renderer, vfs, "ui2/00_common", lang, &error, &text))) {
            LogWarn("missions: reward pop-up: {}", error);
            return;
        }
        for (const char* node : {"reward_iconAframe00", "reward_iconA00", "reward_iconB00", "reward_iconC00",
                                 "reward_booster00"}) {
            ui.HideNode(kPanel, node, true);
        }
        const bool booster = row.m->reward_type == 3;
        const std::string node = booster ? "reward_booster00" : row.node ? row.node : "";
        if (node == "reward_iconA00" || node == "reward_iconB00" || booster) {
            const std::string material = booster ? "reward_booster00_M" : "M_" + node;
            if (ui.SetMaterialTexture(kPanel, material, row.picture)) ui.HideNode(kPanel, node, false);
            else LogWarn("missions: reward pop-up: no picture {}", row.picture);
            if (row.item_frame && !booster) ui.HideNode(kPanel, "reward_iconAframe00", false);
        }
        ui.HideInstance(std::string(kLayout) + "/ctg03_uip0004_Title00", true);
        ui.HideInstance(std::string(kLayout) + "/ctg03_uip0005_NamePlate00", true);
        const int amount = std::max(1, row.m->reward_amount);
        ui.SetInstanceText(kPanel, 0, row.m->reward_type == 2 || booster ? name + "\nx" + std::to_string(amount) : name);
        ui.SetMaterialUv(std::string(kLayout) + "/uip0005_SelectButton00", "button_text00_M", 0, 0.375f);  // "OK"
        ui.Play("*", UiScreen::ClipName(1), false);
        menu_sound::Overlay(&kKeys);
        open = true, reply = r;
        LogInfo("missions: reward pop-up: {} x{}", name, amount);
    }
    void Close() {
        open = false;
        menu_sound::Overlay(nullptr);
        LogInfo("missions: reward pop-up: closed");
    }
};

// The reward's name for the pop-up (FUN_00115FC0 by reward type)
std::string RewardName(const Row& row, const MissionData& data, const Messages& messages,
                       const std::vector<live::DressInfo>& dresses, int language) {
    const mission::Mission& m = *row.m;
    const mission::Context* c = data.context;
    switch (m.reward_type) {
        case 1:
            if (const card::SkillCard* k = c && c->cards ? card::FindSkill(*c->cards, m.reward_id) : nullptr) {
                return k->name[size_t(language)];
            }
            break;
        case 2:
            if (const costume::Item* i = c && c->costumes ? costume::FindItem(*c->costumes, m.reward_id) : nullptr) {
                return i->name[size_t(language)];
            }
            break;
        case 3: return messages.Get(552);  // "Wai-Wai! Booster", as the login bonus
        case 4: return row.accolade ? row.accolade->name : "";
        case 7:
            for (const live::DressInfo& d : dresses) {
                if (d.id == m.reward_id) return d.name;
            }
            break;
        default: break;
    }
    return "";
}

// `seen`: missions without a NEW mark (M25 T3: the mission manager's seen set; the cursor marks them).
// `receive`: message 659 "Receive rewards", `progress`: 658 "Progress"
void Apply(UiScreen& ui, const std::vector<Row>& rows, int top, int cursor, const std::set<int>& claimed,
           const std::set<int>& seen, const std::string& receive, const std::string& progress) {
    for (int i : {0, 6}) ui.HideInstance(Holder(i), true);
    for (int i = 0; i < kPlates; ++i) {
        const std::string holder = Holder(kFirstPlate + i), plate = holder + "/uip0001_mission_plate00";
        const int r = top + i;
        ui.HideInstance(holder, r >= int(rows.size()));
        if (r >= int(rows.size())) continue;
        const Row& row = rows[size_t(r)];
        const bool done = row.progress.Done(), taken = claimed.contains(row.m->id), focused = r == cursor;
        // text boxes by _textNN (M26 T5, FUN_00111780 / FUN_00112270): 0 and 6 the title, 1 the description, 2 "Progress"
        // (658), 3 have/need, 4 the reward count, 5 "Receive rewards" (659, while ready to claim), 7 the reward's name
        ui.SetInstanceText(plate, 0, row.title);
        ui.SetInstanceText(plate, 6, "");  // shortcut: the game's second title box (likely a shadow) is left empty
        ui.SetInstanceText(plate, 1, row.text);
        ui.SetInstanceText(plate, 2, progress);
        const int need = row.progress.need, have = std::clamp(row.progress.have, 0, need);
        // not tracked by the port yet: "-" and an empty gauge
        ui.SetInstanceText(plate, 3,
                           (row.progress.have < 0 ? std::string("-") : std::to_string(have)) + "/" + std::to_string(need));
        ui.SetInstanceText(plate, 4, "x" + std::to_string(std::max(1, row.m->reward_amount)));
        ui.SetInstanceText(plate, 5, done && !taken ? receive : "");
        ui.SetInstanceText(plate, 7, row.accolade ? row.accolade->name : "");
        ui.SetMaterialClip(plate, "M_misgauge00", kGaugeU0 + (kGaugeU1 - kGaugeU0) * float(have) / float(need));
        ui.HideNode(plate, "status_icon00", !taken);          // COMPLETED: claimed
        ui.HideNode(plate, "status_icon01", !done || taken);  // GET!: ready to claim
        ui.HideNode(plate, "mission_plate00_ON", !focused);
        ui.HideNode(plate, "mission_plate00_OFF", focused);
        ui.HideNode(plate, "mission_plate00_ef", !focused);
        const bool picture = row.node && ui.SetMaterialTexture(plate, row.material, row.picture);
        if (row.node && !picture) LogWarn("missions: no reward picture {}", row.picture);
        for (const char* node : {"reward_iconA00", "reward_iconB00", "reward_iconC00", "reward_icon_name00",
                                 "reward_icon_title00"}) {
            ui.HideNode(plate, node, !picture || std::string(node) != row.node);
        }
        ui.HideNode(plate, "reward_icon_frame00", !picture || !row.item_frame);
        ui.HideInstance(holder + "/common_uip0017_New00", seen.contains(row.m->id));
        // the button beside "Receive rewards" (instance 0x33, FUN_00112270): shown while ready to claim; its picture moves
        // to ✕ (U 0.75) when ✕ is the Enter button, as on the English PS4 and in the port (pad Cross = Enter)
        ui.HideInstance(holder + "/common_uip0051_ButtonCircle00", !done || taken);
        ui.SetMaterialUv(holder + "/common_uip0051_ButtonCircle00", "but_squ00_M", 0.75f, 0);
    }
}

}

bool RunMissions(SDL_Window* window, Renderer& renderer, const Vfs& vfs, const std::string& lang, const MissionData& data,
                 long max_frames) {
    route::SetScreen("missions");
    UiText text;
    std::string error;
    if (!text.Load(vfs, lang, &error)) LogWarn("missions: text: {}", error);
    UiScreen ui;
    if (!ui.Load(renderer, vfs, "ui2/50_event", lang, &error, &text)) {
        LogError("missions: {}", error);
        return true;
    }
    ui.TextBoxesByName("uip0001_mission_plate00");
    const int language = lang == "en" ? 1 : lang == "cn" ? 2 : lang == "tw" ? 3 : 0;
    std::vector<live::DressInfo> dresses;
    if (!live::LoadDressList(vfs, language, dresses, &error)) LogWarn("missions: costumes: {}", error);
    Messages messages;
    if (!messages.Load(vfs, language, &error)) LogWarn("missions: messages: {}", error);
    std::array<std::vector<Row>, kTabs> tabs;
    int member = data.save ? save::Current(*data.save) : 1;
    const auto build = [&] {  // the four tabs' rows for `member` (rebuilt after L2 / R2, as FUN_00104600)
        for (auto& t : tabs) t.clear();
        if (!data.missions || !data.save) return;
        const mission::Context* ctx = data.context;
        for (const mission::Mission& m : data.missions->rows) {
            if (size_t(m.Kind()) >= data.missions->conditions.size()) continue;
            const auto& c = data.missions->conditions[size_t(m.Kind())];
            const int tab = TabOf(m.Kind());
            if (tab == 2 && data.owned && !data.owned->Song(m.p1)) continue;     // no add-on for the song
            if (tab == 3 && data.owned && !data.owned->Costume(m.p1)) continue;  // or the costume
            const live::SongInfo* song = nullptr;
            if (data.songs && c.p1_type == 4) {
                for (const auto& s : *data.songs) {
                    if (s.id == m.p1) song = &s;
                }
            }
            // her group's rows, her own, her group's songs, her costumes; then the show rule (series one step at a time)
            if (!mission::Fits(m, c, member, song ? (song->group == 0 ? 0 : 1) : -1)) continue;
            bool owned = true;
            if (m.Rule() == 2) owned = !data.owned || data.owned->Song(m.p1);
            if (m.Rule() == 3 && ctx && ctx->costumes) {  // costume 217 is checked as 117 (Q1)
                owned = costume::Owns(*ctx->costumes, *data.save, ctx->addons, m.p1 == 217 ? 117 : m.p1);
            }
            if (!mission::Shown(m, *data.missions, *data.save, owned)) continue;
            Row row{&m, int(tabs[size_t(tab)].size()), {}, {}, mission::ProgressOf(m, *data.save, data.context)};
            // [p1]: the song's title, the costume's name, the member's short name
            std::string p1 = std::to_string(m.p1);
            if (song) p1 = song->title;
            for (const auto& d : dresses) {
                if (c.p1_type == 5 && d.id == m.p1) p1 = d.name;
            }
            if (c.p1_type == 3 && !messages.Get(member::ProfileOf(m.p1).short_name).empty()) {
                p1 = messages.Get(member::ProfileOf(m.p1).short_name);
            }
            row.title = mission::Fill(c.title[size_t(language)], m, p1);
            row.text = mission::Fill(c.text[size_t(language)], m, p1);
            if (m.reward_type == 4 && data.accolades) row.accolade = mission::FindAward(*data.accolades, m.reward_id);
            RewardPicture(row, data, lang, member);
            tabs[size_t(tab)].push_back(std::move(row));
        }
        LogInfo("missions: member {}: {} member, {} group, {} song, {} costume", member, tabs[0].size(), tabs[1].size(),
                tabs[2].size(), tabs[3].size());
    };
    static const std::set<int> kNone;
    const std::set<int>& claimed = data.save ? data.save->claimed : kNone;
    const std::set<int>& seen = data.save ? data.save->seen : kNone;
    // "Display by" (M25 T3, FUN_00104F90): Basic, the table's order; Progress, have / need highest first with the claimed
    // ones last (-2.0, FUN_00105A70), ties in the table's order (shortcut: the eboot's std::sort is not stable past 32).
    // Progress is the default: the user's PS4 opens on it (complete, then in progress by %, then claimed; M25 T5). The
    // dump's eboot (APP_VER 01.00) starts on Basic (+0x1E8 = 0 at 0x10295E), so a later patch likely changed it.
    bool by_progress = true;
    const auto sort_tabs = [&] {
        for (auto& rows : tabs) {
            std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.order < b.order; });
            if (!by_progress) continue;
            const auto key = [&](const Row& r) {
                const int need = std::max(1, r.progress.need);
                return float(std::clamp(r.progress.have, 0, need)) / float(need) - (claimed.contains(r.m->id) ? 2.0f : 0.0f);
            };
            std::stable_sort(rows.begin(), rows.end(), [&](const Row& a, const Row& b) { return key(a) > key(b); });
        }
        ui.SetInstanceText(std::string(kRoot) + "/uil0002_MisframeLayout00/uip0002_misson_frame00", 0,
                           messages.Get(by_progress ? 662 : 661));
    };
    // the member (M25 T3): the game draws its navigator into uip0003_missionChara00's _charaImage00 quad; the port draws
    // her in 3D instead, as the event page does. The header's logo and the background follow her group (FUN_0025A700).
    Navigator nav;
    const auto show_member = [&] {
        const bool aqours = member::Mode(member) == 1;
        ui.HideInstance(std::string(kRoot) + "/common_uil0101_ComBGGroup_Member01/common_uip0400_ComTopBG_Ms00", aqours);
        ui.HideInstance(std::string(kRoot) + "/common_uil0101_ComBGGroup_Member01/common_uip0410_ComTopBG_Aqours00", !aqours);
        ui.HideNode(std::string(kRoot) + "/common_uip0008_GroupTab00", "select_group00", aqours);
        ui.HideNode(std::string(kRoot) + "/common_uip0008_GroupTab00", "select_group01", !aqours);
        // her own background (com_member_bg00_NN on _charaTex_member_bg00; Umi blue with her bow, Chika orange: u0, t0)
        char bg[112];
        std::snprintf(bg, sizeof(bg), "ui2/00_common.pac/uip0101_ComBG_Member01.pac/texture.pac/com_member_bg00_%02d.btx", member);
        if (!ui.SetMaterialTexture(std::string(kRoot) + "/common_uil0101_ComBGGroup_Member01/common_uip0101_ComBG_Member01",
                                   "_charaTex_member_bg00", bg)) {
            LogWarn("missions: no {}", bg);
        }
        if (!data.save) return;
        const auto w = data.save->wear.find(member);
        if (!nav.Load(renderer, vfs, member, w == data.save->wear.end() ? -1 : w->second, data.save->special.contains(member),
                      &error)) {
            LogWarn("missions: member {}: {}", member, error);
        }
    };
    ui.HideInstance(std::string(kRoot) + "/uip0003_missionChara00", true);
    build();
    sort_tabs();
    show_member();
    // her greeting (M26 T5, FUN_001040A0): voice line 0x319 on entry; whenever she is back to standing she plays
    // 521 stand0 (FUN_00102CF0), and a member change starts it at once (FUN_00104600 -> FUN_000FEA60(0x209))
    cri::CueSheet voice;
    if (data.audio && cri::LoadCueSheet(vfs, "voice", voice, &error)) Speak(vfs, voice, *data.audio, nav, member, 0x319);
    // the claim reply's coin flip; shortcut: the eboot's own xorshift (seeded from 0x5EC3C0) is not followed, any coin
    // will do for a 50/50 line
    profile::XorShift128 coin;
    int tab = 1, cursor = 0, top = 0;  // start on Group (the general missions)
    const auto claimable = [&] {
        std::array<int, kTabs> n{};
        for (int k = 0; k < kTabs; ++k) {
            for (const Row& r : tabs[size_t(k)]) n[size_t(k)] += r.progress.Done() && !claimed.contains(r.m->id);
        }
        return n;
    };
    const auto unseen = [&] {
        std::array<bool, kTabs> any{};
        for (int k = 0; k < kTabs; ++k) {
            for (const Row& r : tabs[size_t(k)]) any[size_t(k)] = any[size_t(k)] || !seen.contains(r.m->id);
        }
        return any;
    };
    const std::string receive = messages.Get(659), rewards = messages.Get(660), progress = messages.Get(658);
    // the cursor's mission is seen at once (FUN_00104B20 marks it before drawing its plate), so it shows no NEW
    const auto redraw = [&] {
        const std::vector<Row>& rows = tabs[size_t(tab)];
        if (data.save && cursor < int(rows.size())) data.save->seen.insert(rows[size_t(cursor)].m->id);
        ApplyTabs(ui, tab, claimable(), unseen(), rewards);
        Apply(ui, rows, top, cursor, claimed, seen, receive, progress);
    };
    redraw();
    SDL_SetWindowTitle(window, "SIF port - task list");
    MemberPopup popup;
    RewardPopup reward;
    bool open = true;
    ScreenFade fade;
    uint64_t last = SDL_GetTicksNS();
    menu_sound::Scope keys(kTaskKeys);
    for (long frame = 0; open && !fade.Left() && (max_frames < 0 || frame < max_frames); ++frame) {
        SDL_Event e;
        while (PollEvent(e)) {
            if (e.type == SDL_EVENT_QUIT) open = false;
            if (e.type != SDL_EVENT_KEY_DOWN || fade.leaving) continue;
            if (reward.open) {  // OK (Cross / Circle) closes it; then her reply (FUN_00104790 step 1)
                const SDL_Scancode k = e.key.scancode;
                if (!e.key.repeat && (k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_SPACE || k == SDL_SCANCODE_ESCAPE)) {
                    reward.Close();
                    nav.Play(reward.reply.motion);
                    if (data.audio) Speak(vfs, voice, *data.audio, nav, member, reward.reply.voice);
                }
                continue;
            }
            if (popup.IsOpen()) {  // R2's member box takes the keys while open
                if (popup.Key(e.key.scancode) == MemberPopup::Result::Chosen && popup.Chosen() != member && data.save) {
                    member = popup.Chosen();
                    data.save->mode = member::Mode(member);
                    data.save->navigator[data.save->mode] = member;
                    LogInfo("missions: member {} (R2)", member);
                    build(), sort_tabs(), show_member();
                    nav.Play(521);
                    cursor = top = 0;
                    redraw();
                }
                continue;
            }
            const int n = int(tabs[size_t(tab)].size());
            const int old_tab = tab;
            switch (e.key.scancode) {
                case SDL_SCANCODE_ESCAPE: fade.Leave(ui); break;
                case SDL_SCANCODE_UP: cursor = std::max(0, cursor - 1); break;
                case SDL_SCANCODE_DOWN: cursor = std::min(std::max(0, n - 1), cursor + 1); break;
                // FUN_001041B0 (M28 T5): Left / Right move 5 rows, L1 / R1 switch the tab (the port had them the other
                // way round, so the tab played Left / Right's se016 instead of L1 / R1's se078)
                case SDL_SCANCODE_LEFT: cursor = std::max(0, cursor - kPlates); break;
                case SDL_SCANCODE_RIGHT: cursor = std::min(std::max(0, n - 1), cursor + kPlates); break;
                case SDL_SCANCODE_RETURN:
                case SDL_SCANCODE_SPACE:
                    if (cursor < n && data.save && !e.key.repeat) {
                        const mission::Mission& m = *tabs[size_t(tab)][size_t(cursor)].m;
                        const mission::Reply reply = mission::ClaimReply(m, *data.save, data.context, coin.Below(2));
                        if (mission::Claim(m, *data.save, data.context)) {
                            LogInfo("missions: claimed {}: reward type {} id {} x{}", m.id, m.reward_type, m.reward_id,
                                    std::max(1, m.reward_amount));
                            // the list is sorted again and the cursor keeps its row (FUN_00104790 -> FUN_00104D70): a
                            // claimed mission goes down among the claimed ones
                            sort_tabs();
                            menu_sound::Replace(menu_sound::kOpen);  // FUN_00115FC0: 0x59DD as the reward pop-up opens
                            const Row* claimed = nullptr;
                            for (const Row& r : tabs[size_t(tab)]) {
                                if (r.m == &m) claimed = &r;
                            }
                            if (claimed) {
                                reward.Open(renderer, vfs, lang, *claimed,
                                            RewardName(*claimed, data, messages, dresses, language), reply);
                            }
                            if (!reward.open) {  // no pop-up: she replies at once
                                nav.Play(reply.motion);
                                if (data.audio) Speak(vfs, voice, *data.audio, nav, member, reply.voice);
                            }
                        } else {
                            menu_sound::Replace(menu_sound::kError);  // not complete, or claimed already
                        }
                    }
                    break;
                case SDL_SCANCODE_Q:  // Square: Change Order (Basic <-> Progress), the cursor stays on its row number
                    if (e.key.repeat) break;
                    by_progress = !by_progress;
                    sort_tabs();
                    LogInfo("missions: display by {}", by_progress ? "progress" : "basic");
                    break;
                case SDL_SCANCODE_HOME:  // L2 "Toggle Mode": the other mode's member (FUN_00119B80)
                    if (e.key.repeat || !data.save) break;
                    data.save->mode = 1 - member::Mode(member);
                    member = save::Current(*data.save);
                    LogInfo("missions: member {} (L2)", member);
                    popup.Splash(renderer, vfs, lang, member);  // the member loading screen (FUN_00263570), as R2's
                    build(), sort_tabs(), show_member();
                    nav.Play(521);
                    cursor = top = 0;
                    break;
                case SDL_SCANCODE_END:  // R2 "Switch Members": the member box
                    if (!e.key.repeat && data.save) popup.Open(renderer, vfs, lang, data.save->mode, member);
                    break;
                case SDL_SCANCODE_PAGEUP: tab = (tab + kTabs - 1) % kTabs; break;
                case SDL_SCANCODE_PAGEDOWN: tab = (tab + 1) % kTabs; break;
                default: break;
            }
            if (tab != old_tab) cursor = top = 0;
            top = std::clamp(top, std::max(0, cursor - kPlates + 1), cursor);
            redraw();
        }
        const uint64_t now = SDL_GetTicksNS();
        ui.Update(double(now - last) / 1e9);
        nav.Update(double(now - last) / 1e9);
        if (nav.Motion() == member::kStandMotion) nav.Play(521);
        if (popup.IsOpen()) popup.Update(double(now - last) / 1e9);
        if (reward.open) reward.ui.Update(double(now - last) / 1e9);
        fade.Update(double(now - last) / 1e9);
        last = now;
        if (!renderer.BeginFrame()) {
            SDL_Delay(5);
            continue;
        }
        ui.DrawLayout(renderer, kRoot, 1.0f);
        renderer.Use3D();
        nav.Draw(renderer, Navigator::CostumeCamera(float(renderer.Width()) / float(std::max(1, renderer.Height()))));
        popup.Draw(renderer);
        if (reward.open) reward.ui.DrawLayout(renderer, RewardPopup::kLayout, 1.0f);  // centred already, unlike ComPop
        fade.Draw(renderer);
        renderer.EndFrame();
    }
    reward.ui.Release(renderer);
    popup.Release(renderer);
    nav.Release(renderer);
    ui.Release(renderer);
    return open;
}

}
