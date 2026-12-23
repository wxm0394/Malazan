#include "core/Types.hpp"
#include "scene/Camera.hpp"
#include "scene/ProceduralMesh.hpp"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failures;
    }
}

void test_gpu_struct_alignment() {
    expect(sizeof(malazan3d::DynamicLightGPU) == 32, "DynamicLightGPU size == 32");
    expect(sizeof(malazan3d::ParticleGPU) == 64, "ParticleGPU size == 64");
    expect(sizeof(malazan3d::ParticleComputePush) <= 128, "ParticleComputePush fits in 128B Vulkan minimum push constants");
    expect(sizeof(malazan3d::PostProcessPush) == 16, "PostProcessPush size == 16");
}

void test_camera_vulkan_clip_space() {
    malazan3d::Camera cam;
    cam.set_perspective(60.0f, 16.0f / 9.0f, 0.1f, 100.0f);
    cam.look_at({0.0f, 5.0f, 15.0f}, {0.0f, 2.0f, 0.0f});

    const glm::mat4 p = cam.proj_matrix();
    // Vulkan Y-flip must invert proj[1][1] < 0
    expect(p[1][1] < 0.0f, "Camera proj_matrix Y-flipped for Vulkan NDC");

    // Target point in front of camera must map into Vulkan depth [0, 1]
    const glm::vec4 clip = cam.view_proj_matrix() * glm::vec4(0.0f, 2.0f, 0.0f, 1.0f);
    expect(clip.w > 0.0f, "Clip W positive for point in front of camera");
    const float ndc_z = clip.z / clip.w;
    expect(ndc_z >= 0.0f && ndc_z <= 1.0f, "NDC depth in [0, 1] for Vulkan RH_ZO");

    // Move forward & verify ground floor clamp
    cam.move_local(0.0f, 0.0f, -100.0f, 1.0f, true);
    expect(cam.position().y >= 0.6f, "Camera height clamped above plaza floor");
}

void test_darujhistan_courtyard_mesh() {
    const auto scene = malazan3d::build_darujhistan_courtyard();
    expect(scene.mesh.vertices.size() > 1500, "Courtyard mesh has rich geometry (>1500 vertices)");
    expect(scene.mesh.indices.size() > 3000 && (scene.mesh.indices.size() % 3 == 0), "Indices form valid triangles");
    expect(scene.lanterns.size() == 4, "4 Darujhistan blue-fire lanterns generated");

    for (uint32_t idx : scene.mesh.indices) {
        expect(idx < scene.mesh.vertices.size(), "Index within vertex bounds");
        if (idx >= scene.mesh.vertices.size()) break;
    }

    for (const auto& v : scene.mesh.vertices) {
        const float nlen = glm::length(v.normal);
        expect(std::abs(nlen - 1.0f) < 1e-3f, "Vertex normal is unit-length");
        if (std::abs(nlen - 1.0f) >= 1e-3f) break;
    }
}

void test_spirv_binaries_valid() {
    namespace fs = std::filesystem;
    const fs::path shader_dir = fs::path(MALAZAN3D_SHADER_BIN_DIR);
    const std::vector<const char*> expected = {
        "pbr_scene.vert.spv",
        "pbr_scene.frag.spv",
        "magic_particles.comp.spv",
        "magic_particles.vert.spv",
        "magic_particles.frag.spv",
        "fullscreen.vert.spv",
        "bloom_bright.frag.spv",
        "bloom_blur.frag.spv",
        "tonemap.frag.spv"
    };

    for (const char* name : expected) {
        const fs::path p = shader_dir / name;
        expect(fs::exists(p), "Compiled SPIR-V shader exists");
        if (!fs::exists(p)) continue;

        std::ifstream f(p, std::ios::binary);
        uint32_t magic = 0;
        f.read(reinterpret_cast<char*>(&magic), sizeof(magic));
        expect(magic == 0x07230203u, "SPIR-V magic number valid (0x07230203)");
    }
}

} // namespace

int main() {
    test_gpu_struct_alignment();
    test_camera_vulkan_clip_space();
    test_darujhistan_courtyard_mesh();
    test_spirv_binaries_valid();

    if (g_failures == 0) {
        std::cout << "[PASS] All Malazan 3D core math, courtyard mesh, alignment, and SPIR-V checks passed.\n";
        return 0;
    }
    std::cerr << "[FAIL] " << g_failures << " check(s) failed.\n";
    return 1;
}
