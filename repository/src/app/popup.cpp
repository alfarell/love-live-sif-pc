#include "app/popup.h"

#include <algorithm>
#include <cstdio>

#include "app/menu_sound.h"
#include "engine/core/log.h"

namespace sif {
namespace {

// The pop-ups' key tables (M28 T1): the two-button pop-up (FUN_002568E0, 0x5FAEC0) and the message pop-up
// (FUN_00257AC0) move with se015 and go Back with se006 (+0x1C4); their Enter is 0 in the table, the code plays se002
constexpr menu_sound::Table kButtonKeys{.left_right = menu_sound::kCursor, .enter = menu_sound::kDecide,
                                        .back = menu_sound::kClose};
constexpr menu_sound::Table kRowKeys{.up_down = menu_sound::kCursor, .enter = menu_sound::kDecide,
                                     .back = menu_sound::kClose};

constexpr const char* kTops[4] = {"uil0050_ComPopTop00", "uil0052_ComPopTop01", "uil0054_ComPopTop02", "uil0056_ComPopTop03"};
constexpr const char* kPops[4] = {"uil0051_ComPop00", "uil0053_ComPop01", "uil0055_ComPop02", "uil0057_ComPop03"};
constexpr const char* kTypes[4] = {"uip1010_ComPopType00", "uip1011_ComPopType01", "uip1012_ComPopType02", "uip1010_ComPopType00"};

}

std::string Popup::Top() const { return kTops[kind_]; }

bool Popup::Load(Renderer& renderer, const Vfs& vfs, const std::string& lang) {
    if (loaded_) return true;
    std::string error;
    if (!text_.Load(vfs, lang, &error)) LogWarn("popup: text: {}", error);
    if (!ui_.Load(renderer, vfs, "ui2/00_common", lang, &error, &text_)) {
        LogError("popup: {}", error);
        return false;
    }
    loaded_ = true;
    return true;
}

void Popup::OpenMessage(int title, const std::string& text, const std::vector<int>& buttons, int focus) {
    kind_ = buttons.size() >= 2 ? 0 : 3;
    title_ = title, message_ = text, buttons_ = buttons, rows_.clear();
    focus_ = std::clamp(focus, 0, std::max(0, int(buttons.size()) - 1));
    open_ = true;
    menu_sound::Play(menu_sound::kOpen);  // FUN_00257AC0 / FUN_002568E0
    menu_sound::Overlay(&kButtonKeys);
    Apply();
    ui_.Play("*", UiScreen::ClipName(1), false);  // "in"
}

void Popup::OpenChoices(int title, const std::vector<std::string>& rows, int focus) {
    kind_ = rows.size() >= 4 ? 2 : 1;
    title_ = title, message_.clear(), buttons_.clear(), rows_ = rows;
    focus_ = std::clamp(focus, 0, std::max(0, int(rows.size()) - 1));
    open_ = true;
    menu_sound::Play(menu_sound::kOpen);  // FUN_00257AC0 / FUN_002568E0
    menu_sound::Overlay(&kRowKeys);
    Apply();
    ui_.Play("*", UiScreen::ClipName(1), false);
}

void Popup::Apply() {
    const std::string pop = Top() + "/" + kPops[kind_];
    ui_.SetMaterialUv(pop + "/uip1001_ComPopBG00", "title_text00_M", 0, float(title_) / 16.0f);
    const std::string type = pop + "/" + kTypes[kind_];
    if (kind_ == 0 || kind_ == 3) {
        ui_.SetInstanceText(type, 0, message_);
        for (size_t b = 0; b < buttons_.size(); ++b) {
            const std::string button = pop + (kind_ == 3 ? std::string("/uip0005_SelectButton00")
                                                         : "/uip0005_SelectButton00_0" + std::to_string(b));
            ui_.SetMaterialUv(button, "button_text00_M", float(buttons_[b] % 2) * 0.5f, float(buttons_[b] / 2) * 0.125f);
            const bool on = int(b) == focus_;
            ui_.HideNode(button, "button_bg00_on", !on);
            ui_.HideNode(button, "button_bg00_off", on);
            ui_.HideNode(button, "button_effect00", !on);
        }
    } else {
        const int n = kind_ == 2 ? 4 : 3;
        for (int r = 0; r < n; ++r) {
            // the rows' ui_text style (60) is not in font_param.bin: the message's font (style 28), left-aligned to the
            // arrow, the focused row orange (shadPS4 work/m16/shad/e1; shortcut: the colour is read off that picture)
            TextStyle style = text_.Style(28) ? *text_.Style(28) : TextStyle{};
            style.halign = 0;
            if (r == focus_) style.color = 0xFFFF6A00;
            ui_.SetInstanceTextStyle(type, r, style);
            ui_.SetInstanceText(type, r, size_t(r) < rows_.size() ? rows_[size_t(r)] : "");
            ui_.HideNode(type, "select_arrow0" + std::to_string(r), r != focus_);
        }
    }
}

int Popup::Key(SDL_Scancode key) {
    if (!open_) return kCancelled;
    const bool rows = kind_ == 1 || kind_ == 2;
    const int n = rows ? int(rows_.size()) : int(buttons_.size());
    switch (key) {
        case SDL_SCANCODE_LEFT:
            if (!rows) focus_ = (focus_ + n - 1) % std::max(1, n);
            break;
        case SDL_SCANCODE_RIGHT:
            if (!rows) focus_ = (focus_ + 1) % std::max(1, n);
            break;
        case SDL_SCANCODE_UP:
            if (rows) focus_ = (focus_ + n - 1) % std::max(1, n);
            break;
        case SDL_SCANCODE_DOWN:
            if (rows) focus_ = (focus_ + 1) % std::max(1, n);
            break;
        case SDL_SCANCODE_SPACE:
        case SDL_SCANCODE_RETURN:
            open_ = false;
            menu_sound::Overlay(nullptr);
            // a two-button pop-up's No plays the closing sound (FUN_002571D0: (index != 1) * 4 + 0x59DA)
            if (!rows && focus_ < n &&
                (buttons_[size_t(focus_)] == kNo || buttons_[size_t(focus_)] == kCancel || buttons_[size_t(focus_)] == kBack)) {
                menu_sound::Replace(menu_sound::kClose);
            }
            return focus_;
        case SDL_SCANCODE_ESCAPE:  // the table's Back: se006 (FUN_00258AF0 plays +0x1C4)
            open_ = false;
            menu_sound::Overlay(nullptr);
            return kCancelled;
        default: break;
    }
    Apply();
    return kOpen;
}

void Popup::Draw(Renderer& renderer) const {
    if (open_) ui_.DrawLayout(renderer, Top(), 1.0f, 960, 540);
}

bool TutorialPopup::Open(Renderer& renderer, const Vfs& vfs, const std::string& lang, int index, int mode) {
    std::string error;
    if (!loaded_) {
        if (!text_.Load(vfs, lang, &error)) LogWarn("tutorial: text: {}", error);
        if (!ui_.Load(renderer, vfs, "ui2/00_common", lang, &error, &text_)) {
            LogWarn("tutorial: {}", error);
            return false;
        }
        loaded_ = true;
    }
    const std::string part = "uil0066_TutorialPop00/uip1022_TutPop00";
    const std::string suffix = lang.empty() || lang == "jp" ? "" : "_" + lang;  // the base package is Japanese
    char name[48];
    std::snprintf(name, sizeof(name), "tutorial_%03d_0%d_T", index, mode == 1 ? 1 : 0);
    const std::string pic = "ui/ui_tutorial" + suffix + ".pac/texture.pac/" + name;
    if (!ui_.SetMaterialTexture(part, "info00_M", pic)) {
        LogWarn("tutorial: no {}", pic);
        return false;
    }
    ui_.HideNode(part, "title00", index != 1);
    ui_.SetMaterialUv("uil0066_TutorialPop00/uip0005_SelectButton00", "button_text00_M", 0, 0.375f);  // "OK"
    ui_.Play("*", UiScreen::ClipName(1), false);
    open_ = true;
    LogInfo("tutorial: pop-up {}, {}", index, mode == 1 ? "Aqours" : "µ's");
    return true;
}

void TutorialPopup::Key(SDL_Scancode key) {
    if (key == SDL_SCANCODE_SPACE || key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_ESCAPE) {
        open_ = false;
        LogInfo("tutorial: closed");
    }
}

void TutorialPopup::Draw(Renderer& renderer) const {
    if (open_) ui_.DrawLayout(renderer, "uil0066_TutorialPop00", 1.0f, 960, 540);
}

namespace {
constexpr const char* kRelease = "uil0064_Set_PopReleaseLayout00";
}

bool UnlockPopup::Load(Renderer& renderer, const Vfs& vfs, const std::string& lang) {
    std::string error;
    if (!text_.Load(vfs, lang, &error)) LogWarn("unlock: text: {}", error);
    loaded_ = ui_.Load(renderer, vfs, "ui2/00_common", lang, &error, &text_);
    if (!loaded_) LogWarn("unlock: {}", error);
    return loaded_;
}

void UnlockPopup::Open(const std::string& message, const std::string& name, bool stage, int id) {
    if (!loaded_) return;
    const std::string part = std::string(kRelease) + "/uip1017_Set_PopRelease00";
    ui_.SetInstanceText(part, 0, message);
    ui_.SetInstanceText(part, 1, name);
    ui_.HideNode(part, "stage_layout", !stage);
    ui_.HideNode(part, "difficulty_layout", stage);
    char picture[96];
    if (stage) {
        std::snprintf(picture, sizeof(picture), "ui/ui_stage_thumbnail.pac/texture.pac/stage_%03d", id);
        ui_.SetMaterialTexture(part, "M_stage", picture);
    } else {
        std::snprintf(picture, sizeof(picture), "ui/ui_music_thumbnail.pac/texture.pac/cd_cover_%04d", id);
        ui_.SetMaterialTexture(part, "M_cd_cover", picture);
    }
    ui_.SetMaterialUv(std::string(kRelease) + "/uip0005_SelectButton00", "button_text00_M", 0, 0.375f);  // "OK"
    // the title "Notice" (M31 T5; shadPS4 work/m19/shad/res3.png): FUN_001646A0 sets no title and the game shows Notice,
    // while the frame's first row reads Confirm; title_text00_M rows of 1/16, as Popup's kNotice
    ui_.SetMaterialUv(std::string(kRelease) + "/uip1003_ComPopBG02", "title_text00_M", 0, float(Popup::kNotice) / 16.0f);
    ui_.Play("*", UiScreen::ClipName(1), false);
    open_ = true;
    LogInfo("unlock: pop-up: {} {} '{}'", stage ? "stage" : "song", id, name);
}

void UnlockPopup::Key(SDL_Scancode key) {
    if (key == SDL_SCANCODE_SPACE || key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_ESCAPE) {
        open_ = false;
        LogInfo("unlock: closed");
    }
}

void UnlockPopup::Draw(Renderer& renderer) const {
    if (open_) ui_.DrawLayout(renderer, kRelease, 1.0f, 960, 540);
}

}
