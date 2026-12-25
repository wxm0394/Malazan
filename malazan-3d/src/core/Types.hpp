#pragma once

#include <cstdint>
#include <glm/glm.hpp>

namespace malazan3d {

inline constexpr uint32_t kMaxDynamicLights = 16;
inline constexpr uint32_t kMaxSkinJoints = 256;
inline constexpr uint32_t kMaxMaterialSlots = 8;
// 32,768 hybrid GPU particles: 4,096 texture-backed volumetric gas plumes (6.4x less overdraw) + 28,672 sparks
inline constexpr uint32_t kDefaultParticleCount = 32768;
inline constexpr uint32_t kGasParticleCount = 4096;
inline constexpr uint32_t kShadowMapSize = 2048;

enum class WarrenSpellPreset : uint32_t {
    BlueFireGas    = 0, // 达鲁基斯坦蓝火煤气爆燃（流动气雾 + 幽蓝火舌 + 电弧）
    MeanasShadow   = 1, // 暗影沃伦裂隙（暗紫烟雾 + 裂隙幽芒 + 猩红电弧）
    TelasFirestorm = 2  // 泰卢斯烈焰风暴（黑烟余烬 + 熔金火柱 + 飞溅火星）
};

struct Vertex {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec2 uv{0.0f};
    glm::vec4 base_color{1.0f};
    // x = roughness, y = metallic, z = emissive_strength, w = material_tag
    // material_tag: 0 = untextured PBR/glTF, 1 = wet cobble, 2 = gothic limestone, 3 = warren rift emissive, 4 = textured glTF PBR
    glm::vec4 material_params{0.7f, 0.0f, 0.0f, 0.0f};
    // Phase 3B GPU skeletal skinning attributes (weights sum == 0 => static unskinned vertex)
    glm::uvec4 joints{0u, 0u, 0u, 0u};
    glm::vec4 weights{0.0f, 0.0f, 0.0f, 0.0f};
};

struct alignas(16) DynamicLightGPU {
    glm::vec4 position_radius{0.0f, 2.0f, 0.0f, 12.0f}; // xyz = world pos, w = radius
    glm::vec4 color_intensity{0.2f, 0.7f, 1.0f, 12.0f}; // rgb = linear color, w = intensity
};

struct alignas(16) SceneUBO {
    glm::mat4 view{1.0f};
    glm::mat4 proj{1.0f};
    glm::mat4 view_proj{1.0f};
    glm::mat4 inv_view_proj{1.0f};
    glm::mat4 light_view_proj{1.0f};
    glm::vec4 camera_pos_time{0.0f, 4.0f, 14.0f, 0.0f};       // xyz = eye, w = elapsed seconds
    glm::vec4 sun_dir_intensity{-0.38f, -0.78f, -0.49f, 0.9f}; // moonlight direction + intensity
    glm::vec4 sun_color_ambient{0.50f, 0.65f, 0.96f, 0.06f};   // rgb = moon tint, w = ambient
    glm::vec4 fog_color_density{0.012f, 0.022f, 0.044f, 0.020f};
    glm::uvec4 light_count_preset{0, 0, 0, 0}; // x = active dynamic lights, y = active spell preset
    DynamicLightGPU lights[kMaxDynamicLights];
};

struct alignas(16) SkinningUBO {
    glm::mat4 joint_matrices[kMaxSkinJoints];

    SkinningUBO() {
        for (uint32_t i = 0; i < kMaxSkinJoints; ++i) {
            joint_matrices[i] = glm::mat4(1.0f);
        }
    }
};

// std430 GPU particle layout (64 bytes, 16-byte aligned)
struct alignas(16) ParticleGPU {
    glm::vec4 pos_life{0.0f};    // xyz = world pos, w = remaining life [0..1]
    glm::vec4 vel_size{0.0f};    // xyz = velocity, w = base billboard size
    glm::vec4 color_seed{1.0f};  // rgb = linear HDR color, w = random seed / spin phase
    glm::vec4 misc{0.0f};        // x = max_life, y = emitter_index, z = curl_weight, w = particle_kind (0=gas_plume, 1=spark)
};

struct alignas(16) ParticleComputePush {
    glm::vec4 emitter_origin_dt{0.0f, 1.4f, 0.0f, 0.016f};
    glm::vec4 burst_origin_power{0.0f, 2.0f, 0.0f, 0.0f};
    float time = 0.0f;
    uint32_t particle_count = kDefaultParticleCount;
    uint32_t spell_preset = 0;
    float curl_strength = 3.2f;
};

struct alignas(16) PostProcessPush {
    float exposure = 1.05f;
    float bloom_strength = 0.34f;
    float threshold = 1.35f;
    int32_t horizontal = 1;
    // Phase 5B/5C FP-ARPG HUD & Combat Feedback (tonemap.frag, 64B <= 128B Vulkan floor)
    float damage_vignette = 0.0f;
    float hit_marker = 0.0f;
    float hud_aspect = 16.0f / 9.0f;
    int32_t crosshair_mode = 0; // 0=off, 1=normal, 2=blocking, 3=enemy_windup_alert
    float hp_ratio = 1.0f;
    float stamina_ratio = 1.0f;
    float mana_ratio = 1.0f;
    float parry_flash = 0.0f;
    int32_t active_slot = 0;    // 0=Blade, 1=MeanasBolt, 2=MoranthBomb, 3=BlueFire
    float cast_flash = 0.0f;
    float blocking_alpha = 0.0f;
    float charge_ratio = 0.0f;  // Phase 6A: 0..1 heavy attack charge indicator
    // Phase 6A: Target Lock-On HP/Posture HUD + Directional Hit Indicator (96B <= 128B Vulkan floor)
    float target_hp_ratio = 0.0f;
    float target_posture_ratio = 0.0f;
    int32_t target_flags = 0;   // bit0=visible/locked, bit1=exposed(riposte), bit2=blocking, bit3=unblockable, bit4=boss_phase2
    float hit_dir_angle = 0.0f; // radians relative to player forward (0=front, +pi/2=right)
    float hit_dir_alpha = 0.0f;
    float warren_stress = 0.0f;  // Phase 6B: 0..1 Warren overchanneling heat gauge
    float infusion_ratio = 0.0f; // Phase 6B: 0..1 Blue-Fire Blade Infusion remaining ratio
    int32_t spell_flags = 0;     // Phase 6B: bit0=overheated, bit1=overcharged(>=65%), bit2=blink_ready
};

static_assert(sizeof(DynamicLightGPU) == 32, "DynamicLightGPU must match std140/std430 32-byte stride");
static_assert(sizeof(SkinningUBO) == kMaxSkinJoints * 64, "SkinningUBO must match std140 mat4[256] layout");
static_assert(sizeof(ParticleGPU) == 64, "ParticleGPU must match std430 64-byte stride");
static_assert(sizeof(ParticleComputePush) == 48, "ParticleComputePush must fit in 128-byte push constants");
static_assert(sizeof(PostProcessPush) == 96, "PostProcessPush must be 96 bytes");

} // namespace malazan3d
