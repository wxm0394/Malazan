#include "assets/GltfLoader.hpp"
#include "audio/SdlCombatAudio.hpp"
#include "core/Types.hpp"
#include "rhi/VulkanContext.hpp"
#include "rpg/FirstPersonCombat.hpp"
#include "scene/Camera.hpp"
#include "scene/ProceduralMesh.hpp"

#include <SDL3/SDL.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <string>

namespace {

std::filesystem::path resolve_shader_dir(const char* argv0) {
    namespace fs = std::filesystem;
    if (argv0 && argv0[0] != '\0') {
        const fs::path exe_dir = fs::weakly_canonical(fs::path(argv0)).parent_path();
        if (fs::exists(exe_dir / "shaders" / "pbr_scene.vert.spv")) {
            return exe_dir / "shaders";
        }
    }
    if (fs::exists("shaders/pbr_scene.vert.spv")) return fs::path("shaders");
    if (fs::exists("build/shaders/pbr_scene.vert.spv")) return fs::path("build/shaders");
    return fs::path("shaders");
}

std::filesystem::path find_default_gltf_model(const char* argv0) {
    namespace fs = std::filesystem;
    std::vector<fs::path> search_dirs = {
        fs::path("assets/models"),
        fs::path("malazan-3d/assets/models")
    };
    if (argv0 && argv0[0] != '\0') {
        const fs::path exe_dir = fs::weakly_canonical(fs::path(argv0)).parent_path();
        search_dirs.push_back(exe_dir / "assets/models");
        search_dirs.push_back(exe_dir.parent_path() / "assets/models");
    }
    for (const auto& dir : search_dirs) {
        if (!fs::exists(dir) || !fs::is_directory(dir)) continue;
        for (const auto& entry : fs::directory_iterator(dir)) {
            if (!entry.is_regular_file()) continue;
            const std::string ext = entry.path().extension().string();
            const std::string stem = entry.path().stem().string();
            if (stem == "enemy_claw" || stem == "boss_commander" || stem == "ally_mage" || stem == "ally_vanguard" || stem == "weapon_blade") {
                continue; // Reserved for FirstPersonCombat dynamic actor/weapon slots
            }
            if (ext == ".glb" || ext == ".gltf" || ext == ".GLB" || ext == ".GLTF") {
                return entry.path();
            }
        }
    }
    return {};
}

glm::vec3 preset_light_color(malazan3d::WarrenSpellPreset preset) {
    switch (preset) {
        case malazan3d::WarrenSpellPreset::MeanasShadow:   return {0.62f, 0.14f, 1.00f};
        case malazan3d::WarrenSpellPreset::TelasFirestorm: return {1.00f, 0.34f, 0.06f};
        case malazan3d::WarrenSpellPreset::BlueFireGas:
        default:                                           return {0.10f, 0.78f, 1.00f};
    }
}

glm::mat4 compute_moon_light_vp(const glm::vec3& sun_dir) {
    const glm::vec3 dir = glm::normalize(sun_dir);
    const glm::vec3 light_pos = -dir * 32.0f;
    const glm::mat4 light_view = glm::lookAt(light_pos, glm::vec3(0.0f, 1.5f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 light_proj = glm::orthoRH_ZO(-24.0f, 24.0f, -24.0f, 24.0f, 1.0f, 75.0f);
    light_proj[1][1] *= -1.0f; // Vulkan Y-flip
    return light_proj * light_view;
}

} // namespace

int main(int argc, char** argv) {
    std::filesystem::path model_path;
    bool use_demo_rig = false;
    bool start_free_fly = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if ((arg == "--model" || arg == "-m") && i + 1 < argc) {
            model_path = argv[++i];
        } else if (arg == "--demo-rig") {
            use_demo_rig = true;
        } else if (arg == "--free-fly") {
            start_free_fly = true;
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "Usage: malazan3d_demo [--model <path/to/asset.glb|.gltf>] [--demo-rig] [--free-fly]\n";
            return 0;
        }
    }
    if (!use_demo_rig && model_path.empty()) {
        model_path = find_default_gltf_model(argc > 0 ? argv[0] : nullptr);
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::cerr << "[Malazan3D] SDL_Init failed: " << SDL_GetError() << "\n";
        return 1;
    }

    SDL_Window* window = SDL_CreateWindow(
        "Malazan 3D Phase 5 (First-Person Real-Time Action RPG | Vulkan 1.2 + MoltenVK)",
        1280, 720,
        SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY
    );
    if (!window) {
        std::cerr << "[Malazan3D] SDL_CreateWindow failed: " << SDL_GetError() << "\n";
        SDL_Quit();
        return 1;
    }

    auto scene = malazan3d::build_darujhistan_courtyard();

    // Phase 5: First-Person Real-Time Action RPG combat engine using malazan-engine world/actor/gas-lamp data
    malazan3d::FirstPersonCombat rpg;
    rpg.initialize();
    const auto rpg_assets = malazan3d::FirstPersonCombat::discover_model_assets(argc > 0 ? argv[0] : nullptr);
    malazan3d::TextureImageData rpg_primary_tex{};
    malazan3d::TextureImageData rpg_primary_normal{};
    malazan3d::TextureImageData rpg_primary_mr{};
    const bool allow_rpg_skel_pool = (!use_demo_rig && model_path.empty());
    rpg.append_scene_geometry(scene, rpg_assets, &rpg_primary_tex, allow_rpg_skel_pool,
                              &rpg_primary_normal, &rpg_primary_mr);

    std::string loaded_model_tag;
    malazan3d::GltfLoadResult loaded_asset{};
    const malazan3d::TextureImageData* gltf_tex_ptr = nullptr;
    const malazan3d::TextureImageData* gltf_nrm_ptr = nullptr;
    const malazan3d::TextureImageData* gltf_mr_ptr = nullptr;

    if (use_demo_rig) {
        loaded_asset = malazan3d::GltfLoader::build_demo_arcane_sentinel(glm::vec3(0.0f, 0.30f, 2.65f));
        malazan3d::GltfLoader::append_mesh(scene.mesh, loaded_asset.mesh);
        if (loaded_asset.has_base_color_texture) {
            gltf_tex_ptr = &loaded_asset.base_color_texture;
        }
        loaded_model_tag = " | DemoRig";
    } else if (!model_path.empty()) {
        loaded_asset = malazan3d::GltfLoader::load_file(model_path);
        if (loaded_asset.ok) {
            malazan3d::GltfLoader::normalize_and_ground(loaded_asset, 2.35f, glm::vec3(0.0f, 0.30f, 2.65f));
            malazan3d::GltfLoader::append_mesh(scene.mesh, loaded_asset.mesh);
            if (loaded_asset.has_base_color_texture) {
                gltf_tex_ptr = &loaded_asset.base_color_texture;
            }
            if (loaded_asset.has_normal_texture) {
                gltf_nrm_ptr = &loaded_asset.normal_texture;
            }
            if (loaded_asset.has_metallic_roughness_texture) {
                gltf_mr_ptr = &loaded_asset.metallic_roughness_texture;
            }
            loaded_model_tag = " | glTF: " + model_path.filename().string();
        } else {
            std::cerr << "[Malazan3D] Failed to load glTF '" << model_path << "': " << loaded_asset.error << "\n";
        }
    }

    const auto shader_dir = resolve_shader_dir(argc > 0 ? argv[0] : nullptr);

    if (!gltf_tex_ptr && !rpg_primary_tex.rgba.empty()) {
        gltf_tex_ptr = &rpg_primary_tex;
    }
    if (!gltf_nrm_ptr && !rpg_primary_normal.rgba.empty()) {
        gltf_nrm_ptr = &rpg_primary_normal;
    }
    if (!gltf_mr_ptr && !rpg_primary_mr.rgba.empty()) {
        gltf_mr_ptr = &rpg_primary_mr;
    }

    malazan3d::VulkanContext vk;
    if (!vk.init(window, shader_dir, scene, gltf_tex_ptr, gltf_nrm_ptr, gltf_mr_ptr)) {
        std::cerr << "[Malazan3D] Vulkan initialization failed.\n";
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    malazan3d::SdlCombatAudio combat_audio;
    combat_audio.init();

    const bool has_gltf_skin = loaded_asset.ok && loaded_asset.skeleton.has_skin();
    bool free_fly_mode = start_free_fly;
    bool mouse_captured = !free_fly_mode;
    if (mouse_captured) {
        SDL_SetWindowRelativeMouseMode(window, true);
    }

    std::cout << "[Malazan3D] Phase 5 FP-ARPG Ready on GPU: " << vk.gpu_name()
              << " | Hostiles: " << rpg.alive_hostile_count()
              << " | GasLamps: " << rpg.gas_lamps().size()
              << " | SkinnedActors: " << rpg.skinned_actor_count()
              << " | BonePool: " << malazan3d::FirstPersonCombat::kSkelBonePoolSize
              << " | PBRMaps: " << (gltf_tex_ptr ? "Alb" : "-") << "/" << (gltf_nrm_ptr ? "Nrm" : "-") << "/" << (gltf_mr_ptr ? "ORM" : "-")
              << " | Audio: " << (combat_audio.is_ready() ? "SDL3 Stereo Synth" : "Silent") << "\n"
              << "[Controls] Enter/左鍵 開始 | WASD 移動 | Shift 衝刺 | Space 跳躍 | Q 閃避 | E 踢擊破防 | 左鍵 輕擊/長按蓄力重斬/處決 | 右鍵 格擋/彈反\n"
              << "           C 藍火魔劍附魔 | X 暗影閃現(背刺) | Tab/中鍵 軟鎖定 | 1-4 切武器 | F 暗影球 | G 莫蘭斯彈 | R 重置 | V 自由視角 | Esc 退出\n";

    malazan3d::Camera camera;
    camera.set_mode(malazan3d::CameraMode::FreeFly);
    rpg.apply_to_camera(camera);

    auto active_preset = malazan3d::WarrenSpellPreset::BlueFireGas;
    bool running = true;
    bool lmb_held = false;
    bool rmb_held = false;
    float burst_flash = 0.0f;
    glm::vec3 burst_pos = scene.rift_origin;

    Uint64 prev_ticks = SDL_GetPerformanceCounter();
    const double freq = static_cast<double>(SDL_GetPerformanceFrequency());
    float elapsed = 0.0f;
    float fps_accum = 0.0f;
    int fps_frames = 0;

    const glm::vec3 moon_dir = glm::normalize(glm::vec3(-0.38f, -0.78f, -0.49f));
    const glm::mat4 light_vp = compute_moon_light_vp(moon_dir);

    malazan3d::SkinningUBO skin_ubo{};
    glm::vec3 cur_fog_color = malazan3d::FirstPersonCombat::zone_fog_color(rpg.current_zone());
    float cur_fog_density = malazan3d::FirstPersonCombat::zone_fog_density(rpg.current_zone());
    glm::vec4 cur_sun_ambient = malazan3d::FirstPersonCombat::zone_sun_ambient(rpg.current_zone());

    while (running) {
        const Uint64 now_ticks = SDL_GetPerformanceCounter();
        const float dt = std::min(static_cast<float>(static_cast<double>(now_ticks - prev_ticks) / freq), 0.05f);
        prev_ticks = now_ticks;
        elapsed += dt;
        fps_accum += dt;
        fps_frames++;

        float trigger_burst = 0.0f;
        malazan3d::PlayerInputState input{};

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) {
                running = false;
            } else if (ev.type == SDL_EVENT_WINDOW_RESIZED || ev.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
                vk.request_resize();
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                if (ev.button.button == SDL_BUTTON_LEFT) {
                    lmb_held = true;
                    if (!mouse_captured && !free_fly_mode) {
                        mouse_captured = true;
                        SDL_SetWindowRelativeMouseMode(window, true);
                    } else if (!free_fly_mode) {
                        if (rpg.battle_phase() == malazan3d::BattlePhase::Briefing) {
                            rpg.start_battle();
                        } else {
                            input.primary_attack_pressed = true;
                        }
                    }
                } else if (ev.button.button == SDL_BUTTON_MIDDLE) {
                    if (!free_fly_mode) input.lock_toggle_pressed = true;
                } else if (ev.button.button == SDL_BUTTON_RIGHT) {
                    rmb_held = true;
                    if (free_fly_mode) {
                        SDL_SetWindowRelativeMouseMode(window, true);
                    }
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP) {
                if (ev.button.button == SDL_BUTTON_LEFT) {
                    lmb_held = false;
                } else if (ev.button.button == SDL_BUTTON_RIGHT) {
                    rmb_held = false;
                    if (free_fly_mode) {
                        SDL_SetWindowRelativeMouseMode(window, false);
                    }
                }
            } else if (ev.type == SDL_EVENT_MOUSE_MOTION) {
                if (free_fly_mode) {
                    if (rmb_held) {
                        camera.rotate(ev.motion.xrel * 0.0028f, -ev.motion.yrel * 0.0028f);
                    }
                } else if (mouse_captured) {
                    rpg.rotate_look(ev.motion.xrel * 0.0026f, -ev.motion.yrel * 0.0026f);
                }
            } else if (ev.type == SDL_EVENT_MOUSE_WHEEL) {
                if (free_fly_mode) {
                    camera.adjust_speed(ev.wheel.y);
                } else if (ev.wheel.y > 0.1f) {
                    rpg.cycle_weapon_slot(1);
                } else if (ev.wheel.y < -0.1f) {
                    rpg.cycle_weapon_slot(-1);
                }
            } else if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
                if (ev.key.key == SDLK_ESCAPE) {
                    if (mouse_captured && !free_fly_mode) {
                        mouse_captured = false;
                        SDL_SetWindowRelativeMouseMode(window, false);
                    } else {
                        running = false;
                    }
                } else if (ev.key.key == SDLK_V) {
                    free_fly_mode = !free_fly_mode;
                    mouse_captured = !free_fly_mode;
                    SDL_SetWindowRelativeMouseMode(window, mouse_captured);
                } else if (ev.key.key == SDLK_1) {
                    rpg.select_weapon_slot(malazan3d::WeaponSlot::Blade);
                } else if (ev.key.key == SDLK_2) {
                    rpg.select_weapon_slot(malazan3d::WeaponSlot::MeanasBolt);
                    active_preset = malazan3d::WarrenSpellPreset::MeanasShadow;
                } else if (ev.key.key == SDLK_3) {
                    rpg.select_weapon_slot(malazan3d::WeaponSlot::MoranthBomb);
                    active_preset = malazan3d::WarrenSpellPreset::TelasFirestorm;
                } else if (ev.key.key == SDLK_4) {
                    rpg.select_weapon_slot(malazan3d::WeaponSlot::BlueFire);
                    active_preset = malazan3d::WarrenSpellPreset::BlueFireGas;
                } else if (ev.key.key == SDLK_SPACE) {
                    if (!free_fly_mode) input.jump_pressed = true;
                } else if (ev.key.key == SDLK_Q) {
                    if (!free_fly_mode) input.dodge_pressed = true;
                } else if (ev.key.key == SDLK_E) {
                    if (!free_fly_mode) input.kick_pressed = true;
                } else if (ev.key.key == SDLK_TAB) {
                    if (!free_fly_mode) input.lock_toggle_pressed = true;
                } else if (ev.key.key == SDLK_X) {
                    if (!free_fly_mode) input.shadow_blink_pressed = true;
                } else if (ev.key.key == SDLK_C) {
                    if (!free_fly_mode) input.blade_infuse_pressed = true;
                } else if (ev.key.key == SDLK_F) {
                    if (!free_fly_mode) input.quick_warren_pressed = true;
                } else if (ev.key.key == SDLK_G) {
                    if (!free_fly_mode) input.quick_bomb_pressed = true;
                } else if (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER) {
                    if (!free_fly_mode) rpg.start_battle();
                } else if (ev.key.key == SDLK_R) {
                    rpg.reset_encounter(true);
                }
            }
        }

        const bool* keys = SDL_GetKeyboardState(nullptr);
        const float fwd = (keys[SDL_SCANCODE_W] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_S] ? 1.0f : 0.0f);
        const float right = (keys[SDL_SCANCODE_D] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_A] ? 1.0f : 0.0f);
        const float up = (keys[SDL_SCANCODE_E] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_Q] ? 1.0f : 0.0f);
        const bool sprint = keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT];

        if (free_fly_mode) {
            camera.move_local(fwd, right, up, dt, sprint);
        } else {
            input.move_forward = fwd;
            input.move_right = right;
            input.sprint = sprint;
            input.primary_attack_held = lmb_held;
            input.block_held = rmb_held;
        }

        if (has_gltf_skin) {
            loaded_asset.skeleton.evaluate(elapsed, skin_ubo, 0);
        }

        rpg.update(dt, elapsed, input, skin_ubo);
        if (!free_fly_mode) {
            rpg.apply_to_camera(camera);
        }

        for (const auto& sfx : rpg.consume_sfx_events()) {
            combat_audio.play(sfx);
        }
        for (const auto& vfx : rpg.consume_vfx_events()) {
            active_preset = vfx.preset;
            burst_pos = vfx.world_pos;
            trigger_burst = std::max(trigger_burst, vfx.power);
            burst_flash = 1.0f;
        }

        const auto ext = vk.swapchain_extent();
        camera.set_perspective(
            free_fly_mode ? 55.0f : 68.0f,
            static_cast<float>(ext.width) / std::max(1.0f, static_cast<float>(ext.height)),
            0.08f,
            180.0f
        );

        malazan3d::SceneUBO ubo{};
        ubo.view = camera.view_matrix();
        ubo.proj = camera.proj_matrix();
        ubo.view_proj = camera.view_proj_matrix();
        ubo.inv_view_proj = glm::inverse(ubo.view_proj);
        ubo.light_view_proj = light_vp;
        ubo.camera_pos_time = {camera.position(), elapsed};
        ubo.sun_dir_intensity = {moon_dir, 0.52f};
        const auto cur_zone = malazan3d::FirstPersonCombat::zone_at(camera.position());
        const float atm_blend = std::clamp(dt * 2.5f, 0.0f, 1.0f);
        cur_fog_color = glm::mix(cur_fog_color, malazan3d::FirstPersonCombat::zone_fog_color(cur_zone), atm_blend);
        cur_fog_density = glm::mix(cur_fog_density, malazan3d::FirstPersonCombat::zone_fog_density(cur_zone), atm_blend);
        cur_sun_ambient = glm::mix(cur_sun_ambient, malazan3d::FirstPersonCombat::zone_sun_ambient(cur_zone), atm_blend);
        ubo.sun_color_ambient = cur_sun_ambient;
        ubo.fog_color_density = {cur_fog_color, cur_fog_density};

        uint32_t light_idx = 0;
        for (size_t i = 0; i < scene.lanterns.size() && light_idx < malazan3d::kMaxDynamicLights; ++i) {
            const float flicker = 1.0f + 0.12f * std::sin(elapsed * 7.3f + static_cast<float>(i) * 1.9f)
                                       + 0.06f * std::cos(elapsed * 15.1f + static_cast<float>(i));
            ubo.lights[light_idx].position_radius = {scene.lanterns[i].position, scene.lanterns[i].radius};
            ubo.lights[light_idx].color_intensity = {scene.lanterns[i].color, scene.lanterns[i].base_intensity * flicker};
            light_idx++;
        }

        const glm::vec3 spell_col = preset_light_color(active_preset);
        const float rift_pulse = 1.0f + 0.22f * std::sin(elapsed * 4.2f);
        ubo.lights[light_idx].position_radius = {scene.rift_origin + glm::vec3(0.0f, 0.4f, 0.0f), 19.0f};
        ubo.lights[light_idx].color_intensity = {spell_col, 16.0f * rift_pulse};
        light_idx++;

        // Dynamic lights from flying Warren/Moranth projectiles
        rpg.append_dynamic_lights(ubo.lights, light_idx, malazan3d::kMaxDynamicLights);

        if (burst_flash > 0.01f && light_idx < malazan3d::kMaxDynamicLights) {
            ubo.lights[light_idx].position_radius = {burst_pos, 26.0f};
            ubo.lights[light_idx].color_intensity = {spell_col, 82.0f * burst_flash};
            light_idx++;
            burst_flash = std::max(0.0f, burst_flash - dt * 2.2f);
        }

        ubo.light_count_preset = {light_idx, static_cast<uint32_t>(active_preset), 0, 0};

        malazan3d::ParticleComputePush part_pc{};
        part_pc.emitter_origin_dt = {scene.rift_origin, dt};
        part_pc.burst_origin_power = {burst_pos, trigger_burst};
        part_pc.time = elapsed;
        part_pc.particle_count = malazan3d::kDefaultParticleCount;
        part_pc.spell_preset = static_cast<uint32_t>(active_preset);
        part_pc.curl_strength = 3.2f;

        malazan3d::PostProcessPush post_pc{};
        post_pc.exposure = 0.92f;
        post_pc.bloom_strength = 0.18f;
        post_pc.threshold = 1.85f;
        post_pc.horizontal = 1;
        post_pc.damage_vignette = std::clamp(rpg.player().damage_flash * 2.1f, 0.0f, 1.0f);
        post_pc.hit_marker = std::clamp(rpg.player().hit_marker_timer * 4.5f, 0.0f, 1.0f);
        post_pc.hud_aspect = static_cast<float>(ext.width) / std::max(1.0f, static_cast<float>(ext.height));
        post_pc.hp_ratio = std::clamp(rpg.player().hp / std::max(1.0f, rpg.player().max_hp), 0.0f, 1.0f);
        post_pc.stamina_ratio = std::clamp(rpg.player().stamina / std::max(1.0f, rpg.player().max_stamina), 0.0f, 1.0f);
        post_pc.mana_ratio = std::clamp(rpg.player().mana / std::max(1.0f, rpg.player().max_mana), 0.0f, 1.0f);
        post_pc.parry_flash = std::clamp(rpg.player().parry_flash, 0.0f, 1.0f);
        post_pc.active_slot = static_cast<int32_t>(rpg.player().active_slot);
        post_pc.cast_flash = std::clamp(rpg.player().cast_flash, 0.0f, 1.0f);
        post_pc.blocking_alpha = std::clamp(rpg.player().block_alpha, 0.0f, 1.0f);
        post_pc.charge_ratio = std::clamp(rpg.player().heavy_charge, 0.0f, 1.0f);
        post_pc.hit_dir_angle = rpg.player().hit_dir_angle;
        post_pc.hit_dir_alpha = std::clamp(rpg.player().hit_dir_alpha, 0.0f, 1.0f);
        const int fidx = rpg.focused_target_index();
        if (!free_fly_mode && fidx >= 0 && fidx < static_cast<int>(rpg.actors().size())) {
            const auto& tgt = rpg.actors()[static_cast<size_t>(fidx)];
            post_pc.target_hp_ratio = std::clamp(tgt.hp / std::max(1.0f, tgt.max_hp), 0.0f, 1.0f);
            post_pc.target_posture_ratio = std::clamp(tgt.posture / std::max(1.0f, tgt.max_posture), 0.0f, 1.0f);
            int32_t flags = 1;
            if (tgt.ai_state == malazan3d::EnemyAIState::Exposed) flags |= 2;
            if (tgt.blocking) flags |= 4;
            if (tgt.ai_state == malazan3d::EnemyAIState::Windup && tgt.attack_unblockable) flags |= 8;
            if (tgt.is_boss && tgt.boss_phase >= 2) flags |= 16;
            post_pc.target_flags = flags;
        }
        post_pc.warren_stress = std::clamp(rpg.player().warren_stress / 100.0f, 0.0f, 1.0f);
        post_pc.infusion_ratio = std::clamp(rpg.player().blade_infusion_timer / 8.0f, 0.0f, 1.0f);
        int32_t sflags = 0;
        if (rpg.player().warren_overheated) sflags |= 1;
        if (rpg.is_warren_overcharged()) sflags |= 2;
        if (rpg.player().shadow_blink_cooldown <= 0.0f && !rpg.player().warren_overheated) sflags |= 4;
        post_pc.spell_flags = sflags;
        const int alert_lvl = rpg.enemy_windup_alert_level();
        if (free_fly_mode) {
            post_pc.crosshair_mode = 0;
        } else if (alert_lvl >= 2) {
            post_pc.crosshair_mode = 4; // Crimson unblockable cleave alert
        } else if (alert_lvl == 1) {
            post_pc.crosshair_mode = 3; // Amber parriable attack alert
        } else if (rpg.player().blocking) {
            post_pc.crosshair_mode = 2;
        } else {
            post_pc.crosshair_mode = 1;
        }

        if (!vk.draw_frame(ubo, part_pc, post_pc, &skin_ubo, true)) {
            std::cerr << "[Malazan3D] Frame draw error.\n";
            break;
        }

        if (fps_accum >= 0.35f) {
            const float avg_fps = static_cast<float>(fps_frames) / fps_accum;
            const float avg_ms = (fps_accum * 1000.0f) / std::max(1, fps_frames);
            char perf_buf[64];
            std::snprintf(perf_buf, sizeof(perf_buf), "%.0f FPS (%.2f ms)", avg_fps, avg_ms);
            const char* mode_tag = free_fly_mode ? "[自由視角]" : "[第一人稱RPG]";
            const std::string title =
                "Malazan 3D " + std::string(mode_tag) + " [" + vk.gpu_name() + "] " + perf_buf +
                loaded_model_tag + " | " + rpg.hud_status_line();
            SDL_SetWindowTitle(window, title.c_str());
            fps_accum = 0.0f;
            fps_frames = 0;
        }
    }

    combat_audio.shutdown();
    vk.shutdown();
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
