// BMAR model/motion reader checks against the user's CUSA24620 dump (first argument). Expected counts come from
// tools/bmar_dump.py on the same files (M2/M5).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "engine/formats/bmar.h"
#include "engine/formats/bscm.h"
#include "engine/formats/dyns.h"
#include "engine/fs/vfs.h"
#include "engine/render/back_mesh.h"
#include "engine/render/dynamics.h"
#include "engine/render/leg_mesh.h"
#include "engine/render/tie_mesh.h"
#include "engine/platform/os.h"

using namespace sif;

static int failures = 0;
static void Check(bool ok, const std::string& what) {
    if (!ok) {
        ++failures;
        std::fprintf(stderr, "FAIL %s\n", what.c_str());
    }
}

// largest |world(node) x inverse bind - identity| over the palette
static float PaletteError(const bmar::Model& m, const std::vector<Mat4>& world) {
    float worst = 0;
    for (const bmar::PaletteEntry& e : m.palette) {
        const Mat4 p = world[e.node] * e.inverse_bind;
        for (int r = 0; r < 4; ++r) {
            for (int c = 0; c < 4; ++c) worst = std::max(worst, std::abs(p(r, c) - (r == c ? 1.0f : 0.0f)));
        }
    }
    return worst;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: sif_bmar_test <CUSA24620 dump>\n");
        return 2;
    }
    Vfs vfs;
    Check(vfs.Mount(os::PathFromUtf8(argv[1])), "mount");
    std::string error;
    std::vector<uint8_t> file;

    bmar::Model honoka;
    Check(vfs.Read("chr/c01/c01.pac/model.pac/mod_01_honoka", file, &error) && bmar::Parse(file, honoka, &error),
          "parse mod_01_honoka: " + error);
    Check(honoka.nodes.size() == 218 && honoka.meshes.size() == 11 && honoka.draws.size() == 11 &&
              honoka.materials.size() == 6 && honoka.palette.size() == 114,
          "mod_01_honoka: 218 nodes, 11 meshes, 11 draws, 6 materials, 114 palette entries");
    Check(honoka.textures.size() == 46 && honoka.textures[0].name == "Honoka_face_default", "embedded BMT: 46 textures");
    // M18 U4: the face mesh's blend shapes (MESH +0x20 / +0x60) and its texel attribute; a facial clip's ANMS weights
    const auto face = std::find_if(honoka.meshes.begin(), honoka.meshes.end(), [](const bmar::Mesh& m) { return m.name == "Honoka_face"; });
    Check(face != honoka.meshes.end() && face->shapes.size() == 46 && face->shapes[1] == "Honoka_face_a" &&
              face->shapes[10] == "Honoka_face_eye_Blink" && face->layout.shape_uv == 44,
          "face: 46 shapes, a at 1, eye_Blink at 10, texel attribute at byte 44");
    std::vector<uint8_t> blink_file;
    bmar::Motion blink;
    Check(vfs.Read("chr/c01/c01.pac/motion.pac/mot_01_honoka_facial_100_blink", blink_file, &error) &&
              bmar::ParseMotion(blink_file, blink, &error),
          "parse facial clip: " + error);
    Check(blink.shapes.size() == 1 && blink.shapes[0].name == "Honoka_face" && blink.shapes[0].type == 10 &&
              blink.frames == 10 && std::abs(bmar::SampleKeys(blink.shapes[0].keys, 4)[0] - 1.0f) < 1e-4f &&
              std::abs(bmar::SampleKeys(blink.shapes[0].keys, 10)[0]) < 1e-4f,
          "blink: shape 10, weight 1 at frame 4, 0 at frame 10");
    std::vector<Mat4> world;
    bmar::Pose(honoka, nullptr, 0, world);
    const float bind_error = PaletteError(honoka, world);
    Check(bind_error < 1e-3f, "bind pose: palette = identity (error " + std::to_string(bind_error) + ")");

    // M32 T3: a mesh's bone indices address the MTXP chunk its 20-byte record names. Umi's Blazer's Hat jacket uses
    // the second palette (238 + 87 entries); with the first its sleeves followed skirt strands and stayed in the T-pose
    bmar::Model umi;
    Check(vfs.Read("chr/c04/d010/d010.pac/mod_04_umi_010_blazers.mdl", file, &error) && bmar::Parse(file, umi, &error),
          "parse mod_04_umi_010_blazers: " + error);
    const auto tops = std::find_if(umi.meshes.begin(), umi.meshes.end(), [](const bmar::Mesh& m) { return m.name == "c04_Umi_blazers_topsA"; });
    const auto btms = std::find_if(umi.meshes.begin(), umi.meshes.end(), [](const bmar::Mesh& m) { return m.name == "c04_Umi_blazers_btmsA"; });
    Check(umi.palette.size() == 325 && tops != umi.meshes.end() && tops->palette_base == 238 && btms != umi.meshes.end() &&
              btms->palette_base == 0,
          "umi d010: topsA uses palette 1 (base 238), btmsA palette 0");
    if (tops != umi.meshes.end() && tops->palette_base < umi.palette.size()) {  // each sleeve vertex' first bone: arm, shoulder or hand
        const bmar::VertexLayout& l = tops->layout;
        int arm = 0, total = 0;
        for (uint32_t v = 0; v < tops->vertex_count; ++v) {
            const uint8_t* s = tops->vertices.data() + size_t(v) * tops->stride;
            float x;
            std::memcpy(&x, s + l.position, 4);
            if (std::abs(x) < 0.3f) continue;  // the sleeves, held out in the bind T-pose
            const std::string& n = umi.nodes[umi.palette[tops->palette_base + s[l.skin + 16]].node].name;
            ++total;
            arm += n.find("arm") != std::string::npos || n.find("Arm") != std::string::npos || n.find("kata") != std::string::npos ||
                   n.find("hand") != std::string::npos;
        }
        Check(total > 0 && arm == total, "umi d010 sleeves skin to arm bones (" + std::to_string(arm) + "/" + std::to_string(total) + ")");
    }

    // M32 T3: costume dynamics. Umi's China Girl sleeve ribbons (type 4): the long strands' records set frame 0 (world
    // gravity, force 0.007), the short ones keep the group's frame 1 (force 0.02); joint 1 of the long strand overrides
    // its frame (1) and P+0xC (0.6). The PS4 hangs them (work/m32/shad2/china_c.png)
    std::vector<dyns::Entry> dyn;
    Check(vfs.Read("chr/c04/d006/d006.pac/dynamics.dyns/dynamics_data_c04_umi_d006.bin", file, &error) &&
              dyns::Parse(file, dyn, &error),
          "parse dynamics_data_c04_umi_d006: " + error);
    const auto ribbon = std::find_if(dyn.begin(), dyn.end(), [](const dyns::Entry& e) { return e.name == "tops_ribbon_L"; });
    Check(dyn.size() == 8 && ribbon != dyn.end() && ribbon->type == 4 && ribbon->strands.size() == 4 &&
              ribbon->strands[2].size() == 7 && ribbon->strands[2][0].node == "_06_china_bon_tops_ribbon_L_DM_02_00_start",
          "d006 dynamics: 8 entries, tops_ribbon_L type 4 with 4 strands, strand 2 has 7 joints");
    if (ribbon != dyn.end() && ribbon->strands.size() == 4 && ribbon->strands[2].size() == 7) {
        const dyns::Params& start = ribbon->strands[2][0].p;
        const dyns::Params& second = ribbon->strands[2][1].p;
        const dyns::Params& short_one = ribbon->strands[0][0].p;
        Check(dyns::Frame(start) == 0 && std::abs(dyns::Force(start) - 0.007f) < 1e-6f && dyns::Frame(second) == 1 &&
                  std::abs(dyns::F(second, 0xC) - 0.6f) < 1e-6f && dyns::Frame(short_one) == 1 &&
                  std::abs(dyns::Force(short_one) - 0.02f) < 1e-6f && dyns::ReferenceBone(short_one) == 2,
              "d006 ribbon merge: long strand frame 0 force 0.007, its joint 1 frame 1 P+0xC 0.6, short strand frame 1 force 0.02");
    }

    // M33 T4: collision shapes. Umi's Blazer's Hat has 13 (the mantle capsule on Bip001_Spine aimed at Spine1, slot 16),
    // her own pack the hair's (c04_head, an ellipsoid on Bip001_Head, slot 7); the coat tails name slots 33 and 35
    std::vector<dyns::Hit> hits;
    std::vector<pac::ArcEntry> listing;
    std::string hit_file;
    if (vfs.List("chr/c04/d010/d010.pac/dynamics.dyns", listing)) {
        for (const pac::ArcEntry& e : listing) {
            if (e.name.starts_with("collision_data")) hit_file = "chr/c04/d010/d010.pac/dynamics.dyns/" + e.name;
        }
    }
    Check(!hit_file.empty() && vfs.Read(hit_file, file, &error) && dyns::ParseHits(file, hits, &error),
          "parse d010 collision_data (" + hit_file + "): " + error);
    Check(hits.size() == 13 && hits[0].name == "c04_ex_hmant" && hits[0].slot == 16 && hits[0].type == 0x200 &&
              hits[0].bone == "Bip001_Spine" && hits[0].bone_b == "Bip001_Spine1" && hits[0].f.size() == 22 &&
              std::abs(hits[0].f[5] - 0.2f) < 1e-6f,
          "d010 hits: 13, c04_ex_hmant slot 16 type 0x200 on Bip001_Spine aimed at Spine1, radius 0.2");
    std::vector<dyns::Hit> own;
    hit_file.clear();
    if (vfs.List("chr/c04/c04.pac/dynamics.pac", listing)) {
        for (const pac::ArcEntry& e : listing) {
            if (e.name.starts_with("collision_data")) hit_file = "chr/c04/c04.pac/dynamics.pac/" + e.name;
        }
    }
    Check(!hit_file.empty() && vfs.Read(hit_file, file, &error) && dyns::ParseHits(file, own, &error),
          "parse c04 collision_data (" + hit_file + "): " + error);
    const auto head = std::find_if(own.begin(), own.end(), [](const dyns::Hit& h) { return h.name == "c04_head"; });
    Check(head != own.end() && head->slot == 7 && head->type == 0x100 && head->bone == "Bip001_Head" &&
              head->f.size() == 8 && std::abs(head->f[7] - 0.14f) < 1e-6f,
          "c04 hits: c04_head slot 7, an ellipsoid on Bip001_Head, semi-axis x (+0x1C) 0.14");
    // the back (0x301) on Umi's bind pose: 15 points behind her spine (she faces -Y), and a joint just inside the
    // sheet goes back onto it, at most min(radius, 5 cm)
    const auto back_hit = std::find_if(own.begin(), own.end(), [](const dyns::Hit& h) { return h.type == 0x301; });
    BackMesh back;
    std::vector<Mat4> umi_world;
    bmar::Pose(umi, nullptr, 0, umi_world);
    Check(back_hit != own.end() && back.Build(umi, back_hit->f, back_hit->slot), "c04 back (0x301) builds on Umi d010");
    back.Update(umi_world);
    const auto node_y = [&](const char* name) {
        for (size_t i = 0; i < umi.nodes.size(); ++i) {
            if (umi.nodes[i].name == name) return umi_world[i](1, 3);
        }
        return 0.0f;
    };
    // Umi's own hair (c04) settled on her still bind pose with her own shapes keeps its modelled shape: the head and
    // face ellipsoids (semi-axes x = +0x1C, z = +0x14) must not hold the side hair out (M33 T7g)
    {
        std::vector<pac::ArcEntry> files;
        std::vector<dyns::Entry> hair;
        Check(vfs.List("chr/c04/c04.pac/dynamics.pac", files), "list c04 dynamics.pac");
        for (const pac::ArcEntry& e : files) {
            std::vector<uint8_t> data;
            if (e.name.starts_with("dynamics_data") && vfs.Read("chr/c04/c04.pac/dynamics.pac/" + e.name, data, &error)) {
                Check(dyns::Parse(data, hair, &error), "parse " + e.name + ": " + error);
            }
        }
        Dynamics dyn;
        dyn.Build(umi, hair, umi_world);
        dyn.AddHits(umi, own);
        std::vector<Mat4> settled = umi_world;
        dyn.Step(settled);
        float worst = 0;
        for (size_t i = 0; i < umi.nodes.size(); ++i) {
            if (umi.nodes[i].name.find("_hairS_") == std::string::npos) continue;
            const Vec3 d{settled[i](0, 3) - umi_world[i](0, 3), settled[i](1, 3) - umi_world[i](1, 3), settled[i](2, 3) - umi_world[i](2, 3)};
            worst = std::max(worst, std::sqrt(Dot(d, d)));
        }
        Check(!hair.empty() && worst < 0.01f, "c04 side hair settles within 1 cm of its shape (" + std::to_string(worst) + ")");
    }
    // the legs (0x500) of d010 on Umi's bind pose: a point between her thighs goes out of the left leg, and her
    // blazer skirt settled with all her shapes keeps its shape (M33 T7i)
    {
        const auto legs_hit = std::find_if(hits.begin(), hits.end(), [](const dyns::Hit& h) { return h.type == 0x500; });
        LegMesh legs;
        Check(legs_hit != hits.end() && legs.Build(umi, legs_hit->f, legs_hit->slot), "d010 legs (0x500) build on Umi");
        legs.Update(umi_world);
        const auto at = [&](const char* name) {
            for (size_t i = 0; i < umi.nodes.size(); ++i) {
                if (umi.nodes[i].name == name) return Vec3{umi_world[i](0, 3), umi_world[i](1, 3), umi_world[i](2, 3)};
            }
            return Vec3{};
        };
        const Vec3 up = at("Bip001_LeftUpLeg"), knee = at("Bip001_LeftLeg");
        const std::vector<Vec3>& lp = legs.Points();
        // the record's radii: 0.11 at the hip, 0.16 at the knee (a cone that keeps the skirt's hem out)
        const Vec3 mid{(up.x + knee.x) / 2, (up.y + knee.y) / 2, (up.z + knee.z) / 2};
        Vec3 in = mid, out{mid.x + 0.3f, mid.y, mid.z};
        legs.Collide(in, 1, 0, mid, 1);
        legs.Collide(out, 1, 0, mid, 1);
        const Vec3 moved = in - mid;
        Check(lp.size() == 10 && std::abs(lp[4].x) < 0.01f && lp[0].y > up.y && lp[5].y < up.y &&
                  std::sqrt(Dot(moved, moved)) > 0.08f && out.x == mid.x + 0.3f,
              "d010 legs: sheets behind and before the thighs, a point inside the left thigh goes out, one 30 cm out stays");
        std::vector<dyns::Entry> blazer_dyn;
        std::vector<uint8_t> data;
        Check(vfs.Read("chr/c04/d010/d010.pac/dynamics.dyns/dynamics_data_c04_umi_d010.bin", data, &error) &&
                  dyns::Parse(data, blazer_dyn, &error),
              "parse d010 dynamics");
        std::vector<dyns::Hit> all = own;
        all.insert(all.end(), hits.begin(), hits.end());
        Dynamics dyn;
        dyn.Build(umi, blazer_dyn, umi_world);
        dyn.AddHits(umi, all);
        std::vector<Mat4> settled = umi_world;
        dyn.Step(settled);
        float worst = 0;
        for (size_t i = 0; i < umi.nodes.size(); ++i) {
            if (umi.nodes[i].name.find("skirt") == std::string::npos) continue;
            const Vec3 d{settled[i](0, 3) - umi_world[i](0, 3), settled[i](1, 3) - umi_world[i](1, 3), settled[i](2, 3) - umi_world[i](2, 3)};
            worst = std::max(worst, std::sqrt(Dot(d, d)));
        }
        Check(worst < 0.01f, "d010 skirt settles within 1 cm of its shape with all her shapes (" + std::to_string(worst) + ")");
        // the hip (type 6, slot 33): a joint at Hips goes out to the hip's section there (radii 0.165 x 0.125)
        Dynamics hip_only;
        hip_only.Build(umi, blazer_dyn, umi_world);
        const auto hip_hit = std::find_if(hits.begin(), hits.end(), [](const dyns::Hit& h) { return h.type == 6; });
        Check(hip_hit != hits.end(), "d010 has a hip (type 6)");
        const size_t before = hip_only.Shapes();
        hip_only.AddHits(umi, {*hip_hit});
        Check(hip_only.Shapes() == before + 1, "the hip builds on Umi");
        // the 48-byte family and the waist (M33 T7n) on the loader's bones: d010's waist_top / waist_back (9, Hips),
        // skirt_top (0x1B, Spine) and waist (0xA, Hips, with the thighs) all build, named aim bone or none
        int family = 0;
        size_t family_before = hip_only.Shapes();
        for (const dyns::Hit& h : hits) {
            if (h.type != 9 && h.type != 0xA && h.type != 0x1B) continue;
            ++family;
            hip_only.AddHits(umi, {h});
        }
        Check(family == 4 && hip_only.Shapes() == family_before + 4, "d010 waist_top, waist_back, skirt_top and waist build (" +
                                                                         std::to_string(hip_only.Shapes() - family_before) + ")");
        // the ground (M33 T7n): default_ground at slot 31 from the build; a pack's own ground (type 0) replaces it, and
        // so does any other shape in slot 31. Her feet stand on model z = 0, the floor the ground's height counts from
        Dynamics ground;
        ground.Build(umi, blazer_dyn, umi_world);
        const size_t with_default = ground.Shapes();
        dyns::Hit own_ground;
        own_ground.slot = 31, own_ground.type = 0, own_ground.f = {0.1f};
        ground.AddHits(umi, {own_ground});
        const size_t replaced = ground.Shapes();
        dyns::Hit other = *hip_hit;
        other.slot = 31;
        ground.AddHits(umi, {other});
        const Vec3 toe = at("Bip001_L_Toe0"), foot = at("Bip001_LeftFoot");
        Check(with_default >= 1 && replaced == with_default && ground.Shapes() == with_default && std::abs(toe.z) < 0.05f &&
                  foot.z > 0 && foot.z < 0.15f,
              "ground: default at slot 31, a pack's slot 31 replaces it; her toes at z 0 (" + std::to_string(toe.z) +
                  "), ankle " + std::to_string(foot.z));
        // the tie (0x400, slot 32): a sheet of 4 points on Spine1 and Spine in front of her chest (she faces -Y); a
        // joint 2 cm behind it goes onto it, one 2 cm before it stays; her chest ribbon stays within 2 cm of its shape
        // (without the tie it sinks 6.5 cm into her chest)
        const auto tie_hit = std::find_if(hits.begin(), hits.end(), [](const dyns::Hit& h) { return h.type == 0x400; });
        TieMesh tie;
        Check(tie_hit != hits.end() && tie.Build(umi, *tie_hit), "d010 tie (0x400) builds on Umi");
        tie.Update(umi_world);
        const std::vector<Vec3>& tp = tie.Points();
        const Vec3 chest = at("Bip001_Spine1");
        const Vec3 c{(tp[0].x + tp[1].x + tp[2].x) / 3, (tp[0].y + tp[1].y + tp[2].y) / 3, (tp[0].z + tp[1].z + tp[2].z) / 3};
        Vec3 behind{c.x, c.y + 0.02f, c.z}, ahead{c.x, c.y - 0.02f, c.z};
        tie.Collide(behind, 0.05f, c, 1);
        tie.Collide(ahead, 0.05f, c, 1);
        const Vec3 n = Normalize(Cross(tp[2] - tp[0], tp[1] - tp[0]));
        Check(tp.size() == 4 && c.y < chest.y && std::abs(Dot(behind - tp[0], n)) < 0.001f && ahead.y == c.y - 0.02f,
              "d010 tie: 4 points before her chest, 2 cm behind goes onto the sheet, 2 cm before stays");
        float shifted = 0;
        for (size_t i = 0; i < umi.nodes.size(); ++i) {
            const std::string& n = umi.nodes[i].name;
            if (n.find("_DM_") == std::string::npos || (n.find("ribbon") == std::string::npos && n.find("tie") == std::string::npos)) continue;
            const Vec3 d{settled[i](0, 3) - umi_world[i](0, 3), settled[i](1, 3) - umi_world[i](1, 3), settled[i](2, 3) - umi_world[i](2, 3)};
            shifted = std::max(shifted, std::sqrt(Dot(d, d)));
        }
        Check(shifted < 0.02f, "d010 ribbons and tie settle within 2 cm of their shape (" + std::to_string(shifted) + ")");
        // M33 T7m: the front tie of d056 (0x401 left, slot 47), built on Umi's skeleton. Her bind pose holds the arm out
        // to the side, behind the sheet, so its fourth point is point 0 mirrored in z (a V on her chest); with the
        // forearm straight ahead of her shoulder it follows the arm, in front; raised straight up along Spine1 it is
        // the mirror again, and the lower corner takes the centre line's z
        std::vector<dyns::Hit> d056;
        hit_file.clear();
        if (vfs.List("chr/c04/d056/d056.pac/dynamics.dyns", listing)) {
            for (const pac::ArcEntry& e : listing) {
                if (e.name.starts_with("collision_data")) hit_file = "chr/c04/d056/d056.pac/dynamics.dyns/" + e.name;
            }
        }
        Check(!hit_file.empty() && vfs.Read(hit_file, file, &error) && dyns::ParseHits(file, d056, &error),
              "parse d056 collision_data: " + error);
        const auto front = std::find_if(d056.begin(), d056.end(), [](const dyns::Hit& h) { return h.type == 0x401; });
        TieMesh arm_tie;
        Check(front != d056.end() && front->slot == 47 && arm_tie.Build(umi, *front), "d056 tie_front_l (0x401, slot 47) builds on Umi");
        size_t upper = 0, fore = 0, spine1 = 0;
        for (size_t i = 0; i < umi.nodes.size(); ++i) {
            const std::string& n = umi.nodes[i].name;
            if (n == "Bip001_LeftArm") upper = i;
            if (n == "Bip001_LeftForeArm") fore = i;
            if (n == "Bip001_Spine1") spine1 = i;
        }
        const auto column = [&](int c) { return Normalize({umi_world[spine1](0, c), umi_world[spine1](1, c), umi_world[spine1](2, c)}); };
        const auto with_fore = [&](Vec3 dir) {  // the forearm 25 cm from the upper arm along dir
            std::vector<Mat4> w = umi_world;
            w[fore](0, 3) = umi_world[upper](0, 3) + dir.x * 0.25f, w[fore](1, 3) = umi_world[upper](1, 3) + dir.y * 0.25f,
            w[fore](2, 3) = umi_world[upper](2, 3) + dir.z * 0.25f;
            arm_tie.Update(w);
            return arm_tie.Points();
        };
        const auto near = [](Vec3 a, Vec3 b) { const Vec3 d = a - b; return Dot(d, d) < 1e-8f; };
        const Vec3 mirror = TransformPoint(umi_world[spine1], {front->f[7], front->f[8], -front->f[6]});
        const Vec3 corner = TransformPoint(umi_world[spine1], {front->f[16], front->f[17], front->f[9]});
        arm_tie.Update(umi_world);
        const std::vector<Vec3> rest = arm_tie.Points();
        const std::vector<Vec3> forward = with_fore(column(1));  // Spine1's Y is her front (-Y in the model)
        const std::vector<Vec3> raised = with_fore(column(0));
        Check(rest.size() == 4 && near(rest[3], mirror) && forward.size() == 4 && !near(forward[3], mirror) && forward[3].y < rest[2].y &&
                  raised.size() == 4 && near(raised[3], mirror) && near(raised[1], corner),
              "d056 tie_front_l: point 3 is point 0 mirrored at rest and raised, before her chest with the arm ahead; raised, "
              "point 1 takes point 2's z");
    }
    const std::vector<Vec3>& pts = back.Points();
    Check(pts.size() == 15 && pts[6].y > node_y("Bip001_Spine1") && pts[10].y > node_y("Bip001_Spine") &&
              pts[11].y > node_y("Bip001_Spine"),
          "c04 back: 15 points, 6 behind Spine1, 10 / 11 behind Spine");
    const Vec3 a = pts[6], b = pts[0], c = pts[3];  // face (6, 0, 3); its normal (C - B) x (B - A) points out
    const Vec3 mid{(a.x + b.x + c.x) / 3, (a.y + b.y + c.y) / 3, (a.z + b.z + c.z) / 3};
    const Vec3 n = Normalize(Cross(c - b, b - a));
    Check(n.y > 0.5f, "c04 back: face (6, 0, 3) faces back");
    Vec3 inside{mid.x - n.x * 0.03f, mid.y - n.y * 0.03f, mid.z - n.z * 0.03f}, outside{mid.x + n.x * 0.03f, mid.y + n.y * 0.03f, mid.z + n.z * 0.03f};
    const Vec3 out0 = outside;
    back.Collide(inside, 0.05f, mid, 1.0f);
    back.Collide(outside, 0.05f, mid, 1.0f);
    Check(std::abs(Dot(inside - mid, n)) < 1e-3f && Dot(outside - out0, outside - out0) == 0,
          "c04 back: 3 cm inside goes onto the face, 3 cm outside stays");
    std::vector<dyns::Entry> blazer;
    Check(vfs.Read("chr/c04/d010/d010.pac/dynamics.dyns/dynamics_data_c04_umi_d010.bin", file, &error) &&
              dyns::Parse(file, blazer, &error),
          "parse dynamics_data_c04_umi_d010: " + error);
    const auto tails = std::find_if(blazer.begin(), blazer.end(), [](const dyns::Entry& e) { return e.name == "btm_skirtA"; });
    int hip = 0, legs = 0, joints = 0;
    if (tails != blazer.end()) {
        for (const auto& strand : tails->strands) {
            for (const dyns::Joint& j : strand) ++joints, hip += j.p[0xC0 + 33] != 0, legs += j.p[0xC0 + 35] != 0;
        }
    }
    Check(joints == 24 && hip == 17 && legs == 9, "d010 btm_skirtA: 17 of its 24 joints test slot 33 (hip), 9 slot 35 (legs)");

    // M33 T5: type 7, the coat tails' own surface at slot 41 (the left ribbon tests it), a 6 x 4 grid of skirtA nodes
    const auto surface = std::find_if(blazer.begin(), blazer.end(), [](const dyns::Entry& e) { return e.name == "skirtA_hit_L"; });
    Check(surface != blazer.end() && surface->type == 7 && surface->slot == 41 && surface->grid.size() == 6 &&
              surface->grid[0].size() == 4 && surface->grid[0][0] == "_10_blazers_bon_btm_skirtA_DM_01_02" &&
              std::abs(surface->offset[0] + 0.035f) < 1e-6f && std::abs(surface->offset[3] + 0.035f) < 1e-6f,
          "d010 skirtA_hit_L: type 7, slot 41, 6 x 4 grid from skirtA_DM_01_02, offsets -0.035");

    // M33 T7a: chain types 1 and 9. Umi's Maid in Wonderland (d029): the hood's animal ears (type 1, built as type 4)
    // and the sleeves (type 9, built as 0x101) now have strands of named joints
    std::vector<dyns::Entry> maid;
    Check(vfs.Read("chr/c04/d029/d029.pac/dynamics.dyns/dynamics_data_c04_umi_d029.bin", file, &error) &&
              dyns::Parse(file, maid, &error),
          "parse dynamics_data_c04_umi_d029: " + error);
    const auto ears = std::find_if(maid.begin(), maid.end(), [](const dyns::Entry& e) { return e.name == "head_acce_ear"; });
    const auto sleeve = std::find_if(maid.begin(), maid.end(), [](const dyns::Entry& e) { return e.name == "top_sleeve_L"; });
    Check(ears != maid.end() && ears->type == 1 && ears->strands.size() == 2 && ears->strands[0].size() >= 2 &&
              ears->strands[0][0].node == "_29_maid_bon_acce_ear_L_DM_01_00_start" && sleeve != maid.end() &&
              sleeve->type == 9 && sleeve->strands.size() == 9 && sleeve->strands[0].size() >= 2 &&
              sleeve->strands[0][0].node == "_29_maid_bon_top_sleeve_L_DM_01_00_start",
          "d029: head_acce_ear (type 1) has 2 strands from acce_ear_L_DM_01, top_sleeve_L (type 9) 9 from top_sleeve_L_DM_01");

    std::vector<uint8_t> mot_file;
    bmar::Motion dance;
    Check(vfs.Read("live/0010/c01_0010.pac/mot_01_honoka_0010_borarara", mot_file, &error) &&
              bmar::ParseMotion(mot_file, dance, &error),
          "parse dance motion: " + error);
    Check(dance.tracks.size() == 83 && dance.fps == 60 && dance.frames == 9060, "dance: 83 tracks, 9060 frames at 60 fps");
    bmar::Pose(honoka, &dance, 1800, world);
    Check(PaletteError(honoka, world) > 0.1f, "frame 1800 moves the skeleton");

    bmar::Model stage;
    Check(vfs.Read("stage/st017.pac/model.pac/017_livehall.bmarc", file, &error) && bmar::Parse(file, stage, &error),
          "parse 017_livehall: " + error);
    Check(stage.nodes.size() == 98 && stage.meshes.size() == 66 && stage.materials.size() == 35 && stage.palette.empty(),
          "017_livehall: 98 nodes, 66 meshes, 35 materials, no skin");
    // a stage loop layered over the bind pose moves its node (floor light pillar, up to 0.78 m in yukalight_A1)
    std::vector<uint8_t> loop_file;
    bmar::Motion loop;
    Check(vfs.Read("stage/st017.pac/motion.pac/017_yukalight_A1.bmarc", loop_file, &error) &&
              bmar::ParseMotion(loop_file, loop, &error) && loop.frames == 120,
          "parse yukalight_A1 loop: " + error);
    size_t pillar = 0;
    while (pillar < stage.nodes.size() && stage.nodes[pillar].name != "Cylinder004") ++pillar;
    std::vector<Mat4> bind_world, moved;
    bmar::Pose(stage, nullptr, 0, bind_world);
    float most = 0;
    for (float f = 0; f < loop.frames; f += 10) {
        const bmar::Layer layer{&loop, f};
        bmar::Pose(stage, std::span<const bmar::Layer>(&layer, 1), moved);
        if (pillar < moved.size()) most = std::max(most, std::abs(moved[pillar](2, 3) - bind_world[pillar](2, 3)));
    }
    Check(pillar < stage.nodes.size() && most > 0.3f, "yukalight_A1 lifts Cylinder004 (" + std::to_string(most) + " m)");

    // song 0010 camera: BSCM keys (Y-up) and the BMAR look-at node (Z-up) must agree through ViewMatrix
    const std::string cam = "live/0010/0010.pac/scene.pac/camera_anim_0010_00_main";
    std::vector<uint8_t> cam_file, interest_file;
    bscm::Camera camera;
    bmar::Model interest_model;
    bmar::Motion interest_motion;
    Check(vfs.Read(cam + ".bscam", cam_file, &error) && bscm::Parse(cam_file, camera, &error), "parse bscam: " + error);
    Check(vfs.Read(cam + ".bmarc", interest_file, &error) && bmar::Parse(interest_file, interest_model, &error) &&
              bmar::ParseMotion(interest_file, interest_motion, &error),
          "parse camera bmarc: " + error);
    Check(camera.frames == 9060 && camera.position.size() == 9060 && camera.fov.size() == 9060, "bscam: 9060 keys");
    const bscm::Pose p0 = bscm::Sample(camera, 0);
    Check(std::abs(p0.position.z - 11.048f) < 1e-3f && std::abs(p0.fov_deg - 30.169f) < 1e-2f, "bscam frame 0: z 11.05, fov 30.17");
    for (float frame : {0.0f, 1311.0f, 4500.0f, 8000.0f}) {
        bmar::Pose(interest_model, &interest_motion, frame, world);
        const Mat4& w = world.back();  // Camera_Interest, the last node
        const Vec3 v = TransformPoint(bscm::ViewMatrix(bscm::Sample(camera, frame)), {w(0, 3), w(1, 3), w(2, 3)});
        const float off_axis = std::sqrt(v.x * v.x + v.y * v.y) / std::max(1e-6f, -v.z);
        Check(v.z < 0 && off_axis < 0.01f, "camera looks at Camera_Interest at frame " + std::to_string(int(frame)));
    }

    // UI clip with material (ANMT) and visibility (ANVS) tracks: the top menu's list part, clip a004 (15 frames)
    std::vector<uint8_t> clip_file;
    bmar::Motion clip;
    Check(vfs.Read("ui2/10_top_menu_en.pac/uip0004_MenuList00.pac/animation.pac/uip0004_MenuList00_a004.bmarc",
                   clip_file, &error) && bmar::ParseMotion(clip_file, clip, &error),
          "parse top menu clip: " + error);
    Check(clip.frames == 15 && clip.materials.size() == 4 && clip.visibility.size() == 8, "clip a004: 4 material, 8 visibility channels");
    if (clip.materials.size() == 4 && clip.visibility.size() == 8) {
        const bmar::PropertyTrack& banner = clip.materials[0];  // colour 0 -> 255 over frames 0-15
        Check(banner.name == "top_mode_main_banner00" && banner.type == 6 && bmar::SampleKeys(banner.keys, 15)[0] == 255 &&
                  std::abs(bmar::SampleKeys(banner.keys, 12.5f)[0] - 127.5f) < 1,
              "ANMT colour track: linear 0 -> 255");
        const bmar::PropertyTrack& icon = clip.visibility[0];  // shown, then hidden from frame 15 (step keys)
        Check(icon.name == "menu_icon00" && icon.type == 11 && bmar::SampleKeys(icon.keys, 14.9f)[0] == 1 &&
                  bmar::SampleKeys(icon.keys, 15)[0] == 0,
              "ANVS visibility track: step 1 -> 0 at frame 15");
    }

    Check(bmar::HalfToFloat(0x3C00) == 1.0f && bmar::HalfToFloat(0xC000) == -2.0f && bmar::HalfToFloat(0x3555) > 0.333f,
          "half floats");
    std::printf("%s\n", failures ? "bmar_test FAILED" : "bmar_test ok");
    return failures ? 1 : 0;
}
