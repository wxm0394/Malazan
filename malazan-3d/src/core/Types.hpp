#pragma once

#include <cstdint>
#include <glm/glm.hpp>

namespace malazan3d {

inline constexpr uint32_t kMaxDynamicLights = 16;
inline constexpr uint32_t kDefaultParticleCount = 131072; // 128K GPU Compute particles

enum class WarrenSpellPreset : uint32_t {
    BlueFireGas   = 0, // 达鲁基斯坦蓝火煤气爆燃（青蓝电弧 + 冰蓝火舌）
    MeanasShadow  = 1, // 暗影沃伦裂隙（紫黑幽光 + 猩红暗影电弧）
    TelasFirestorm = 2 // 泰卢斯烈焰风暴（熔金橙红 + 高温火星）
};

struct Vertex {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec2 uv{0.0f};
    glm::vec4 base_color{1.0f};
    // x = roughness, y = metallic, z = emissive_strength, w = material_tag
    glm::vec4 material_params{0.7f, 0.0f, 0.0f, 0.0f};
};

struct alignas(16) DynamicLightGPU {
    glm::vec4 position_radius{0.0f, 2.0f, 0.0f, 12.0f}; // xyz = world pos, w = radius
    glm::vec4 color_intensity{0.2f, 0.7f, 1.0f, 12.0f}; // rgb = linear color, w = intensity
};

struct alignas(16) SceneUBO {
    glm::mat4 view{1.0f};
    glm::mat4 proj{1.0f};
    glm::mat4 view_proj{1.0f};
    glm::vec4 camera_pos_time{0.0f, 4.0f, 14.0f, 0.0f};    // xyz = eye, w = elapsed seconds
    glm::vec4 sun_dir_intensity{-0.35f, -0.82f, -0.45f, 0.85f}; // moonlight direction + intensity
    glm::vec4 sun_color_ambient{0.55f, 0.68f, 0.95f, 0.08f};    // rgb = moon tint, w = ambient
    glm::vec4 fog_color_density{0.015f, 0.028f, 0.052f, 0.022f}; // rgb = night fog, w = density
    glm::uvec4 light_count_preset{0, 0, 0, 0}; // x = active dynamic lights, y = active spell preset
    DynamicLightGPU lights[kMaxDynamicLights];
};

// std430 GPU particle layout (64 bytes, 16-byte aligned)
struct alignas(16) ParticleGPU {
    glm::vec4 pos_life{0.0f};    // xyz = world pos, w = remaining life [0..1]
    glm::vec4 vel_size{0.0f};    // xyz = velocity, w = base billboard size
    glm::vec4 color_seed{1.0f};  // rgb = linear HDR color, w = per-particle random seed
    glm::vec4 misc{0.0f};        // x = max_life, y = emitter_index, z = turbulence_weight, w = unused
};

struct alignas(16) ParticleComputePush {
    glm::vec4 emitter_origin_dt{0.0f, 1.4f, 0.0f, 0.016f}; // xyz = vortex origin, w = dt
    glm::vec4 burst_origin_power{0.0f, 2.0f, 0.0f, 0.0f};  // xyz = spell burst pos, w = burst strength (>0 triggers impulse)
    float time = 0.0f;
    uint32_t particle_count = kDefaultParticleCount;
    uint32_t spell_preset = 0;
    float curl_strength = 2.6f;
};

struct alignas(16) PostProcessPush {
    float exposure = 1.15f;
    float bloom_strength = 0.42f;
    float threshold = 1.05f;
    int32_t horizontal = 1;
};

static_assert(sizeof(DynamicLightGPU) == 32, "DynamicLightGPU must match std140/std430 32-byte stride");
static_assert(sizeof(ParticleGPU) == 64, "ParticleGPU must match std430 64-byte stride");
static_assert(sizeof(ParticleComputePush) == 48, "ParticleComputePush must fit easily in 128-byte push constants");
static_assert(sizeof(PostProcessPush) == 16, "PostProcessPush must be 16 bytes");

} // namespace malazan3d
