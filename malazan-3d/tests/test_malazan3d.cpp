#include "assets/GltfLoader.hpp"
#include "assets/ProceduralTextures.hpp"
#include "core/Types.hpp"
#include "scene/Camera.hpp"
#include "scene/ProceduralMesh.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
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
    expect(p[1][1] < 0.0f, "Camera proj_matrix Y-flipped for Vulkan NDC");

    const glm::vec4 clip = cam.view_proj_matrix() * glm::vec4(0.0f, 2.0f, 0.0f, 1.0f);
    expect(clip.w > 0.0f, "Clip W positive for point in front of camera");
    const float ndc_z = clip.z / clip.w;
    expect(ndc_z >= 0.0f && ndc_z <= 1.0f, "NDC depth in [0, 1] for Vulkan RH_ZO");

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

void test_procedural_texture_pack() {
    const auto pack = malazan3d::build_procedural_texture_pack();
    expect(pack.noise_atlas.width == 256 && pack.noise_atlas.height == 256 && !pack.noise_atlas.srgb,
           "Noise atlas is 256x256 linear");
    expect(pack.noise_atlas.rgba.size() == 256u * 256u * 4u, "Noise atlas RGBA8 byte size matches");

    expect(pack.cobble_albedo_ao.width == 512 && pack.cobble_albedo_ao.height == 512 && pack.cobble_albedo_ao.srgb,
           "Cobble albedo is 512x512 sRGB");
    expect(pack.cobble_normal_rgh.width == 512 && !pack.cobble_normal_rgh.srgb,
           "Cobble normal/roughness is 512x512 linear");
    expect(pack.stone_albedo_ao.rgba.size() == 512u * 512u * 4u, "Stone albedo RGBA8 byte size matches");
    expect(pack.stone_normal_rgh.rgba.size() == 512u * 512u * 4u, "Stone normal RGBA8 byte size matches");

    // Verify non-trivial variance (not blank/zero)
    uint8_t min_v = 255, max_v = 0;
    for (size_t i = 0; i < pack.noise_atlas.rgba.size(); i += 4) {
        min_v = std::min(min_v, pack.noise_atlas.rgba[i]);
        max_v = std::max(max_v, pack.noise_atlas.rgba[i]);
    }
    expect(max_v - min_v > 100, "Noise atlas R channel has healthy dynamic range");
}

void test_gltf_glb_roundtrip() {
    namespace fs = std::filesystem;
    // Synthesize a valid minimal glTF 2.0 binary (.glb) containing a 1-triangle pyramid base
    const float positions[9] = {
        0.0f, 0.0f, 0.0f,
        2.0f, 0.0f, 0.0f,
        1.0f, 4.0f, 0.0f
    };
    const uint16_t indices[3] = {0, 1, 2};
    std::vector<uint8_t> bin;
    bin.resize(sizeof(positions) + sizeof(indices));
    std::memcpy(bin.data(), positions, sizeof(positions));
    std::memcpy(bin.data() + sizeof(positions), indices, sizeof(indices));
    while ((bin.size() % 4u) != 0u) bin.push_back(0);

    std::string json = R"({
      "asset": {"version": "2.0"},
      "scene": 0,
      "scenes": [{"nodes": [0]}],
      "nodes": [{"mesh": 0, "translation": [0.0, 1.0, 0.0]}],
      "materials": [{"pbrMetallicRoughness": {"baseColorFactor": [0.8, 0.6, 0.3, 1.0], "metallicFactor": 0.85, "roughnessFactor": 0.25}}],
      "meshes": [{"primitives": [{"attributes": {"POSITION": 0}, "indices": 1, "material": 0}]}],
      "buffers": [{"byteLength": )" + std::to_string(bin.size()) + R"(}],
      "bufferViews": [
        {"buffer": 0, "byteOffset": 0, "byteLength": 36},
        {"buffer": 0, "byteOffset": 36, "byteLength": 6}
      ],
      "accessors": [
        {"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3"},
        {"bufferView": 1, "componentType": 5123, "count": 3, "type": "SCALAR"}
      ]
    })";
    while ((json.size() % 4u) != 0u) json.push_back(' ');

    const uint32_t total_len = 12u + 8u + static_cast<uint32_t>(json.size()) + 8u + static_cast<uint32_t>(bin.size());
    const fs::path tmp_glb = fs::temp_directory_path() / "malazan3d_test_tri.glb";
    {
        std::ofstream out(tmp_glb, std::ios::binary);
        auto write_u32 = [&](uint32_t v) { out.write(reinterpret_cast<const char*>(&v), 4); };
        write_u32(0x46546C67u); // "glTF"
        write_u32(2u);
        write_u32(total_len);
        write_u32(static_cast<uint32_t>(json.size()));
        write_u32(0x4E4F534Au); // "JSON"
        out.write(json.data(), static_cast<std::streamsize>(json.size()));
        write_u32(static_cast<uint32_t>(bin.size()));
        write_u32(0x004E4942u); // "BIN\0"
        out.write(reinterpret_cast<const char*>(bin.data()), static_cast<std::streamsize>(bin.size()));
    }

    auto res = malazan3d::GltfLoader::load_file(tmp_glb);
    fs::remove(tmp_glb);

    expect(res.ok, "GltfLoader::load_file succeeds on valid .glb");
    expect(res.mesh.vertices.size() == 3, "Loaded .glb has 3 vertices");
    expect(res.mesh.indices.size() == 3, "Loaded .glb has 3 indices");
    if (res.ok && !res.mesh.vertices.empty()) {
        expect(std::abs(res.mesh.vertices[0].position.y - 1.0f) < 1e-4f, "Node translation applied to vertex");
        expect(std::abs(res.mesh.vertices[0].material_params.y - 0.85f) < 1e-4f, "PBR metallicFactor extracted");
        expect(std::abs(glm::length(res.mesh.vertices[0].normal) - 1.0f) < 1e-3f, "Auto-generated normal is unit length");

        malazan3d::GltfLoader::normalize_and_ground(res.mesh, 2.0f, glm::vec3(0.0f, 0.3f, 2.5f));
        float min_y = 1e9f, max_y = -1e9f;
        for (const auto& v : res.mesh.vertices) {
            min_y = std::min(min_y, v.position.y);
            max_y = std::max(max_y, v.position.y);
        }
        expect(std::abs(min_y - 0.3f) < 1e-3f, "normalize_and_ground anchors bottom at ground_anchor.y");
        expect(std::abs((max_y - min_y) - 2.0f) < 1e-3f, "normalize_and_ground scales height to target_height");
    }
}

void test_spirv_binaries_valid() {
    namespace fs = std::filesystem;
    const fs::path shader_dir = fs::path(MALAZAN3D_SHADER_BIN_DIR);
    const std::vector<const char*> expected = {
        "shadow.vert.spv",
        "sky.frag.spv",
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
    test_procedural_texture_pack();
    test_gltf_glb_roundtrip();
    test_spirv_binaries_valid();

    if (g_failures == 0) {
        std::cout << "[PASS] All Malazan 3D Phase 3A core, PBR texture, glTF .glb loader, and 11 SPIR-V checks passed.\n";
        return 0;
    }
    std::cerr << "[FAIL] " << g_failures << " check(s) failed.\n";
    return 1;
}
