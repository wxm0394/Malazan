#pragma once

#include "assets/ProceduralTextures.hpp"
#include "core/Types.hpp"
#include "scene/ProceduralMesh.hpp"

#include <glm/gtc/quaternion.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace malazan3d {

// 22-joint anatomical humanoid rig for articulated combat kinematics (>= 20 movable joints per fighter)
enum Humanoid22Joint : uint32_t {
    H22_Pelvis = 0,
    H22_SpineLower = 1,
    H22_SpineUpper = 2,
    H22_Neck = 3,
    H22_Head = 4,
    H22_ClavicleL = 5,
    H22_UpperArmL = 6,
    H22_ForearmL = 7,
    H22_HandL = 8,
    H22_ClavicleR = 9,
    H22_UpperArmR = 10,
    H22_ForearmR = 11,
    H22_HandR = 12,
    H22_WeaponTipR = 13,
    H22_ThighL = 14,
    H22_ShinL = 15,
    H22_FootL = 16,
    H22_ToeL = 17,
    H22_ThighR = 18,
    H22_ShinR = 19,
    H22_FootR = 20,
    H22_ToeR = 21
};
inline constexpr uint32_t kHumanoid22JointCount = 22;

// Persistent per-actor smoothed skeletal state + live world-space weapon bone anchors for 3D hitboxes
struct Humanoid22BlendState {
    bool initialized = false;
    glm::vec3 pelvis_delta{0.0f};
    std::array<glm::quat, kHumanoid22JointCount> joint_rot{};
    glm::vec3 world_hand_r{0.0f};
    glm::vec3 world_weapon_tip_r{0.0f};
};

struct Humanoid22PoseInput {
    float time_sec = 0.0f;
    float dt = 0.016f;           // Frame delta for exponential quaternion crossfade
    float move_phase = 0.0f;     // Advances with distance walked (radians, 2*pi = full 2-step gait cycle)
    float move_blend = 0.0f;     // 0 = idle, 1 = full run/stride
    float strafe_dir = 0.0f;     // -1 left, +1 right, 0 forward
    float windup_alpha = 0.0f;   // 0..1 anticipation coil progress
    float active_swing_u = -1.0f;// >= 0 when actively swinging weapon (0.0 -> 1.0 cleave arc)
    float recover_alpha = 0.0f;  // 0..1 follow-through recovery settling back to guard
    float block_alpha = 0.0f;    // 0..1 guard stance
    float stagger_alpha = 0.0f;  // 0..1 hit recoil / staggered
    float exposed_alpha = 0.0f;  // 0..1 posture-broken kneeling pose
    float hit_flinch = 0.0f;     // 0..1 directional impact flinch impulse
    bool is_ranged = false;      // Caster channeling motion vs melee slash
    bool is_boss = false;        // Heavier, wider Dark Souls boss posture
    bool unblockable = false;    // Overhead heavy execution windup & slam
    float phase_offset = 0.0f;   // Per-actor desync
};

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
    bool is_procedural_humanoid_22 = false;

    [[nodiscard]] bool has_skin() const { return !joint_nodes.empty(); }
    [[nodiscard]] bool has_animation() const { return !joint_nodes.empty() && (!animations.empty() || is_procedural_humanoid_22); }
    [[nodiscard]] uint32_t joint_count() const { return static_cast<uint32_t>(joint_nodes.size()); }

    // Finds the first animation clip whose name matches any case-insensitive keyword (defaults to 0).
    [[nodiscard]] size_t find_clip_index(const std::vector<std::string>& keywords) const;

    // Evaluates TRS keyframes at `time_sec` (looping) and fills the entire GPU `SkinningUBO` from slot 0.
    void evaluate(float time_sec, SkinningUBO& out_ubo, size_t clip_index = 0) const;

    // Evaluates TRS keyframes into a slice `[joint_offset .. joint_offset + count)` of `out_ubo`
    // with `world_xform` prepended, without clobbering other characters' bone slots.
    uint32_t evaluate_into(
        float time_sec,
        SkinningUBO& out_ubo,
        uint32_t joint_offset,
        uint32_t max_joints,
        const glm::mat4& world_xform,
        size_t clip_index = 0
    ) const;

    // Evaluates keyframed 22-joint combat animations with smooth quaternion crossfading into
    // `[joint_offset .. joint_offset + 22)` and optionally updates `blend_state` + world weapon anchors.
    uint32_t evaluate_humanoid_22(
        const Humanoid22PoseInput& pose,
        SkinningUBO& out_ubo,
        uint32_t joint_offset,
        uint32_t max_joints,
        const glm::mat4& world_xform,
        Humanoid22BlendState* blend_state = nullptr
    ) const;
};

struct GltfLoadResult {
    bool ok = false;
    std::string error;
    MeshData mesh;
    uint32_t primitive_count = 0;
    bool has_base_color_texture = false;
    TextureImageData base_color_texture;
    bool has_normal_texture = false;
    TextureImageData normal_texture;
    bool has_metallic_roughness_texture = false;
    TextureImageData metallic_roughness_texture;
    GltfSkeleton skeleton;
};

// Lightweight cross-platform glTF 2.0 (.glb binary & .gltf + .bin/data-URI) loader.
// Extracts scene node hierarchy, positions, normals (auto-generated if omitted), UVs,
// vertex colors, indices (u8/u16/u32), PBR metallic-roughness factors, embedded/external
// PNG/JPEG baseColor textures, skeletal skins (JOINTS_0/WEIGHTS_0 + IBM), and TRS animations.
class GltfLoader {
public:
    static GltfLoadResult load_file(const std::filesystem::path& path);

    // Uniformly scales a static mesh to `target_height` meters and grounds its bottom center at `ground_anchor`.
    static void normalize_and_ground(MeshData& mesh, float target_height, const glm::vec3& ground_anchor);

    // Uniformly scales & grounds a full GltfLoadResult (computes rest-pose bounds for skinned meshes
    // so Mixamo/Blender cm-scale armatures normalize accurately).
    static void normalize_and_ground(GltfLoadResult& asset, float target_height, const glm::vec3& ground_anchor);

    // Data-driven 22-joint anatomical humanoid rig + region-isolated hinge skinning
    // for static or under-rigged (< 20 joints) humanoid meshes.
    static bool auto_rig_humanoid_22(GltfLoadResult& asset);

    // Bakes a skinned mesh into its rest pose (t=0) and clears per-vertex skin weights for rigid fallback instancing.
    static void bake_rest_pose(GltfLoadResult& asset);

    // Appends `src` geometry into `dst` with rebased index offsets.
    static void append_mesh(MeshData& dst, const MeshData& src);

    // Builds an in-memory 3-bone skinned + textured Malazan Arcane Sentinel with looping animation (--demo-rig).
    static GltfLoadResult build_demo_arcane_sentinel(const glm::vec3& ground_anchor);
};

} // namespace malazan3d
