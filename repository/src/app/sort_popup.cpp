#include "app/sort_popup.h"

#include <array>
#include <cstdio>

#include "app/menu_sound.h"
#include "engine/core/log.h"
#include "engine/ui/ui_screen.h"
#include "game/live/song.h"

namespace sif {
namespace {

const std::string kLayout = "uil0014_MusicSort00";

// The buttons' picture cells in com_sort_button_text00_T (4 x 8 cells of 0.25 x 0.125), which are also their filter
// bits; cells 0 / 1 are the two orders (0x5F2940 µ's, 0x5F2A50 Aqours). The cells: 0 Default Order, 1 Alphabetical, 2
// Songs for Nine, 3 Solo Songs, 4-9 the subunits, 10-18 µ's members, 19-29 Aqours' and Saint Snow's.
constexpr std::array<int, 16> kMuses{0, 1, 2, 3, 4, 5, 6, 10, 11, 12, 13, 14, 15, 16, 17, 18};
constexpr std::array<int, 18> kAqours{0, 1, 2, 3, 7, 8, 9, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29};
// The cursor grid, three columns a row (0x5F2A10 / 0x5F2A30): a button, 18 the check box ("Obtained Songs First"),
// 19 the bottom row (Release All / OK), -1 none
constexpr std::array<int, 21> kMusesGrid{0, 1, 18, 2, 3, -1, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 19, 19, 19};
constexpr std::array<int, 24> kAqoursGrid{0, 1, 18, 2, 3, -1, 4, 5, 6, 7, 8, 9, 10, 11, 12,
                                          13, 14, 15, 16, 17, -1, 19, 19, 19};
// The pop-up's keys: the cursor (se015); Enter's sound is the action's (FUN_001954E0)
constexpr menu_sound::Table kSortKeys{.up_down = menu_sound::kCursor, .left_right = menu_sound::kCursor};

std::string Button(int k) {
    char s[64];
    std::snprintf(s, sizeof(s), "%s/common_uip0003_PopButton00_%02d", kLayout.c_str(), k);
    return s;
}
std::string Bottom(int k) {
    char s[64];
    std::snprintf(s, sizeof(s), "%s/common_uip0004_PopButton01_%02d", kLayout.c_str(), k);
    return s;
}
const std::string kCheck = kLayout + "/common_uip0016_PopButton02_00";

}  // namespace

int SortPopup::Cell() const {
    return mode_ == 1 ? kAqoursGrid[size_t(row_ * 3 + col_)] : kMusesGrid[size_t(row_ * 3 + col_)];
}

void SortPopup::Open(UiScreen& ui, uint32_t bits, int mode) {
    open_ = true, bits_ = bits, mode_ = mode == 1 ? 1 : 0;
    col_ = row_ = 0, release_ = false;
    menu_sound::Overlay(&kSortKeys);
    LogInfo("sort: open, bits {:#x}", bits_);
    Apply(ui);
}

bool SortPopup::Key(UiScreen& ui, SDL_Scancode key) {
    if (!open_) return false;
    const int rows = mode_ == 1 ? 8 : 7;
    const auto cell = [&](int c, int r) { return mode_ == 1 ? kAqoursGrid[size_t(r * 3 + c)] : kMusesGrid[size_t(r * 3 + c)]; };
    const auto text = [&](int button) { return mode_ == 1 ? kAqours[size_t(button)] : kMuses[size_t(button)]; };
    const bool bottom = row_ == rows - 1;
    switch (key) {
        case SDL_SCANCODE_UP:
        case SDL_SCANCODE_DOWN: {
            const int step = key == SDL_SCANCODE_DOWN ? 1 : rows - 1;
            do row_ = (row_ + step) % rows;
            while (cell(col_, row_) < 0);
            if (row_ == rows - 1) {  // into the bottom row: its left or right button by the column (+0x178)
                if (col_ == 0) release_ = true;
                if (col_ == 2) release_ = false;
            }
            break;
        }
        case SDL_SCANCODE_LEFT:
        case SDL_SCANCODE_RIGHT:
            if (bottom) {
                release_ = !release_;
                col_ = release_ ? 0 : 2;
            } else {
                const int step = key == SDL_SCANCODE_RIGHT ? 1 : 2;
                do col_ = (col_ + step) % 3;
                while (cell(col_, row_) < 0);
            }
            break;
        case SDL_SCANCODE_SPACE:
        case SDL_SCANCODE_RETURN: {
            const int c = Cell();
            if (c == 19 && release_) {  // Release All: every filter of the mode off (se067)
                menu_sound::Replace(menu_sound::kSe067);
                bits_ &= ~live::sort::Filters(mode_);
                LogInfo("sort: release all, bits {:#x}", bits_);
            } else if (c == 19) {  // OK (se008)
                menu_sound::Replace(menu_sound::kSet);
                open_ = false;
            } else {
                menu_sound::Replace(menu_sound::kToggle);
                if (c == 18) {
                    bits_ ^= live::sort::kObtainedFirst;
                } else if (text(c) < 2) {
                    bits_ = (bits_ & ~3u) | (text(c) ? live::sort::kAlphabetical : 0u);
                } else {
                    bits_ ^= 1u << text(c);
                }
                LogInfo("sort: button {} (cell {}), bits {:#x}", c, c < 18 ? text(c) : 18, bits_);
            }
            break;
        }
        case SDL_SCANCODE_ESCAPE:
        case SDL_SCANCODE_BACKSPACE:  // Back closes; the bits stay as chosen (hypothesis: FUN_0028AE40's branch)
            open_ = false;
            break;
        default: break;
    }
    if (!open_) {
        menu_sound::Overlay(nullptr);
        LogInfo("sort: closed, bits {:#x}", bits_);
        return false;
    }
    Apply(ui);
    return true;
}

void SortPopup::Apply(UiScreen& ui) const {
    const int count = mode_ == 1 ? 18 : 16, focus = Cell();
    ui.HideNode(kLayout + "/uip0015_SortWindow00", "pop_window00_ms00", mode_ != 0);
    ui.HideNode(kLayout + "/uip0015_SortWindow00", "pop_window00_aq00", mode_ != 1);
    for (int k = 0; k < 18; ++k) {
        const std::string b = Button(k);
        ui.HideInstance(b, k >= count);
        if (k >= count) continue;
        const int t = mode_ == 1 ? kAqours[size_t(k)] : kMuses[size_t(k)];
        ui.SetMaterialUv(b, "button_text00", 0.25f * float(t % 4), 0.125f * float(t / 4));
        // popup_button01 rows of 0.25: 0 off, 1 the order in use, 2 a filter on
        const int state = t < 2 ? int((t != 0) == ((bits_ & live::sort::kAlphabetical) != 0)) : (bits_ >> t & 1) ? 2 : 0;
        ui.SetMaterialUv(b, "popup_button01", 0, 0.25f * float(state));
        ui.HideNode(b, "button00_eff", k != focus);
    }
    ui.HideNode(kCheck, "button_square00_on", !(bits_ & live::sort::kObtainedFirst));
    ui.HideNode(kCheck, "button_square00_off", (bits_ & live::sort::kObtainedFirst) != 0);
    ui.HideNode(kCheck, "button_square00_eff", focus != 18);
    // the bottom pair: 2 (OK) and 3 (Release All) for µ's, 0 and 1 for Aqours; button_text00 rows of 0.5
    for (int k = 0; k < 4; ++k) {
        const bool mine = (k / 2 == 1) == (mode_ == 0);
        ui.HideInstance(Bottom(k), !mine);
        ui.SetMaterialUv(Bottom(k), "button_text00", 0, 0.5f * float(k % 2));
        ui.HideNode(Bottom(k), "button_eff", !(mine && focus == 19 && (k % 2 == 1) == release_));
    }
}

void SortPopup::Draw(Renderer& renderer, const UiScreen& ui) const {
    if (open_) ui.DrawLayout(renderer, kLayout, 1.0f, 960, 540);  // its origin is the canvas's top-left corner
}

void ApplySortInfo(UiScreen& ui, const std::string& bar, uint32_t bits, int mode) {
    using namespace live::sort;
    const uint32_t units = Units(mode), members = Members(mode);
    ui.SetMaterialUv(bar, "orderstatus_text01", 0.25f * float((bits & kAlphabetical) != 0), 0);
    const bool group = (bits & (units | members)) == 0 || (bits & (kNine | kSolo)) != 0;
    ui.HideNode(bar, "group00", !group);
    ui.SetMaterialUv(bar, "orderstatus_text01b", 0.25f * float((bits & kNine) ? 1 : (bits & kSolo) ? 2 : 0), 0);
    const bool unit = (bits & (kNine | kSolo)) == 0 && (bits & units) != 0;
    ui.HideNode(bar, "group_logo01", !unit);
    if (unit) {
        // com_unit_logo_cy00_sort cells of 0.25 x 0.5: Printemps, lily white, BiBi, CYaRon!, AZALEA, Guilty Kiss
        const int c = mode == 1 ? ((bits & 0x80) ? 3 : (bits & 0x100) ? 4 : 5) : ((bits & 0x10) ? 0 : (bits & 0x20) ? 1 : 2);
        ui.SetMaterialUv(bar, "com_unit_logo_cy00_sort", 0.25f * float(c % 4), 0.5f * float(c / 4));
    }
    const bool member = (bits & units) == 0 && (bits & members) != 0 && (bits & (kNine | kSolo)) == 0;
    ui.HideNode(bar, "chara_icon00", !member);
    for (int b = mode == 1 ? 19 : 10; member && b < (mode == 1 ? 30 : 19); ++b) {
        if (!(bits >> b & 1)) continue;
        const int c = b - 10;  // orderstatus_member00 cells of 0.1 x 0.25, nine a row
        ui.SetMaterialUv(bar, "orderstatus_member00", 0.1f * float(c % 9), 0.25f * float(c / 9));
        break;
    }
    int set = 0;
    for (uint32_t f = bits & Filters(mode); f; f &= f - 1) ++set;
    ui.HideNode(bar, "other00", set < 2);
}

}  // namespace sif
