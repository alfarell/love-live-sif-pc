#include "game/tips/tips.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

#include "engine/formats/blbn.h"

namespace sif::tips {

bool Load(const Vfs& vfs, Table& out, std::string* error) {
    std::vector<uint8_t> file;
    std::vector<blbn::Symbol> symbols;
    if (!vfs.Read("common/common.pac/tips.pac/tips_data.bin", file) || !blbn::Parse(file, symbols)) {
        if (error) *error = "tips_data.bin missing or unreadable";
        return false;
    }
    const blbn::Symbol* t = blbn::Find(symbols, "ll3::tips::s_tips_datas");
    if (!t) {
        if (error) *error = "no s_tips_datas";
        return false;
    }
    out.rows.clear();
    for (size_t at = 0; at + 0x1C <= t->data.size(); at += 0x1C) {
        int32_t kind = 0;
        std::memcpy(&kind, t->data.data() + at, 4);
        std::array<uint8_t, 24> w{};
        std::memcpy(w.data(), t->data.data() + at + 4, 24);
        out.rows.emplace(kind, w);
    }
    return !out.rows.empty();
}

int Pick(const Table& table, int kind, Recency& recency, profile::XorShift128& random) {
    auto it = table.rows.find(kind);
    if (it == table.rows.end()) it = table.rows.find(0);
    if (it == table.rows.end() || it->second[0] == 100) return -1;
    const std::array<uint8_t, 24>& w = it->second;
    // shortcut: weight 16 set to 100 when FUN_0000F3D0's list has a flagged entry (hypothesis: a running birthday event;
    // tip 16 is the birthday tip, shadPS4 M29 s15_play "TIPS 14") is left out
    {
        int total = 0;
        for (size_t i = 0; i < 24; ++i) {
            if (w[i]) total += int(w[i]) - recency.value[i];
        }
        int r = int(float(random.Next() >> 16) * (1.0f / 65536.0f) * float(total));
        int pick = 3;
        for (size_t i = 0; i < 24; ++i) {
            if (!w[i]) continue;
            const int d = std::max(0, int(w[i]) - recency.value[i]);
            if (r <= d) {
                pick = int(i);
                break;
            }
            r -= d;
        }
        recency.value[size_t(pick)] = 50;
        for (int& v : recency.value) v = std::max(v, 10) - 10;
        return pick;
    }
}

std::string Pack(int index, int group, const std::string& lang) {
    char s[64];
    std::snprintf(s, sizeof(s), "ui/transition_tips/%03d_%02d%s.pac", std::clamp(index, 3, 23) - 3, group == 1 ? 1 : 0,
                  lang.empty() ? "" : ("_" + lang).c_str());
    return s;
}

std::string Picture(int index, int group) {
    char s[32];
    std::snprintf(s, sizeof(s), "com_tips_pic_%s%02d_T", group == 1 ? "aq" : "mu", std::clamp(index, 3, 23) - 3);
    return s;
}

std::string Number(int index) {
    char s[32];
    std::snprintf(s, sizeof(s), "com_tips_num00_%02d", std::clamp(index, 3, 23) - 3);
    return s;
}

int Message(int index) { return 489 + std::clamp(index, 3, 23); }

}  // namespace sif::tips
