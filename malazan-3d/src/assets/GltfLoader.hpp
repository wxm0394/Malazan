#pragma once

#include "assets/ProceduralTextures.hpp"
#include "core/Types.hpp"
#include "scene/ProceduralMesh.hpp"

#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace malazan3d {

struct GltfNode {
    int parent = -1;
    glm::vec3 translation{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 scale{1.0f};
    glm::mat4 base_local{1.0f};
    bool has_matrix = false;
};

struct GltfAnimationSampler {
    std::vector<float> times;
    std::vector<glm::vec4> values;
    bool step_interpolation = false;
};

struct GltfAnimationChannel {
    enum class Path : uint8_t { Translation = 0, Rotation = 1, Scale = 2 };
    int target_node = -1;
    Path path = Path::Translation;
    uint32_t sampler_index = 0;
};

struct GltfAnimationClip {
    std::string name;
    float duration = 0.0f;
    std::vector<GltfAnimationSampler> samplers;
    std::vector<GltfAnimationChannel> channels;
};

struct GltfSkeleton {
    std::vector<GltfNode> nodes;
    std::vector<int> joint_nodes;
    std::vector<glm::mat4> inverse_bind_matrices;
    std::vector<GltfAnimationClip> animations;
    glm::mat4 root_transform{1.0f};

    [[nodiscard]] bool has_skin() const { return !joint_nodes.empty(); }
    [[nodiscard]] bool has_animation() const { return !joint_nodes.empty() && !animations.empty(); }

    // Evaluates TRS keyframes at `time_sec` (looping) and fills GPU `SkinningUBO` joint matrices.
    void evaluate(float time_sec, SkinningUBO& out_ubo, size_t clip_index = 0) const;
};

struct GltfLoadResult {
    bool ok = false;
    std::string error;
    MeshData mesh;
    uint32_t primitive_count = 0;
    bool has_base_color_texture = false;
    TextureImageData base_color_texture;
    GltfSkeleton skeleton;
};

// Lightweight cross-platform glTF 2.0 (.glb binary & .gltf + .bin) loader.
// Extracts scene node hierarchy, positions, normals (auto-generated if omitted), UVs,
// vertex colors, indices (u8/u16/u32), PBR metallic-roughness factors, embedded/external
// PNG/JPEG baseColor textures, skeletal skins (JOINTS_0/WEIGHTS_0 + IBM), and TRS animations.
class GltfLoader {
public:
    static GltfLoadResult load_file(const std::filesystem::path& path);

    // Uniformly scales a static mesh to `target_height` meters and grounds its bottom center at `ground_anchor`.
    static void normalize_and_ground(MeshData& mesh, float target_height, const glm::vec3& ground_anchor);

    // Uniformly scales & grounds a full GltfLoadResult (uses skeleton.root_transform when skinned).
    static void normalize_and_ground(GltfLoadResult& asset, float target_height, const glm::vec3& ground_anchor);

    // Appends `src` geometry into `dst` with rebased index offsets.
    static void append_mesh(MeshData& dst, const MeshData& src);

    // Builds an in-memory 3-bone skinned + textured Malazan Arcane Sentinel with looping animation (--demo-rig).
    static GltfLoadResult build_demo_arcane_sentinel(const glm::vec3& ground_anchor);
};

} // namespace malazan3d
