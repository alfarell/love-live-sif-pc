#pragma once
// The loading screen's tips (M31 T4; eboot FUN_00262F20 the pick, FUN_00262DB0 the packs, FUN_00263750 the loader):
// common/common.pac/tips.pac/tips_data.bin, ll3::tips::s_tips_datas, rows of 0x1C bytes: the transition kind (int32,
// the screen code the loader is given; codes without a row use row 0) and 24 tip weights. A row whose first weight is
// 100 shows no tips. Tip index i shows ui/transition_tips/%03d_%02d.pac (i - 3, 1 for Aqours) as com_tips_pic_mu/aqNN_T
// with com_tips_num00_NN.

#include <array>
#include <cstdint>
#include <map>
#include <string>

#include "engine/fs/vfs.h"
#include "game/profile/profile.h"

namespace sif::tips {

struct Table {
    std::map<int, std::array<uint8_t, 24>> rows;  // kind -> weights
};
bool Load(const Vfs& vfs, Table& out, std::string* error = nullptr);

// What the loader remembers between picks (+0x328): each tip's recency, 50 when shown, less 10 a pick
struct Recency {
    std::array<int, 24> value{};
};
// A tip for `kind` (FUN_00262F20): -1 when the row shows none; else the weight index drawn at random (weight less its
// recency), 3 when nothing could be drawn. FUN_00262DB0 draws again on 16, yet shadPS4 showed tip 16 ("TIPS 14"), so
// the port keeps it (that loop's reading is open)
int Pick(const Table& table, int kind, Recency& recency, profile::XorShift128& random);
// The pack and picture of tip `index` for the group (0 µ's, 1 Aqours): ui/transition_tips/NNN_GG<lang>.pac
std::string Pack(int index, int group, const std::string& lang);
std::string Picture(int index, int group);  // com_tips_pic_muNN_T / com_tips_pic_aqNN_T
std::string Number(int index);              // com_tips_num00_NN
// The tip's line (FUN_00261E60 mode 5: message 0x141B + index; the port's 489 + index, e.g. "TIPS 14" = tip 16 = 505)
int Message(int index);

}  // namespace sif::tips
