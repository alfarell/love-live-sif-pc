#pragma once
// Filter / Sort (M31 T3): the song list's pop-up, ui2/20_setup uil0014_MusicSort00 (eboot FUN_00194DB0 its build,
// FUN_001954E0 its keys), drawn over a screen that loaded ui2/20_setup (the song select, the medley's Edit Slot), and the
// list's bar uip0016_SortInfo00 (FUN_00189AC0). The bits are live::sort's (save::SaveData::song_sort).

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>

namespace sif {

class Renderer;
class UiScreen;

class SortPopup {
public:
    // `mode`: 0 µ's (16 buttons), 1 Aqours and Saint Snow (18)
    void Open(UiScreen& ui, uint32_t bits, int mode);
    bool IsOpen() const { return open_; }
    // A key while open; false once it has closed (OK, or Back). Bits() holds the choice as it changes.
    bool Key(UiScreen& ui, SDL_Scancode key);
    uint32_t Bits() const { return bits_; }
    void Draw(Renderer& renderer, const UiScreen& ui) const;

private:
    void Apply(UiScreen& ui) const;
    int Cell() const;  // the focused grid cell: a button 0-17, 18 the check box, 19 the bottom row
    bool open_ = false;
    uint32_t bits_ = 0;
    int mode_ = 0, col_ = 0, row_ = 0;
    bool release_ = false;  // the bottom row's focus: Release All (true) or OK (+0x178 = 0 / 1)
};

// The list's bar at `bar` (a placed uip0016_SortInfo00): "Display by Default / Alphabetical Order", and the filter:
// None, Songs for Nine, Solo Songs, a subunit's logo, a member's icon, or "Other..." for two or more
void ApplySortInfo(UiScreen& ui, const std::string& bar, uint32_t bits, int mode);

}  // namespace sif
