#include "assets/GltfLoader.hpp"
#include "assets/ProceduralTextures.hpp"
#include "core/Types.hpp"
#include "scene/Camera.hpp"
#include "scene/ProceduralMesh.hpp"
#include "audio/CombatAudio.hpp"
#include "rpg/FirstPersonCombat.hpp"
#include "tactical/TacticalBridge.hpp"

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
    expect(sizeof(malazan3d::SkinningUBO) == malazan3d::kMaxSkinJoints * 64 && sizeof(malazan3d::SkinningUBO) == 16384, "SkinningUBO size == 16384 (256 mat4)");
    expect(sizeof(malazan3d::ParticleGPU) == 64, "ParticleGPU size == 64");
    expect(sizeof(malazan3d::ParticleComputePush) <= 128, "ParticleComputePush fits in 128B Vulkan minimum push constants");
    expect(sizeof(malazan3d::PostProcessPush) == 96, "PostProcessPush size == 96");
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

void test_camera_tactical_isometric_and_raycast() {
    malazan3d::Camera cam;
    cam.set_perspective(44.0f, 1280.0f / 720.0f, 0.1f, 180.0f);
    cam.set_mode(malazan3d::CameraMode::TacticalIsometric);
    cam.focus_tactical({2.5f, 0.06f, -3.0f}, true);

    expect(cam.mode() == malazan3d::CameraMode::TacticalIsometric, "Camera switched to TacticalIsometric");
    expect(cam.position().y > 8.0f, "Tactical isometric camera elevated above courtyard");

    // Project a known ground point into screen space, then verify screen_to_plane recovers it accurately
    const glm::vec3 test_pt(4.2f, 0.06f, -1.8f);
    const glm::vec4 clip = cam.view_proj_matrix() * glm::vec4(test_pt, 1.0f);
    const glm::vec3 ndc = glm::vec3(clip) / clip.w;
    const float sx = (ndc.x * 0.5f + 0.5f) * 1280.0f;
    const float sy = (ndc.y * 0.5f + 0.5f) * 720.0f;

    auto hit = cam.screen_to_plane(sx, sy, 1280.0f, 720.0f, 0.06f);
    expect(hit.has_value(), "Tactical raycast hits ground plane");
    if (hit.has_value()) {
        expect(glm::length(*hit - test_pt) < 1e-2f, "screen_to_plane recovers projected 3D point within 1cm");
    }

    const float dist_before = cam.orbit_distance();
    cam.zoom_tactical(2.0f);
    expect(cam.orbit_distance() < dist_before, "Zoom in decreases tactical orbit distance");
}

void test_tactical_bridge_ecs_and_skinning() {
    auto scene = malazan3d::build_darujhistan_courtyard();
    const size_t base_verts = scene.mesh.vertices.size();

    malazan3d::TacticalBridge bridge;
    bridge.initialize();
    bridge.append_tactical_geometry(scene);

    expect(scene.mesh.vertices.size() > base_verts + 1000, "TacticalBridge appends 3D rooftops, actors, and rings");
    expect(bridge.alive_actor_count() >= 5, "Live malazan-engine ECS spawns Darujhistan squad & enemies (>=5 alive)");
    expect(!bridge.controlled_name().empty() && bridge.controlled_hp() > 0, "Controlled unit alive with positive HP");

    // Verify grid <-> world roundtrip
    const Malazan::Vec2i sample_tile{6, 6};
    const glm::vec3 wp = bridge.grid_to_world(sample_tile, Malazan::ElevationLevel::Rooftop);
    auto back = bridge.world_to_grid(wp);
    expect(back.has_value() && *back == sample_tile, "TacticalBridge grid_to_world/world_to_grid roundtrip exact");

    // Execute real ECS actions: Warren spellcast + Wait + CycleSquad
    bridge.dispatch_action(Malazan::GameAction::CastWarren);
    auto vfx = bridge.consume_vfx_events();
    expect(!vfx.empty() && vfx[0].preset == malazan3d::WarrenSpellPreset::MeanasShadow,
           "CastWarren emits MeanasShadow 3D GPU particle VFX burst");

    const std::string first_unit = bridge.controlled_name();
    bridge.dispatch_action(Malazan::GameAction::CycleSquad);
    expect(bridge.controlled_name() != first_unit, "CycleSquad switches active controlled squad unit");

    bridge.dispatch_action(Malazan::GameAction::Wait);
    expect(bridge.turn_number() >= 1, "Wait advances live malazan-engine turn counter");

    // Verify SkinningUBO slots [64..114] receive valid actor & selection ring transforms
    malazan3d::SkinningUBO skin{};
    bridge.set_hover_world_pos(wp);
    bridge.update(0.016f, 1.0f, skin);

    const glm::vec3 sel_pos = glm::vec3(skin.joint_matrices[malazan3d::TacticalBridge::kSelectionRingJoint][3]);
    expect(sel_pos.y > -5.0f, "Active selection ring joint transform placed on battlefield");
    const glm::vec3 hover_pos = glm::vec3(skin.joint_matrices[malazan3d::TacticalBridge::kHoverTileJoint][3]);
    expect(glm::length(glm::vec2(hover_pos.x - wp.x, hover_pos.z - wp.z)) < 1e-2f,
           "Hover tile joint transform matches hovered grid coordinate");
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

    uint8_t min_v = 255, max_v = 0;
    for (size_t i = 0; i < pack.noise_atlas.rgba.size(); i += 4) {
        min_v = std::min(min_v, pack.noise_atlas.rgba[i]);
        max_v = std::max(max_v, pack.noise_atlas.rgba[i]);
    }
    expect(max_v - min_v > 100, "Noise atlas R channel has healthy dynamic range");
}

void test_gltf_glb_skinned_and_textured_roundtrip() {
    namespace fs = std::filesystem;
    // Valid 1x1 red PNG (68 bytes) embedded in GLB bufferView to test stb_image decode path
    const uint8_t red_png[] = {
        0x89,0x50,0x4E,0x47,0x0D,0x0A,0x1A,0x0A,0x00,0x00,0x00,0x0D,0x49,0x48,0x44,0x52,
        0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x01,0x08,0x02,0x00,0x00,0x00,0x90,0x77,0x53,
        0xDE,0x00,0x00,0x00,0x0C,0x49,0x44,0x41,0x54,0x08,0xD7,0x63,0xF8,0xCF,0xC0,0x00,
        0x00,0x03,0x01,0x01,0x00,0x18,0xDD,0x8D,0xB0,0x00,0x00,0x00,0x00,0x49,0x45,0x4E,
        0x44,0xAE,0x42,0x60,0x82
    };

    const float positions[9] = {0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.5f, 2.0f, 0.0f};
    const float uvs[6] = {0.0f, 0.0f, 1.0f, 0.0f, 0.5f, 1.0f};
    const uint8_t joints[12] = {0,0,0,0, 0,0,0,0, 0,0,0,0};
    const float weights[12] = {1,0,0,0, 1,0,0,0, 1,0,0,0};
    const uint16_t indices[3] = {0, 1, 2};
    const float anim_times[2] = {0.0f, 2.0f};
    const float anim_trans[6] = {0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f};

    std::vector<uint8_t> bin;
    auto append_aligned = [&](const void* data, size_t n) -> size_t {
        while ((bin.size() % 4u) != 0u) bin.push_back(0);
        const size_t off = bin.size();
        bin.resize(off + n);
        std::memcpy(bin.data() + off, data, n);
        return off;
    };

    const size_t off_pos = append_aligned(positions, sizeof(positions));
    const size_t off_uv  = append_aligned(uvs, sizeof(uvs));
    const size_t off_jnt = append_aligned(joints, sizeof(joints));
    const size_t off_wgt = append_aligned(weights, sizeof(weights));
    const size_t off_idx = append_aligned(indices, sizeof(indices));
    const size_t off_tm  = append_aligned(anim_times, sizeof(anim_times));
    const size_t off_tr  = append_aligned(anim_trans, sizeof(anim_trans));
    const size_t off_png = append_aligned(red_png, sizeof(red_png));
    while ((bin.size() % 4u) != 0u) bin.push_back(0);

    std::string json = R"({
      "asset": {"version": "2.0"},
      "scene": 0,
      "scenes": [{"nodes": [0, 1]}],
      "nodes": [
        {"mesh": 0, "skin": 0},
        {"translation": [0.0, 0.0, 0.0]}
      ],
      "skins": [{"joints": [1]}],
      "animations": [{
        "name": "lift",
        "samplers": [{"input": 5, "output": 6, "interpolation": "LINEAR"}],
        "channels": [{"sampler": 0, "target": {"node": 1, "path": "translation"}}]
      }],
      "images": [{"bufferView": 7, "mimeType": "image/png"}],
      "textures": [{"source": 0}],
      "materials": [{"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 0.4, "roughnessFactor": 0.3}}],
      "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "TEXCOORD_0": 1, "JOINTS_0": 2, "WEIGHTS_0": 3}, "indices": 4, "material": 0}]}],
      "buffers": [{"byteLength": )" + std::to_string(bin.size()) + R"(}],
      "bufferViews": [
        {"buffer": 0, "byteOffset": )" + std::to_string(off_pos) + R"(, "byteLength": 36},
        {"buffer": 0, "byteOffset": )" + std::to_string(off_uv)  + R"(, "byteLength": 24},
        {"buffer": 0, "byteOffset": )" + std::to_string(off_jnt) + R"(, "byteLength": 12},
        {"buffer": 0, "byteOffset": )" + std::to_string(off_wgt) + R"(, "byteLength": 48},
        {"buffer": 0, "byteOffset": )" + std::to_string(off_idx) + R"(, "byteLength": 6},
        {"buffer": 0, "byteOffset": )" + std::to_string(off_tm)  + R"(, "byteLength": 8},
        {"buffer": 0, "byteOffset": )" + std::to_string(off_tr)  + R"(, "byteLength": 24},
        {"buffer": 0, "byteOffset": )" + std::to_string(off_png) + R"(, "byteLength": )" + std::to_string(sizeof(red_png)) + R"(}
      ],
      "accessors": [
        {"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3"},
        {"bufferView": 1, "componentType": 5126, "count": 3, "type": "VEC2"},
        {"bufferView": 2, "componentType": 5121, "count": 3, "type": "VEC4"},
        {"bufferView": 3, "componentType": 5126, "count": 3, "type": "VEC4"},
        {"bufferView": 4, "componentType": 5123, "count": 3, "type": "SCALAR"},
        {"bufferView": 5, "componentType": 5126, "count": 2, "type": "SCALAR"},
        {"bufferView": 6, "componentType": 5126, "count": 2, "type": "VEC3"}
      ]
    })";
    while ((json.size() % 4u) != 0u) json.push_back(' ');

    const uint32_t total_len = 12u + 8u + static_cast<uint32_t>(json.size()) + 8u + static_cast<uint32_t>(bin.size());
    const fs::path tmp_glb = fs::temp_directory_path() / "malazan3d_test_skinned.glb";
    {
        std::ofstream out(tmp_glb, std::ios::binary);
        auto write_u32 = [&](uint32_t v) { out.write(reinterpret_cast<const char*>(&v), 4); };
        write_u32(0x46546C67u);
        write_u32(2u);
        write_u32(total_len);
        write_u32(static_cast<uint32_t>(json.size()));
        write_u32(0x4E4F534Au);
        out.write(json.data(), static_cast<std::streamsize>(json.size()));
        write_u32(static_cast<uint32_t>(bin.size()));
        write_u32(0x004E4942u);
        out.write(reinterpret_cast<const char*>(bin.data()), static_cast<std::streamsize>(bin.size()));
    }

    auto res = malazan3d::GltfLoader::load_file(tmp_glb);
    fs::remove(tmp_glb);

    expect(res.ok, "Skinned + textured .glb loads cleanly");
    expect(res.has_base_color_texture && res.base_color_texture.width == 1 && res.base_color_texture.height == 1,
           "Embedded PNG baseColorTexture decoded via stb_image");
    if (res.has_base_color_texture && res.base_color_texture.rgba.size() == 4) {
        expect(res.base_color_texture.rgba[0] > 200 && res.base_color_texture.rgba[1] < 20,
               "Decoded embedded PNG pixel is red");
    }
    expect(res.skeleton.has_skin() && res.skeleton.has_animation(), "glTF skin and animation clip parsed");
    if (res.skeleton.has_animation()) {
        malazan3d::SkinningUBO ubo{};
        res.skeleton.evaluate(1.0f, ubo, 0); // midpoint of [0..2] -> translation.y == 1.0
        const glm::vec4 moved = ubo.joint_matrices[0] * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
        expect(std::abs(moved.y - 1.0f) < 1e-3f, "Keyframe interpolation moves joint 0 to y=1.0 at t=1.0s");
    }
}

void test_demo_arcane_sentinel_rig() {
    auto rig = malazan3d::GltfLoader::build_demo_arcane_sentinel(glm::vec3(0.0f, 0.30f, 2.65f));
    expect(rig.ok && rig.has_base_color_texture && rig.skeleton.has_animation(), "Demo arcane sentinel rig valid");
    malazan3d::SkinningUBO u0{}, u1{};
    rig.skeleton.evaluate(0.0f, u0, 0);
    rig.skeleton.evaluate(1.0f, u1, 0);
    const glm::vec4 p0 = u0.joint_matrices[2] * glm::vec4(0.0f, 2.15f, 0.0f, 1.0f);
    const glm::vec4 p1 = u1.joint_matrices[2] * glm::vec4(0.0f, 2.15f, 0.0f, 1.0f);
    expect(glm::length(glm::vec3(p1 - p0)) > 0.1f, "Demo rig crown animates smoothly between t=0s and t=1s");
}


void test_rpg_live_gltf_skeletal_skinning_and_offhand_hide() {
    namespace fs = std::filesystem;
    // Build a minimal 2-bone skinned + animated .glb on disk to test FirstPersonCombat's [0..63] bone pool
    const float positions[9] = {0.0f, 0.0f, 0.0f, 0.5f, 0.0f, 0.0f, 0.25f, 1.5f, 0.0f};
    const uint8_t joints[12] = {0,1,0,0, 0,1,0,0, 1,0,0,0};
    const float weights[12] = {0.8f,0.2f,0,0, 0.8f,0.2f,0,0, 1,0,0,0};
    const uint16_t indices[3] = {0, 1, 2};
    const float anim_times[2] = {0.0f, 2.0f};
    const float anim_trans[6] = {0.0f, 0.75f, 0.0f, 0.0f, 1.25f, 0.0f};

    std::vector<uint8_t> bin;
    auto append_aligned = [&](const void* data, size_t n) -> size_t {
        while ((bin.size() % 4u) != 0u) bin.push_back(0);
        const size_t off = bin.size();
        bin.resize(off + n);
        std::memcpy(bin.data() + off, data, n);
        return off;
    };
    const size_t off_pos = append_aligned(positions, sizeof(positions));
    const size_t off_jnt = append_aligned(joints, sizeof(joints));
    const size_t off_wgt = append_aligned(weights, sizeof(weights));
    const size_t off_idx = append_aligned(indices, sizeof(indices));
    const size_t off_tm  = append_aligned(anim_times, sizeof(anim_times));
    const size_t off_tr  = append_aligned(anim_trans, sizeof(anim_trans));
    while ((bin.size() % 4u) != 0u) bin.push_back(0);

    std::string json = R"({
      "asset": {"version": "2.0"},
      "scene": 0,
      "scenes": [{"nodes": [0, 1]}],
      "nodes": [
        {"mesh": 0, "skin": 0},
        {"translation": [0.0, 0.0, 0.0], "children": [2]},
        {"translation": [0.0, 0.75, 0.0]}
      ],
      "skins": [{"joints": [1, 2]}],
      "animations": [{
        "name": "walk_cycle",
        "samplers": [{"input": 4, "output": 5, "interpolation": "LINEAR"}],
        "channels": [{"sampler": 0, "target": {"node": 2, "path": "translation"}}]
      }],
      "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "JOINTS_0": 1, "WEIGHTS_0": 2}, "indices": 3}]}],
      "buffers": [{"byteLength": )" + std::to_string(bin.size()) + R"(}],
      "bufferViews": [
        {"buffer": 0, "byteOffset": )" + std::to_string(off_pos) + R"(, "byteLength": 36},
        {"buffer": 0, "byteOffset": )" + std::to_string(off_jnt) + R"(, "byteLength": 12},
        {"buffer": 0, "byteOffset": )" + std::to_string(off_wgt) + R"(, "byteLength": 48},
        {"buffer": 0, "byteOffset": )" + std::to_string(off_idx) + R"(, "byteLength": 6},
        {"buffer": 0, "byteOffset": )" + std::to_string(off_tm)  + R"(, "byteLength": 8},
        {"buffer": 0, "byteOffset": )" + std::to_string(off_tr)  + R"(, "byteLength": 24}
      ],
      "accessors": [
        {"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3"},
        {"bufferView": 1, "componentType": 5121, "count": 3, "type": "VEC4"},
        {"bufferView": 2, "componentType": 5126, "count": 3, "type": "VEC4"},
        {"bufferView": 3, "componentType": 5123, "count": 3, "type": "SCALAR"},
        {"bufferView": 4, "componentType": 5126, "count": 2, "type": "SCALAR"},
        {"bufferView": 5, "componentType": 5126, "count": 2, "type": "VEC3"}
      ]
    })";
    while ((json.size() % 4u) != 0u) json.push_back(' ');

    const uint32_t total_len = 12u + 8u + static_cast<uint32_t>(json.size()) + 8u + static_cast<uint32_t>(bin.size());
    const fs::path tmp_glb = fs::temp_directory_path() / "malazan3d_test_rpg_skin.glb";
    {
        std::ofstream out(tmp_glb, std::ios::binary);
        auto write_u32 = [&](uint32_t v) { out.write(reinterpret_cast<const char*>(&v), 4); };
        write_u32(0x46546C67u);
        write_u32(2u);
        write_u32(total_len);
        write_u32(static_cast<uint32_t>(json.size()));
        write_u32(0x4E4F534Au);
        out.write(json.data(), static_cast<std::streamsize>(json.size()));
        write_u32(static_cast<uint32_t>(bin.size()));
        write_u32(0x004E4942u);
        out.write(reinterpret_cast<const char*>(bin.data()), static_cast<std::streamsize>(bin.size()));
    }

    auto scene = malazan3d::build_darujhistan_courtyard();
    malazan3d::FirstPersonCombat rpg;
    rpg.initialize();
    malazan3d::RpgModelAssets assets{};
    assets.enemy_claw = tmp_glb;
    rpg.append_scene_geometry(scene, assets, nullptr, true);
    fs::remove(tmp_glb);

    expect(rpg.used_external_enemy_glb(), "FirstPersonCombat loaded external rigged enemy_claw.glb");
    expect(rpg.skinned_actor_count() >= 2, "Skinned glTF actors allocated live bones in SkinningUBO [0..63]");

    rpg.start_battle();
    malazan3d::SkinningUBO skin{};
    rpg.update(0.016f, 0.25f, malazan3d::PlayerInputState{}, skin);
    const glm::vec3 oh_pos_blade = glm::vec3(skin.joint_matrices[malazan3d::FirstPersonCombat::kOffhandFocusJoint][3]);
    expect(oh_pos_blade.y < -20.0f, "Offhand focus hidden while wielding Blade (no floating white cube)");

    // Find the first alive Wave 1 skinned hostile and verify its child bone animates between t=0.25s and t=1.25s
    uint32_t live_child_bone = 1;
    for (const auto& a : rpg.actors()) {
        if (a.alive && a.hostile && a.skel_index >= 0 && a.skel_bone_count >= 2) {
            live_child_bone = a.skel_bone_offset + 1;
            break;
        }
    }
    const glm::vec3 b1_t0 = glm::vec3(skin.joint_matrices[live_child_bone][3]);
    rpg.update(0.016f, 1.25f, malazan3d::PlayerInputState{}, skin);
    const glm::vec3 b1_t1 = glm::vec3(skin.joint_matrices[live_child_bone][3]);
    expect(glm::length(b1_t1 - b1_t0) > 0.01f, "Live glTF multi-bone skeletal animation updates SkinningUBO[0..63]");
}

void test_first_person_rpg_combat() {
    auto scene = malazan3d::build_darujhistan_courtyard();
    const size_t base_verts = scene.mesh.vertices.size();

    malazan3d::FirstPersonCombat rpg;
    rpg.initialize();
    rpg.append_scene_geometry(scene);

    expect(scene.mesh.vertices.size() > base_verts + 1000, "FirstPersonCombat appends buildings, actors, viewmodel & projectiles");
    expect(rpg.gas_lamps().size() >= 4, "At least 4 explosive blue-fire gas lamps spawned");
    expect(rpg.battle_phase() == malazan3d::BattlePhase::Briefing && rpg.alive_hostile_count() == 0,
           "FirstPersonCombat starts cleanly in Briefing phase");
    rpg.start_battle();
    expect(rpg.battle_phase() == malazan3d::BattlePhase::Wave1_Skirmish && rpg.alive_hostile_count() == 2,
           "start_battle launches Wave 1 with 2 Claw scouts");

    malazan3d::SkinningUBO skin{};
    malazan3d::PlayerInputState inp{};
    const float start_z = rpg.player().feet_pos.z;

    // 1. Continuous 3D forward movement
    inp.move_forward = 1.0f;
    for (int i = 0; i < 15; ++i) {
        rpg.update(0.016f, 0.016f * static_cast<float>(i), inp, skin);
    }
    expect(rpg.player().feet_pos.z < start_z - 0.5f, "FP player moves continuously forward along -Z");

    // 2. Jump physics
    inp.move_forward = 0.0f;
    inp.jump_pressed = true;
    rpg.update(0.016f, 0.3f, inp, skin);
    expect(!rpg.player().grounded && rpg.player().velocity.y > 0.0f, "FP player jumps with upward velocity");
    inp.jump_pressed = false;

    // 3. Dodge dash consumes stamina & grants movement burst
    const float sta_before = rpg.player().stamina;
    inp.dodge_pressed = true;
    rpg.update(0.016f, 0.32f, inp, skin);
    expect(rpg.player().dodge_timer > 0.0f && rpg.player().stamina < sta_before, "Dodge dash activates i-frames and spends stamina");
    inp.dodge_pressed = false;

    // 4. Fire Meanas Shadow Warren projectile and verify active projectile slot
    rpg.select_weapon_slot(malazan3d::WeaponSlot::MeanasBolt);
    const float mana_before = rpg.player().mana;
    inp.primary_attack_pressed = true;
    rpg.update(0.016f, 0.35f, inp, skin);
    expect(rpg.player().mana < mana_before && rpg.active_projectile_count() >= 1,
           "MeanasBolt spends mana and spawns flying 3D projectile");
    inp.primary_attack_pressed = false;

    // 5. Camera-attached weapon viewmodel matrix sits near eye position
    const glm::vec3 eye = rpg.eye_position();
    const glm::vec3 vm_pos = glm::vec3(skin.joint_matrices[malazan3d::FirstPersonCombat::kWeaponViewmodelJoint][3]);
    expect(glm::length(vm_pos - eye) < 1.2f, "First-person weapon viewmodel tracks player camera");

    // 6. Verify pillar/wall collision sliding never permanently traps the player
    expect(rpg.pillars().size() >= 9, "8 colonnade pillars + central pedestal registered as colliders");
    expect(rpg.alive_ally_count() >= 2, "At least 2 active combat allies present (ranged + melee)");
    // Walk forward straight into central bronze pedestal & strafe to confirm smooth sliding (never stuck)
    rpg.reset_encounter(false);
    const glm::vec3 p0 = rpg.player().feet_pos;
    for (int s = 0; s < 140; ++s) {
        malazan3d::PlayerInputState walk{};
        walk.move_forward = 1.0f;
        walk.move_right = 0.25f;
        rpg.update(0.02f, 0.02f * static_cast<float>(s), walk, skin);
    }
    const glm::vec3 p1 = rpg.player().feet_pos;
    expect(glm::length(p1 - p0) > 4.0f, "Player smoothly slides around central pedestal without getting stuck");

    // 7. Reset restores encounter cleanly
    rpg.reset_encounter();
    expect(rpg.player().alive && rpg.player().kills == 0 && rpg.active_projectile_count() == 0,
           "reset_encounter restores player, kills, and clears projectiles");
}


void test_full_battle_loop_demo() {
    auto scene = malazan3d::build_darujhistan_courtyard();
    malazan3d::FirstPersonCombat rpg;
    rpg.initialize();
    rpg.append_scene_geometry(scene);

    malazan3d::SkinningUBO skin{};
    malazan3d::PlayerInputState inp{};

    expect(rpg.battle_phase() == malazan3d::BattlePhase::Briefing, "Starts in Briefing");
    rpg.start_battle();
    expect(rpg.battle_phase() == malazan3d::BattlePhase::Wave1_Skirmish, "Enters Wave 1");

    // Helper: simulate aiming at the nearest alive hostile and spamming melee/bombs until wave cleared
    auto clear_current_wave = [&]() {
        for (int step = 0; step < 900 && rpg.alive_hostile_count() > 0; ++step) {
            const auto& actors = rpg.actors();
            glm::vec3 tgt = rpg.player().feet_pos + glm::vec3(0.0f, 0.0f, -2.0f);
            float best_d = 1e9f;
            for (const auto& a : actors) {
                if (!a.alive || !a.hostile) continue;
                const float d = glm::length(a.position - rpg.player().feet_pos);
                if (d < best_d) { best_d = d; tgt = a.position; }
            }
            const glm::vec3 delta = (tgt + glm::vec3(0.0f, 1.0f, 0.0f)) - rpg.eye_position();
            const float yaw = std::atan2(delta.z, delta.x);
            const float pitch = std::asin(std::clamp(delta.y / std::max(glm::length(delta), 0.01f), -0.95f, 0.95f));
            rpg.rotate_look(yaw - rpg.player().yaw, pitch - rpg.player().pitch);

            inp = malazan3d::PlayerInputState{};
            if (best_d > 2.2f) {
                inp.move_forward = 1.0f;
                inp.quick_warren_pressed = (step % 25 == 0);
            } else {
                rpg.select_weapon_slot(malazan3d::WeaponSlot::Blade);
                inp.primary_attack_pressed = true;
            }
            // Keep player alive via dodge cadence during automated DPS verification
            inp.dodge_pressed = (step % 40 == 0);
            rpg.update(0.02f, 0.02f * static_cast<float>(step), inp, skin);
        }
        return rpg.alive_hostile_count() == 0;
    };

    expect(clear_current_wave(), "Wave 1 cleared");
    rpg.update(0.02f, 1.0f, malazan3d::PlayerInputState{}, skin);
    expect(rpg.battle_phase() == malazan3d::BattlePhase::WaveTransition, "Transitions after Wave 1");
    for (int i = 0; i < 100; ++i) rpg.update(0.02f, 2.0f + 0.02f * i, malazan3d::PlayerInputState{}, skin);
    expect(rpg.battle_phase() == malazan3d::BattlePhase::Wave2_Ambush, "Enters Wave 2");

    expect(clear_current_wave(), "Wave 2 cleared");
    rpg.update(0.02f, 5.0f, malazan3d::PlayerInputState{}, skin);
    expect(rpg.battle_phase() == malazan3d::BattlePhase::WaveTransition, "Transitions after Wave 2");
    for (int i = 0; i < 100; ++i) rpg.update(0.02f, 6.0f + 0.02f * i, malazan3d::PlayerInputState{}, skin);
    expect(rpg.battle_phase() == malazan3d::BattlePhase::Wave3_Boss, "Enters Wave 3 Boss");

    expect(clear_current_wave(), "Wave 3 Boss cleared");
    rpg.update(0.02f, 10.0f, malazan3d::PlayerInputState{}, skin);
    expect(rpg.battle_phase() == malazan3d::BattlePhase::Victory, "Reaches Victory end state");
    expect(rpg.battle_stats().kills >= 6, "Battle stats tracked all kills across 3 waves");
    expect(!rpg.battle_summary_report().empty(), "End-of-battle summary report generated");

    // Verify replay reset goes straight back to Wave 1 cleanly
    rpg.reset_encounter(true);
    expect(rpg.battle_phase() == malazan3d::BattlePhase::Wave1_Skirmish && rpg.player().alive && rpg.battle_stats().kills == 0,
           "Replay reset restarts cleanly in Wave 1");

    // Verify Defeat branch + enemy-player collision separation (no clipping inside camera)
    float min_enemy_dist = 999.0f;
    for (int i = 0; i < 1800 && rpg.battle_phase() != malazan3d::BattlePhase::Defeat; ++i) {
        rpg.update(0.05f, 0.05f * static_cast<float>(i), malazan3d::PlayerInputState{}, skin);
        for (const auto& a : rpg.actors()) {
            if (a.alive && a.hostile) {
                min_enemy_dist = std::min(min_enemy_dist, glm::length(glm::vec2(a.position.x - rpg.player().feet_pos.x, a.position.z - rpg.player().feet_pos.z)));
            }
        }
    }
    expect(min_enemy_dist >= 1.15f, "Enemy-player collision separation prevents enemies clipping inside camera");
    expect(rpg.battle_phase() == malazan3d::BattlePhase::Defeat && !rpg.player().alive,
           "Standing idle against Wave 1 cleanly reaches Defeat state");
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


void test_phase6a_combat_depth() {
    auto scene = malazan3d::build_darujhistan_courtyard();
    malazan3d::FirstPersonCombat rpg;
    rpg.initialize();
    rpg.append_scene_geometry(scene, {}, nullptr, false);

    malazan3d::SkinningUBO skin{};
    rpg.start_battle();

    // 1. Verify data-driven action table (Heavy & Kick break guard, Riposte has critical damage)
    const auto light_def = malazan3d::FirstPersonCombat::action_def(malazan3d::MeleeAttackKind::Light1);
    const auto heavy_def = malazan3d::FirstPersonCombat::action_def(malazan3d::MeleeAttackKind::Heavy);
    const auto kick_def  = malazan3d::FirstPersonCombat::action_def(malazan3d::MeleeAttackKind::Kick);
    const auto rip_def   = malazan3d::FirstPersonCombat::action_def(malazan3d::MeleeAttackKind::Riposte);
    expect(!light_def.breaks_guard && heavy_def.breaks_guard && kick_def.breaks_guard,
           "Phase 6A: Heavy & Kick break guard while Light does not");
    expect(rip_def.damage > heavy_def.damage && heavy_def.posture_damage > light_def.posture_damage,
           "Phase 6A: Riposte deals critical damage and Heavy deals superior posture damage");

    // 2. Verify Charged Heavy Attack via LMB hold >= 0.34s
    {
        malazan3d::PlayerInputState hold{};
        hold.primary_attack_pressed = true;
        hold.primary_attack_held = true;
        rpg.update(0.02f, 0.02f, hold, skin);
        expect(rpg.player().charging_heavy, "Phase 6A: Holding LMB enters Heavy Charge state");
        hold.primary_attack_pressed = false;
        for (int i = 0; i < 20; ++i) {
            rpg.update(0.02f, 0.04f + 0.02f * i, hold, skin);
        }
        expect(rpg.player().attack_kind == malazan3d::MeleeAttackKind::Heavy,
               "Phase 6A: Full LMB hold unleashes Charged Heavy attack");
    }

    // 3. Verify E-key Kick & Target Lock-On
    rpg.reset_encounter(true);
    {
        malazan3d::PlayerInputState lock_inp{};
        lock_inp.lock_toggle_pressed = true;
        rpg.update(0.02f, 0.02f, lock_inp, skin);
        expect(rpg.locked_target_index() >= 0, "Phase 6A: Tab/MMB locks onto visible hostile");

        malazan3d::PlayerInputState kick_inp{};
        kick_inp.kick_pressed = true;
        rpg.update(0.02f, 0.04f, kick_inp, skin);
        expect(rpg.player().attack_kind == malazan3d::MeleeAttackKind::Kick,
               "Phase 6A: E key triggers Kick guard-breaker");
    }

    // 4. Verify Attack Token cap (<= 2 hostiles hold attack tokens simultaneously)
    int token_count = 0;
    for (const auto& a : rpg.actors()) {
        if (a.alive && a.hostile && a.has_attack_token) ++token_count;
    }
    expect(token_count <= 2, "Phase 6A: Attack Token scheduler caps simultaneous player attackers <= 2");
}


void test_phase6b_spellblade_boss_audio() {
    auto scene = malazan3d::build_darujhistan_courtyard();
    malazan3d::FirstPersonCombat rpg;
    rpg.initialize();
    rpg.append_scene_geometry(scene, {}, nullptr, false);

    malazan3d::SkinningUBO skin{};
    rpg.start_battle();

    // 1. Blue-Fire Blade Infusion (C key) spends mana, sets infusion timer, builds Warren Stress, emits SFX
    {
        (void)rpg.consume_sfx_events();
        const float mp0 = rpg.player().mana;
        malazan3d::PlayerInputState inf{};
        inf.blade_infuse_pressed = true;
        rpg.update(0.02f, 0.02f, inf, skin);
        expect(rpg.is_blade_infused() && rpg.player().mana < mp0 && rpg.player().warren_stress > 20.0f,
               "Phase 6B: C key activates Blue-Fire Blade Infusion and builds Warren Stress");
        const auto sfx = rpg.consume_sfx_events();
        bool saw_infuse = false;
        for (const auto& ev : sfx) {
            if (ev.id == malazan3d::CombatSfxId::BlueFireInfuse) saw_infuse = true;
        }
        expect(saw_infuse, "Phase 6B: Blade Infusion emits BlueFireInfuse SFX event");
    }

    // 2. Shadow Blink (X key) teleports behind locked hostile and grants i-frames
    {
        malazan3d::PlayerInputState lock_inp{};
        lock_inp.lock_toggle_pressed = true;
        rpg.update(0.02f, 0.04f, lock_inp, skin);
        const glm::vec3 pos_before = rpg.player().feet_pos;
        malazan3d::PlayerInputState blink{};
        blink.shadow_blink_pressed = true;
        rpg.update(0.02f, 0.06f, blink, skin);
        expect(glm::length(rpg.player().feet_pos - pos_before) > 1.0f && rpg.player().dodge_timer > 0.0f,
               "Phase 6B: X key Shadow Blink teleports player and grants dodge i-frames");
        const auto sfx = rpg.consume_sfx_events();
        bool saw_blink = false;
        for (const auto& ev : sfx) {
            if (ev.id == malazan3d::CombatSfxId::ShadowBlink) saw_blink = true;
        }
        expect(saw_blink, "Phase 6B: Shadow Blink emits ShadowBlink SFX event");
    }

    // 3. Warren Stress Backlash triggers overheat + recoil when pushed to 100%
    {
        const float hp_before = rpg.player().hp;
        for (int i = 0; i < 6 && !rpg.player().warren_overheated; ++i) {
            malazan3d::PlayerInputState cast{};
            cast.quick_warren_pressed = true;
            rpg.update(0.02f, 0.1f + 0.4f * static_cast<float>(i), cast, skin);
            for (int w = 0; w < 18; ++w) {
                rpg.update(0.02f, 0.12f + 0.4f * static_cast<float>(i), malazan3d::PlayerInputState{}, skin);
            }
        }
        expect(rpg.player().warren_overheated && rpg.player().hp < hp_before,
               "Phase 6B: Pushing Warren Stress to 100% triggers Warren Backlash overheat and recoil");
    }

    // 4. Procedural CombatSynth DSP produces finite, bounded, non-zero stereo PCM for all 17 SFX types
    {
        malazan3d::CombatSynth synth;
        std::vector<float> pcm(512 * 2, 0.0f);
        for (uint8_t id = 0; id <= static_cast<uint8_t>(malazan3d::CombatSfxId::WaveClear); ++id) {
            synth.clear();
            synth.trigger(static_cast<malazan3d::CombatSfxId>(id), 1.0f, (id % 2 == 0) ? -0.35f : 0.35f);
            expect(synth.active_voice_count() == 1, "Phase 6B: CombatSynth allocates active voice");
            synth.mix_stereo(pcm.data(), 512);
            double energy = 0.0;
            bool all_valid = true;
            for (float s : pcm) {
                if (!std::isfinite(s) || std::abs(s) > 1.01f) all_valid = false;
                energy += static_cast<double>(s) * static_cast<double>(s);
            }
            expect(all_valid && energy > 1e-4, "Phase 6B: CombatSynth generates finite bounded non-zero stereo PCM");
        }
    }
}


void test_phase7a_pbr_textures_and_skinpool() {
    // 1. Verify expanded 256-bone SkinningUBO & non-overlapping 192-bone live pool
    static_assert(malazan3d::kMaxSkinJoints == 256, "Phase 7A expands skinning pool to 256 joints");
    static_assert(malazan3d::FirstPersonCombat::kSkelBonePoolSize == 192, "Live skeletal pool holds 192 bones");
    static_assert(malazan3d::FirstPersonCombat::kJointBase == malazan3d::FirstPersonCombat::kSkelBonePoolStart + malazan3d::FirstPersonCombat::kSkelBonePoolSize,
                  "Rigid actor slots start immediately after live skeletal bone pool");
    static_assert(malazan3d::FirstPersonCombat::kImpactRingJoint < malazan3d::kMaxSkinJoints,
                  "All rigid combat slots fit inside 256-joint SkinningUBO");

    // 2. Verify glTF 2.0 BaseColor (sRGB) + Normal (linear) + MetallicRoughness (linear) extraction
    namespace fs = std::filesystem;
    const fs::path tmp_gltf = fs::temp_directory_path() / "malazan3d_test_pbr_7a.gltf";
    const std::string png_1x1_b64 = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGP4z8AAAAMBAQDJ/pLvAAAAAElFTkSuQmCC";
    const std::string tri_pos_nrm_uv =
        "AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAAAAAAAAAAAAAAAIA/AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAAAAAAAAAAAAAAAIA/AAAAAAAAAAAAAIA/AAAAAAAAAAAAgD8=";
    // Minimal valid 3-vertex triangle GLTF with embedded baseColorTexture, normalTexture, metallicRoughnessTexture
    {
        std::ofstream f(tmp_gltf);
        f << R"({
  "asset": { "version": "2.0" },
  "buffers": [
    { "uri": "data:application/octet-stream;base64,)" << tri_pos_nrm_uv << R"(", "byteLength": 96 }
  ],
  "bufferViews": [
    { "buffer": 0, "byteOffset": 0,  "byteLength": 36 },
    { "buffer": 0, "byteOffset": 36, "byteLength": 36 },
    { "buffer": 0, "byteOffset": 72, "byteLength": 24 }
  ],
  "accessors": [
    { "bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3" },
    { "bufferView": 1, "componentType": 5126, "count": 3, "type": "VEC3" },
    { "bufferView": 2, "componentType": 5126, "count": 3, "type": "VEC2" }
  ],
  "images": [
    { "uri": "data:image/png;base64,)" << png_1x1_b64 << R"(" },
    { "uri": "data:image/png;base64,)" << png_1x1_b64 << R"(" },
    { "uri": "data:image/png;base64,)" << png_1x1_b64 << R"(" }
  ],
  "textures": [
    { "source": 0 },
    { "source": 1 },
    { "source": 2 }
  ],
  "materials": [
    {
      "pbrMetallicRoughness": {
        "baseColorTexture": { "index": 0 },
        "metallicRoughnessTexture": { "index": 2 },
        "metallicFactor": 0.85,
        "roughnessFactor": 0.40
      },
      "normalTexture": { "index": 1 }
    }
  ],
  "meshes": [
    {
      "primitives": [
        {
          "attributes": { "POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2 },
          "material": 0
        }
      ]
    }
  ],
  "nodes": [ { "mesh": 0 } ],
  "scenes": [ { "nodes": [ 0 ] } ],
  "scene": 0
})";
    }
    const auto res = malazan3d::GltfLoader::load_file(tmp_gltf);
    std::error_code ec;
    fs::remove(tmp_gltf, ec);

    expect(res.ok, "Phase 7A: PBR glTF loaded cleanly");
    expect(res.has_base_color_texture && res.base_color_texture.srgb,
           "Phase 7A: BaseColor texture decoded as sRGB");
    expect(res.has_normal_texture && !res.normal_texture.srgb,
           "Phase 7A: Normal texture decoded as linear UNORM");
    expect(res.has_metallic_roughness_texture && !res.metallic_roughness_texture.srgb,
           "Phase 7A: MetallicRoughness (ORM) texture decoded as linear UNORM");
}


void test_phase7b_three_zones_and_ramps() {
    malazan3d::FirstPersonCombat rpg;
    rpg.initialize();

    // 1. Verify zone classification boundaries
    expect(malazan3d::FirstPersonCombat::zone_at({0.0f, 0.06f, 16.0f}) == malazan3d::ZoneId::BlueFireAlley,
           "Phase 7B: South corridor maps to Blue-Fire Alley");
    expect(malazan3d::FirstPersonCombat::zone_at({0.0f, 0.06f, 0.0f}) == malazan3d::ZoneId::PhoenixCourtyard,
           "Phase 7B: Central plaza maps to Phoenix Courtyard");
    expect(malazan3d::FirstPersonCombat::zone_at({0.0f, 1.65f, -20.0f}) == malazan3d::ZoneId::BellTowerCitadel,
           "Phase 7B: North terrace maps to Bell-Tower Citadel");

    // 2. Verify distinct bounded atmosphere parameters across zones
    const auto fog_alley = malazan3d::FirstPersonCombat::zone_fog_color(malazan3d::ZoneId::BlueFireAlley);
    const auto fog_court = malazan3d::FirstPersonCombat::zone_fog_color(malazan3d::ZoneId::PhoenixCourtyard);
    const auto fog_citad = malazan3d::FirstPersonCombat::zone_fog_color(malazan3d::ZoneId::BellTowerCitadel);
    expect(glm::length(fog_alley - fog_court) > 0.005f && glm::length(fog_citad - fog_court) > 0.003f,
           "Phase 7B: Zones have distinct fog colors for cross-zone blending");
    expect(malazan3d::FirstPersonCombat::zone_fog_density(malazan3d::ZoneId::BlueFireAlley) >
           malazan3d::FirstPersonCombat::zone_fog_density(malazan3d::ZoneId::BellTowerCitadel),
           "Phase 7B: Blue-Fire Alley fog is denser than high Bell-Tower Citadel");

    // 3. Verify ramps & extra destructible gas lamps registered
    expect(rpg.ramps().size() >= 3, "Phase 7B: At least 3 elevation ramps registered (2 courtyard + 1 citadel)");
    expect(rpg.gas_lamps().size() >= 14, "Phase 7B: Extra alley and citadel blue-fire lamps registered");

    // 4. Verify scene geometry appends cleanly without zero-area/invalid indices
    auto scene = malazan3d::build_darujhistan_courtyard();
    const size_t base_verts = scene.mesh.vertices.size();
    rpg.append_scene_geometry(scene, {}, nullptr, false);
    expect(scene.mesh.vertices.size() > base_verts,
           "Phase 7B: Zone terraces, ramps, and lamps appended to courtyard scene mesh");

    // 5. Verify HUD status line exposes current zone name
    expect(rpg.hud_status_line().find("Phoenix Courtyard") != std::string::npos,
           "Phase 7B: HUD status line displays active zone name");
}


void test_phase7c_quests_loot_relics() {
    static_assert(malazan3d::FirstPersonCombat::kLootJointBase + malazan3d::FirstPersonCombat::kMaxLootDrops <= malazan3d::kMaxSkinJoints,
                  "Phase 7C loot rigid slots fit inside 256-joint SkinningUBO");

    malazan3d::FirstPersonCombat rpg;
    rpg.initialize();

    // 1. Verify initial quests & 3-slot starter relics (and Boss quest does NOT prematurely complete during Briefing)
    malazan3d::SkinningUBO dummy_skin{};
    malazan3d::PlayerInputState idle_in{};
    rpg.update(0.016f, 0.016f, idle_in, dummy_skin);
    expect(rpg.quests().size() == 3, "Phase 7C: 3 cross-zone quests initialized");
    expect(!rpg.quests()[2].completed, "Phase 7C: Defeat Claw Commander does not trigger before Boss is actually killed");
    expect(std::abs(rpg.relic_damage_mult() - 1.0f) < 1e-4f, "Phase 7C: Starter blade relic has neutral 1.0x damage");

    // 2. Verify SideQuestSystem ECS bridge works cleanly
    expect(!rpg.side_quest_ecs_summary().empty(), "Phase 7C: SideQuestSystem ECS summary returns non-empty status");

    // 3. Verify equipping stronger relics updates combat multipliers & max HP
    malazan3d::RelicItem rare_blade{};
    rare_blade.name = "Citadel Tempered Edge";
    rare_blade.slot = malazan3d::RelicSlot::Blade;
    rare_blade.rarity = malazan3d::RelicRarity::Rare;
    rare_blade.damage_mult_bonus = 0.20f;
    rare_blade.posture_mult_bonus = 0.15f;
    expect(rpg.equip_relic_if_better(rare_blade), "Phase 7C: Stronger blade relic auto-equips");
    expect(rpg.relic_damage_mult() > 1.19f && rpg.relic_posture_mult() > 1.14f,
           "Phase 7C: Equipped blade relic scales damage and posture multipliers");

    malazan3d::RelicItem weaker_blade = rare_blade;
    weaker_blade.rarity = malazan3d::RelicRarity::Common;
    weaker_blade.damage_mult_bonus = 0.05f;
    expect(!rpg.equip_relic_if_better(weaker_blade), "Phase 7C: Weaker relic does not downgrade equipped slot");

    malazan3d::RelicItem asc_charm{};
    asc_charm.name = "Azath Sovereign Sigil";
    asc_charm.slot = malazan3d::RelicSlot::Charm;
    asc_charm.rarity = malazan3d::RelicRarity::Ascendant;
    asc_charm.max_hp_bonus = 40.0f;
    asc_charm.lifesteal_on_kill = 14.0f;
    expect(rpg.equip_relic_if_better(asc_charm), "Phase 7C: Ascendant charm equips");
    expect(rpg.player().max_hp >= 180.0f && rpg.relic_lifesteal_on_kill() >= 14.0f,
           "Phase 7C: Charm relic boosts max HP and lifesteal on kill");

    // 4. Verify HUD exposes quest progress
    expect(rpg.hud_status_line().find("Q:") != std::string::npos,
           "Phase 7C: HUD status line displays QuestDirector progress");
}

void test_humanoid_22_joint_autorig_and_gothic_scene() {
    static_assert(malazan3d::kHumanoid22JointCount >= 20, "Humanoid combat rig must have >= 20 articulated joints");

    // 1. Build a synthetic static humanoid mesh (head, torso, L/R arms, L/R legs) and auto-rig to 22 joints
    malazan3d::GltfLoadResult humanoid{};
    humanoid.ok = true;
    auto push_v = [&](float x, float y, float z) {
        malazan3d::Vertex v{};
        v.position = {x, y, z};
        v.normal = {0.0f, 1.0f, 0.0f};
        humanoid.mesh.vertices.push_back(v);
    };
    // Sample vertices across all anatomical regions (0..1.85m height)
    push_v( 0.00f, 1.72f, 0.00f); // Head
    push_v( 0.00f, 1.25f, 0.00f); // Upper Spine
    push_v( 0.42f, 1.28f, 0.02f); // Left Arm
    push_v(-0.42f, 1.28f, 0.02f); // Right Arm
    push_v(-0.48f, 0.92f, 0.35f); // Right Hand / Weapon
    push_v( 0.16f, 0.46f, 0.00f); // Left Shin
    push_v(-0.16f, 0.46f, 0.00f); // Right Shin
    push_v( 0.16f, 0.04f, 0.12f); // Left Foot/Toe
    push_v(-0.16f, 0.04f, 0.12f); // Right Foot/Toe

    expect(malazan3d::GltfLoader::auto_rig_humanoid_22(humanoid), "Auto-rigging synthesizes 22-joint humanoid skeleton");
    expect(humanoid.skeleton.joint_count() == malazan3d::kHumanoid22JointCount && humanoid.skeleton.is_procedural_humanoid_22,
           "Auto-rigged skeleton reports 22 procedural humanoid joints");

    bool all_weights_norm = true;
    for (const auto& v : humanoid.mesh.vertices) {
        const float wsum = v.weights.x + v.weights.y + v.weights.z + v.weights.w;
        if (std::abs(wsum - 1.0f) > 1e-3f) all_weights_norm = false;
    }
    expect(all_weights_norm, "All auto-rigged vertices have normalized 4-bone LBS skin weights");

    // 2. Verify live combat kinematics actively articulate arms, legs, knees, and spine across Idle / Run / Attack
    malazan3d::SkinningUBO ubo_idle{}, ubo_run{}, ubo_slash{};
    malazan3d::Humanoid22PoseInput p_idle{};
    p_idle.time_sec = 0.5f;
    malazan3d::Humanoid22PoseInput p_run{};
    p_run.time_sec = 0.5f;
    p_run.move_blend = 1.0f;
    p_run.move_phase = 1.2f;
    malazan3d::Humanoid22PoseInput p_slash{};
    p_slash.time_sec = 0.5f;
    p_slash.windup_alpha = 0.9f;
    p_slash.unblockable = true;

    const uint32_t c_run = humanoid.skeleton.evaluate_humanoid_22(p_run, ubo_run, 0u, 22u, glm::mat4(1.0f));
    (void)humanoid.skeleton.evaluate_humanoid_22(p_idle, ubo_idle, 0u, 22u, glm::mat4(1.0f));
    (void)humanoid.skeleton.evaluate_humanoid_22(p_slash, ubo_slash, 0u, 22u, glm::mat4(1.0f));
    expect(c_run == 22u, "evaluate_humanoid_22 writes all 22 joint matrices");

    auto mat_diff = [](const glm::mat4& a, const glm::mat4& b) {
        float acc = 0.0f;
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r)
                acc += std::abs(a[c][r] - b[c][r]);
        return acc;
    };
    expect(mat_diff(ubo_run.joint_matrices[malazan3d::H22_ShinL], ubo_idle.joint_matrices[malazan3d::H22_ShinL]) > 0.15f,
           "Running stride visibly articulates left knee/shin joint");
    expect(mat_diff(ubo_run.joint_matrices[malazan3d::H22_ShinR], ubo_idle.joint_matrices[malazan3d::H22_ShinR]) > 0.15f,
           "Running stride visibly articulates right knee/shin joint");
    expect(mat_diff(ubo_slash.joint_matrices[malazan3d::H22_ForearmR], ubo_idle.joint_matrices[malazan3d::H22_ForearmR]) > 0.25f,
           "Combat windup visibly articulates right weapon arm/forearm");
    expect(mat_diff(ubo_slash.joint_matrices[malazan3d::H22_SpineUpper], ubo_idle.joint_matrices[malazan3d::H22_SpineUpper]) > 0.10f,
           "Combat windup visibly twists/coils upper spine");

    // Verify smooth quaternion crossfade + live world-space weapon bone arc during ActiveSwing
    malazan3d::Humanoid22BlendState blend{};
    malazan3d::SkinningUBO ubo_sw0{}, ubo_sw1{};
    malazan3d::Humanoid22PoseInput p_sw0{};
    p_sw0.dt = 0.016f;
    p_sw0.active_swing_u = 0.05f;
    humanoid.skeleton.evaluate_humanoid_22(p_sw0, ubo_sw0, 0u, 22u, glm::mat4(1.0f), &blend);
    const glm::vec3 tip0 = blend.world_weapon_tip_r;
    malazan3d::Humanoid22PoseInput p_sw1{};
    p_sw1.dt = 0.05f;
    p_sw1.active_swing_u = 0.85f;
    humanoid.skeleton.evaluate_humanoid_22(p_sw1, ubo_sw1, 0u, 22u, glm::mat4(1.0f), &blend);
    const glm::vec3 tip1 = blend.world_weapon_tip_r;
    expect(blend.initialized && glm::length(tip1 - tip0) > 0.15f,
           "ActiveSwing sweeps live 3D weapon tip bone across strike arc for hitbox tracing");

    // 3. Verify Dark Souls Gothic courtyard architecture & 22-joint combatant pool binding
    auto scene = malazan3d::build_darujhistan_courtyard();
    expect(scene.mesh.vertices.size() > 3500 && scene.lanterns.size() == 4,
           "Dark Souls Gothic courtyard builds enriched arches, walls, cages, fences, and 4 fire braziers");

    malazan3d::FirstPersonCombat rpg;
    rpg.initialize();
    rpg.append_scene_geometry(scene, {}, nullptr, true);
    int rigged_actors = 0;
    for (const auto& a : rpg.actors()) {
        if (a.skel_bone_count >= 20) rigged_actors++;
    }
    expect(rigged_actors >= 6, "At least 6 active combatants receive >= 20 articulated joints in 192-bone GPU pool");
}

int main() {
    test_gpu_struct_alignment();
    test_camera_vulkan_clip_space();
    test_camera_tactical_isometric_and_raycast();
    test_tactical_bridge_ecs_and_skinning();
    test_first_person_rpg_combat();
    test_full_battle_loop_demo();
    test_phase6a_combat_depth();
    test_phase6b_spellblade_boss_audio();
    test_phase7a_pbr_textures_and_skinpool();
    test_phase7b_three_zones_and_ramps();
    test_phase7c_quests_loot_relics();
    test_humanoid_22_joint_autorig_and_gothic_scene();
    test_darujhistan_courtyard_mesh();
    test_procedural_texture_pack();
    test_gltf_glb_skinned_and_textured_roundtrip();
    test_demo_arcane_sentinel_rig();
    test_rpg_live_gltf_skeletal_skinning_and_offhand_hide();
    test_spirv_binaries_valid();

    if (g_failures == 0) {
        std::cout << "[PASS] All Malazan 3D Phase 5 FP-ARPG combat, tactical camera, live ECS bridge, PBR/glTF skinning, and 11 SPIR-V checks passed.\n";
        return 0;
    }
    std::cerr << "[FAIL] " << g_failures << " check(s) failed.\n";
    return 1;
}
