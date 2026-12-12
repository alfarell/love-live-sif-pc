#pragma once
// A BMAR model on the GPU: one mesh per DRAW, textures from the model's own BMT archive or the sibling texture
// archive, skinned meshes posed on the CPU (8 influences, MTXP palette). Positions stay in the model's Z-up space.

#include <array>
#include <map>
#include <set>
#include <span>
#include <string>
#include <vector>

#include "engine/formats/bmar.h"
#include "engine/render/dynamics.h"
#include "engine/render/renderer.h"

namespace sif {

class Vfs;

class SceneModel {
public:
    // `path`: the model entry in the dump, e.g. "chr/c01/c01.pac/model.pac/mod_01_honoka". `more_textures`
    // (optional): one more folder whose texture archive is searched last, e.g. a costume model's own character
    // folder for the face and hair ("chr/c01/c01.pac/model.pac").
    // `shape_model` (optional): the model whose face meshes hold the blend shapes (a costume model's face mesh has
    // none; the member's own mod_NN_<name> has them, M18 U4).
    bool Load(Renderer& renderer, const Vfs& vfs, const std::string& path, std::string* error,
              const std::string& more_textures = {}, const std::string& shape_model = {});
    // Bind pose when `motion` is null. Face meshes also take the layers' blend-shape weights (ANMS; a shape no layer
    // sets is 0, and the last layer wins per shape). `shapes` (optional): (shape index, weight) set after the layers,
    // e.g. the mouth keys of a voice line (M18 U6).
    void Pose(Renderer& renderer, const bmar::Motion* motion, float frame);
    void Pose(Renderer& renderer, std::span<const bmar::Layer> layers,
              std::span<const std::pair<int, float>> shapes = {});
    // `by_texture` (optional): the material's texture file name -> a texture drawn instead (e.g. a stage's
    // screen placeholder "monitor_scrnrogo.tga" -> the streamed movie)
    void Draw(Renderer& renderer, const Mat4& placement,
              const std::map<std::string, const Texture*>* by_texture = nullptr) const;
    // UI: every textured mesh blended in the 2D pass; `to_clip` maps the model to clip space. Clip layers (the game
    // plays several per instance, e.g. an animation on layer 0 and the "switch" label clip on layer 1) apply their
    // node, visibility (ANVS) and material (ANMT: colour, UV offset) tracks; later layers win per node or material.
    // `hidden` (optional): node names hidden with their children, like the game's per-node visibility flag.
    // `textures` (optional): material name -> texture replacing the material's own (e.g. a song's cover); a node name
    // as the key replaces the texture of that node's meshes only, and wins over its material.
    // `uv_offsets` (optional): material name -> (U offset, V offset, U cut-off) set by code (e.g. a label atlas row, a
    // fill gauge); clip offsets win over the offset. `rgb`: multiplies every mesh's colour (a greyed instance).
    void DrawUi(Renderer& renderer, const Mat4& to_clip, float alpha, std::span<const bmar::Layer> clips = {},
                const std::set<std::string>* hidden = nullptr,
                const std::map<std::string, const Texture*>* textures = nullptr,
                const std::map<std::string, std::array<float, 3>>* uv_offsets = nullptr,
                const std::array<float, 3>& rgb = {1, 1, 1}) const;
    void Release(Renderer& renderer);
    const bmar::Model& Data() const { return model_; }
    // Where node `name` is after the last Pose, in the model's space (e.g. a member's "Bip001_Head" for a camera that
    // follows her); false if the model has no such node
    bool NodePosition(const std::string& name, Vec3& out) const;
    // After a Pose: turns node `name` and the nodes under it by `rotation` (model space, the upper 3x3 of the matrix)
    // about the node's own position. Only the node matrices change, so it moves unskinned meshes (e.g. the eyes' gaze,
    // M22), not skinned ones; false if the model has no such node
    bool RotateNode(const std::string& name, const Mat4& rotation);
    // The node's model-space matrix after the last Pose; false if the model has no such node
    bool NodeMatrix(const std::string& name, Mat4& out) const;
    // UI text boxes: the meshes whose material names no texture, in draw order, as (x0, y0, x1, y1) after their node
    // transform (a named texture missing from the dump, or a mask node named "*stencil*", does not make a text box)
    // `by_name`: every box at its "_textNN" number (ui_text's numbering) instead of the mesh order
    std::vector<std::array<float, 4>> TextBoxes(bool by_name = false) const;

private:
    struct Part {
        uint32_t node = 0;
        int texture = -1;  // index into textures_
        uint32_t material = 0;
        bool skinned = false;
        float bounds[4]{};  // x0, y0, x1, y1 of the vertices in node space (UI text boxes)
        GpuMesh gpu;
        std::vector<MeshVertex> bind, posed;              // skinned and face parts only keep these
        std::vector<std::array<uint16_t, 8>> bones;  // indices into the joined palette
        std::vector<std::array<float, 8>> weights;
        // face parts (M18 U4): per shape, per vertex (position offset, normal offset); the weights last applied
        uint32_t mesh = 0;
        std::vector<std::vector<std::array<float, 6>>> shapes;
        std::vector<float> shape_weights;
    };
    bool LoadShapes(Part& part, const bmar::Mesh& mesh, const bmar::Model& source, const std::string& path);

    std::vector<uint8_t> file_;  // the parsed model points into it
    bmar::Model model_;
    std::vector<Part> parts_;
    std::vector<Texture> textures_;
    std::vector<Mat4> world_, skin_;
    Dynamics dynamics_;  // the costume's _DM_ chains (empty for other models)
};

}
