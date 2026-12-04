// Costume materials and crafting (src/game/costume/costume.cpp) against the user's own dump.
#include <cstdio>
#include <random>
#include <string>

#include "engine/fs/vfs.h"
#include "engine/platform/os.h"
#include "game/costume/costume.h"
#include "game/dlc/dlc.h"
#include "game/save/save.h"

using namespace sif;

static int failures = 0;
static void Check(bool ok, const std::string& what) {
    if (!ok) {
        ++failures;
        std::printf("FAIL: %s\n", what.c_str());
    }
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: sif_costume_test <CUSA24620 dump>\n");
        return 2;
    }
    Vfs vfs;
    Check(vfs.Mount(os::PathFromUtf8(argv[1])), "mount");
    costume::Data data;
    std::string error;
    Check(costume::Load(vfs, data, &error), "load: " + error);
    Check(data.items.size() == 60, "60 items (rows 0 and 'max' left out): " + std::to_string(data.items.size()));
    const costume::Item* white = costume::FindItem(data, 1);
    Check(white && white->name[1] == "White thread" && white->type == 3, "item 1 White thread, a common thread");
    Check(white && costume::IconPath(*white) == "ui/ui_material_icon.pac/texture.pac/material_icon_yarn_com_001", "item 1 icon");
    std::vector<uint8_t> icon;
    Check(white && vfs.Read(costume::IconPath(*white), icon), "item 1 icon is in the dump");

    const costume::Recipe* live = costume::FindRecipe(data, 31);  // Bokura no LIVE Kimi to no LIFE
    Check(live && live->Craftable() && !live->StartsOwned() && live->needs.size() == 11 && live->needs[0] == std::pair{1, 30},
          "costume 31: craftable, 11 materials, 30 White thread first");
    const costume::Recipe* unity = costume::FindRecipe(data, 3);
    Check(unity && unity->StartsOwned() && !unity->Craftable(), "costume 3 School Unity: owned from the start");
    Check(data.drops[10].size() == 18 && data.drops[10][0].item == 1, "song 0010 drops 18 materials, White thread first");

    save::SaveData save;
    Check(costume::Owns(data, save, nullptr, 0) && costume::Owns(data, save, nullptr, 3), "uniform and School Unity owned");
    Check(!costume::Owns(data, save, nullptr, 31), "costume 31 not owned on a new save");
    dlc::Ownership addons;
    addons.addon_costumes.insert(31);
    Check(costume::Owns(data, save, &addons, 31), "costume 31 owned through its add-on");
    Check(live && !costume::Craft(*live, save), "no materials: no craft");
    if (live) {
        for (const auto& [item, amount] : live->needs) save.owned[{costume::kItemReward, item}] = amount + 1;
        Check(costume::Craft(*live, save) && costume::Owns(data, save, nullptr, 31), "craft costume 31");
        Check(costume::ItemCount(save, 1) == 1 && !costume::Craft(*live, save), "materials spent; made once");
    }
    // the material drop (M11 S6b, eboot FUN_000679a0)
    const costume::DropRules& rules = data.rules;
    Check(rules.count[0] == std::pair{5, 8} && rules.count[6] == std::pair{36, 40} && rules.difficulty[0] == 0.8f &&
              rules.difficulty[8] == 1.0f && rules.key_bonus == 1.2f,
          "s_CommonParam: 5-8 units at rank D .. 36-40 at SSS, difficulty factors 0.8 .. 1.0, key bonus 1.2");
    Check(rules.combine[0][0] == 1.5f && rules.combine[4][4] == 1.5f && rules.combine[0][4] == 1.0f,
          "s_itemCombineDatas: 1.5 when the costume type matches the song type");
    std::mt19937 random(1);
    const auto type_of = [&](int item) {
        const costume::Item* i = costume::FindItem(data, item);
        return i ? i->type : 0;
    };
    const auto units = [&](const costume::DropInput& in, int runs, int& lo, int& hi, bool& odd_keys, bool& common_yarn,
                           bool& group_yarn) {
        lo = 1 << 30, hi = 0, odd_keys = common_yarn = group_yarn = false;
        for (int i = 0; i < runs; ++i) {
            int n = 0;
            bool group = false, common = false;
            for (const auto& [item, amount] : costume::RollDrops(data, in, random, save)) {
                n += amount;
                odd_keys |= (type_of(item) == 1 || type_of(item) == 2) && amount % 2;
                common |= type_of(item) == 3;
                group |= type_of(item) >= 5 && type_of(item) % 2;
            }
            common_yarn |= common && group;  // a common yarn left although a group yarn dropped
            group_yarn |= group;
            lo = std::min(lo, n), hi = std::max(hi, n);
        }
    };
    int lo, hi;
    bool odd, common_left, group;
    units({10, 0, 4, 0, {}}, 300, lo, hi, odd, common_left, group);
    Check(lo >= 5 && hi <= 8, "rank D: 5-8 units per live: " + std::to_string(lo) + "-" + std::to_string(hi));
    units({10, 6, 4, 0, {}}, 300, lo, hi, odd, common_left, group);
    Check(lo >= 36 && hi <= 40, "rank SSS: 36-40 units: " + std::to_string(lo) + "-" + std::to_string(hi));
    units({10, 6, 4, 0, {{34, 100}, {28, 100}}}, 300, lo, hi, odd, common_left, group);
    Check(!odd && group && !common_left, "Lucky Key Charge 100%: keys come in twos; Converting Threads 100%: no common "
                                         "yarn left when a group yarn dropped");
    // Prepare's key material badge (M25 T2, FUN_001796B0): +4 same type, else +1 when the pair is favoured; +2 HR; skills
    const int song_type = data.song_type.count(10) ? data.song_type.at(10) : -1;
    const costume::Recipe *same = nullptr, *other = nullptr;
    for (const costume::Recipe& r : data.recipes) {
        if (!same && r.type == song_type) same = &r;
        if (!other && r.type != song_type && data.rules.combine[size_t(r.type)][size_t(song_type)] <= 1.0f) other = &r;
    }
    Check(same && other, "song 0010 has a costume of its type and one of a plain pair");
    if (same && other) {
        Check(costume::KeyMaterialUp(data, 10, same->dress, false, 0) == 4, "same type: +4");
        Check(costume::KeyMaterialUp(data, 10, same->dress, true, 3) == 9, "same type, HR card, 3 key skills: 9");
        Check(costume::KeyMaterialUp(data, 10, other->dress, false, 0) == 0, "plain pair: no badge");
        Check(costume::KeyMaterialCell(4) == 0 && costume::KeyMaterialCell(5) == 1 && costume::KeyMaterialCell(9) == 2,
              "badge cells 1-4, 5-8, 9+");
    }
    std::printf("%s\n", failures ? "costume_test FAILED" : "costume_test ok");
    return failures ? 1 : 0;
}
