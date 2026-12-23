#include "assets/GltfLoader.hpp"
#include "core/Types.hpp"
#include "rhi/VulkanContext.hpp"
#include "scene/Camera.hpp"
#include "scene/ProceduralMesh.hpp"
#include "tactical/TacticalBridge.hpp"

#include <SDL3/SDL.h>
#include <glm/gtc/matrix_transform.hpp>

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
        "Malazan 3D Phase 4 (Vulkan 1.2 + 3D Tactical Isometric + Live malazan-engine ECS)",
        1280, 720,
        SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY
    );
    if (!window) {
        std::cerr << "[Malazan3D] SDL_CreateWindow failed: " << SDL_GetError() << "\n";
        SDL_Quit();
        return 1;
    }

    auto scene = malazan3d::build_darujhistan_courtyard();

    // Phase 4: Initialize live malazan-engine ECS tactical battlefield and append 3D rooftops, actors, and rings
    malazan3d::TacticalBridge tactical;
    tactical.initialize();
    tactical.append_tactical_geometry(scene);

    std::string loaded_model_tag;
    malazan3d::GltfLoadResult loaded_asset{};
    const malazan3d::TextureImageData* gltf_tex_ptr = nullptr;

    if (use_demo_rig) {
        loaded_asset = malazan3d::GltfLoader::build_demo_arcane_sentinel(glm::vec3(0.0f, 0.30f, 2.65f));
        malazan3d::GltfLoader::append_mesh(scene.mesh, loaded_asset.mesh);
        if (loaded_asset.has_base_color_texture) {
            gltf_tex_ptr = &loaded_asset.base_color_texture;
        }
        loaded_model_tag = " | DemoRig";
        std::cout << "[Malazan3D] Loaded built-in 3-bone animated Arcane Sentinel (--demo-rig)\n";
    } else if (!model_path.empty()) {
        loaded_asset = malazan3d::GltfLoader::load_file(model_path);
        if (loaded_asset.ok) {
            malazan3d::GltfLoader::normalize_and_ground(loaded_asset, 2.35f, glm::vec3(0.0f, 0.30f, 2.65f));
            malazan3d::GltfLoader::append_mesh(scene.mesh, loaded_asset.mesh);
            if (loaded_asset.has_base_color_texture) {
                gltf_tex_ptr = &loaded_asset.base_color_texture;
            }
            loaded_model_tag = " | glTF: " + model_path.filename().string();
            std::cout << "[Malazan3D] Loaded glTF 2.0 asset: " << model_path
                      << " (" << loaded_asset.mesh.vertices.size() << " verts, "
                      << (loaded_asset.mesh.indices.size() / 3) << " tris)\n";
        } else {
            std::cerr << "[Malazan3D] Failed to load glTF '" << model_path << "': " << loaded_asset.error << "\n";
        }
    }

    const auto shader_dir = resolve_shader_dir(argc > 0 ? argv[0] : nullptr);

    malazan3d::VulkanContext vk;
    if (!vk.init(window, shader_dir, scene, gltf_tex_ptr)) {
        std::cerr << "[Malazan3D] Vulkan initialization failed.\n";
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    const bool has_gltf_skin = loaded_asset.ok && loaded_asset.skeleton.has_skin();

    std::cout << "[Malazan3D] Ready on GPU: " << vk.gpu_name()
              << " | Tactical ECS Actors: " << tactical.alive_actor_count()
              << " | ShadowMap: " << malazan3d::kShadowMapSize << "x" << malazan3d::kShadowMapSize << " (live tactical)\n"
              << "[Controls] [V] 切换战术/自由视角 | [左键] 移动/锁定目标 | [方向键] 战术移动 | [F] 沃伦法术 | [G] 莫兰斯炸药 | [R] 屋顶伏击 | [Y] 切换小队 | [H] 警戒 | [Space] 待命 | [C] 聚焦主角 | [1/2/3] 粒子预设\n";

    malazan3d::Camera camera;
    if (start_free_fly) {
        camera.set_mode(malazan3d::CameraMode::FreeFly);
        camera.look_at({0.0f, 4.4f, 15.2f}, {0.0f, 2.1f, 0.0f});
    } else {
        camera.set_mode(malazan3d::CameraMode::TacticalIsometric);
        camera.focus_tactical(tactical.controlled_world_pos(), true);
    }

    auto active_preset = malazan3d::WarrenSpellPreset::BlueFireGas;
    bool running = true;
    bool looking = false;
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

    while (running) {
        const Uint64 now_ticks = SDL_GetPerformanceCounter();
        const float dt = std::min(static_cast<float>(static_cast<double>(now_ticks - prev_ticks) / freq), 0.05f);
        prev_ticks = now_ticks;
        elapsed += dt;
        fps_accum += dt;
        fps_frames++;

        float trigger_burst = 0.0f;

        int win_w = 1280, win_h = 720;
        SDL_GetWindowSize(window, &win_w, &win_h);
        const float fwin_w = static_cast<float>(std::max(1, win_w));
        const float fwin_h = static_cast<float>(std::max(1, win_h));

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) {
                running = false;
            } else if (ev.type == SDL_EVENT_WINDOW_RESIZED || ev.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
                vk.request_resize();
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_RIGHT) {
                looking = true;
                SDL_SetWindowRelativeMouseMode(window, true);
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && ev.button.button == SDL_BUTTON_RIGHT) {
                looking = false;
                SDL_SetWindowRelativeMouseMode(window, false);
            } else if (ev.type == SDL_EVENT_MOUSE_MOTION) {
                if (looking) {
                    if (camera.mode() == malazan3d::CameraMode::TacticalIsometric) {
                        camera.orbit_tactical(ev.motion.xrel * 0.0045f, ev.motion.yrel * 0.0035f);
                    } else {
                        camera.rotate(ev.motion.xrel * 0.0028f, -ev.motion.yrel * 0.0028f);
                    }
                } else if (camera.mode() == malazan3d::CameraMode::TacticalIsometric) {
                    const float pick_y = malazan3d::TacticalBridge::elevation_to_y(tactical.controlled_elevation());
                    auto hit = camera.screen_to_plane(ev.motion.x, ev.motion.y, fwin_w, fwin_h, pick_y);
                    tactical.set_hover_world_pos(hit);
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT) {
                if (camera.mode() == malazan3d::CameraMode::TacticalIsometric) {
                    // Try controlled elevation first, fallback to street plane
                    const float pick_y = malazan3d::TacticalBridge::elevation_to_y(tactical.controlled_elevation());
                    auto hit = camera.screen_to_plane(ev.button.x, ev.button.y, fwin_w, fwin_h, pick_y);
                    if (!hit.has_value() || !tactical.world_to_grid(*hit).has_value()) {
                        hit = camera.screen_to_plane(ev.button.x, ev.button.y, fwin_w, fwin_h, malazan3d::TacticalBridge::kStreetY);
                    }
                    if (hit.has_value()) {
                        if (auto tile = tactical.world_to_grid(*hit); tile.has_value()) {
                            tactical.handle_tile_click(*tile);
                        }
                    }
                }
            } else if (ev.type == SDL_EVENT_MOUSE_WHEEL) {
                if (camera.mode() == malazan3d::CameraMode::TacticalIsometric) {
                    camera.zoom_tactical(ev.wheel.y);
                } else {
                    camera.adjust_speed(ev.wheel.y);
                }
            } else if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
                if (ev.key.key == SDLK_ESCAPE) running = false;
                else if (ev.key.key == SDLK_V) {
                    camera.toggle_mode();
                    if (camera.mode() == malazan3d::CameraMode::TacticalIsometric) {
                        camera.focus_tactical(tactical.controlled_world_pos(), false);
                    }
                }
                else if (ev.key.key == SDLK_C) {
                    camera.focus_tactical(tactical.controlled_world_pos(), false);
                }
                else if (ev.key.key == SDLK_1) active_preset = malazan3d::WarrenSpellPreset::BlueFireGas;
                else if (ev.key.key == SDLK_2) active_preset = malazan3d::WarrenSpellPreset::MeanasShadow;
                else if (ev.key.key == SDLK_3) active_preset = malazan3d::WarrenSpellPreset::TelasFirestorm;
                else if (ev.key.key == SDLK_UP)    tactical.dispatch_action(Malazan::GameAction::MoveNorth);
                else if (ev.key.key == SDLK_DOWN)  tactical.dispatch_action(Malazan::GameAction::MoveSouth);
                else if (ev.key.key == SDLK_LEFT)  tactical.dispatch_action(Malazan::GameAction::MoveWest);
                else if (ev.key.key == SDLK_RIGHT) tactical.dispatch_action(Malazan::GameAction::MoveEast);
                else if (ev.key.key == SDLK_F)     tactical.dispatch_action(Malazan::GameAction::CastWarren);
                else if (ev.key.key == SDLK_G)     tactical.dispatch_action(Malazan::GameAction::ThrowMoranth);
                else if (ev.key.key == SDLK_R)     tactical.dispatch_action(Malazan::GameAction::PlungingAmbush);
                else if (ev.key.key == SDLK_H)     tactical.dispatch_action(Malazan::GameAction::Overwatch);
                else if (ev.key.key == SDLK_Y) {
                    tactical.dispatch_action(Malazan::GameAction::CycleSquad);
                    if (camera.mode() == malazan3d::CameraMode::TacticalIsometric) {
                        camera.focus_tactical(tactical.controlled_world_pos(), false);
                    }
                }
                else if (ev.key.key == SDLK_SPACE) {
                    if (camera.mode() == malazan3d::CameraMode::TacticalIsometric) {
                        tactical.dispatch_action(Malazan::GameAction::Wait);
                    } else {
                        trigger_burst = 1.0f;
                        burst_flash = 1.0f;
                        burst_pos = camera.position() + camera.forward() * 6.5f;
                        burst_pos.y = std::max(burst_pos.y, 1.4f);
                    }
                }
            }
        }

        // Consume any 3D GPU particle bursts emitted by real ECS Warren spells / Moranth bombs
        for (const auto& vfx : tactical.consume_vfx_events()) {
            active_preset = vfx.preset;
            burst_pos = vfx.world_pos;
            trigger_burst = std::max(trigger_burst, vfx.power);
            burst_flash = 1.0f;
        }

        const bool* keys = SDL_GetKeyboardState(nullptr);
        const float fwd = (keys[SDL_SCANCODE_W] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_S] ? 1.0f : 0.0f);
        const float right = (keys[SDL_SCANCODE_D] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_A] ? 1.0f : 0.0f);
        const float up = (keys[SDL_SCANCODE_E] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_Q] ? 1.0f : 0.0f);
        const bool sprint = keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT];

        if (camera.mode() == malazan3d::CameraMode::TacticalIsometric) {
            camera.pan_tactical(fwd, right, dt, sprint);
            if (std::abs(up) > 0.01f) {
                camera.orbit_tactical(up * 1.45f * dt, 0.0f);
            }
            camera.update(dt);
        } else {
            camera.move_local(fwd, right, up, dt, sprint);
        }

        const auto ext = vk.swapchain_extent();
        camera.set_perspective(
            camera.mode() == malazan3d::CameraMode::TacticalIsometric ? 44.0f : 55.0f,
            static_cast<float>(ext.width) / std::max(1.0f, static_cast<float>(ext.height)),
            0.1f,
            180.0f
        );

        malazan3d::SceneUBO ubo{};
        ubo.view = camera.view_matrix();
        ubo.proj = camera.proj_matrix();
        ubo.view_proj = camera.view_proj_matrix();
        ubo.inv_view_proj = glm::inverse(ubo.view_proj);
        ubo.light_view_proj = light_vp;
        ubo.camera_pos_time = {camera.position(), elapsed};
        ubo.sun_dir_intensity = {moon_dir, 0.95f};
        ubo.sun_color_ambient = {0.48f, 0.64f, 0.96f, 0.06f};
        ubo.fog_color_density = {0.010f, 0.020f, 0.042f, 0.016f};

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
        ubo.lights[light_idx].color_intensity = {spell_col, 32.0f * rift_pulse};
        light_idx++;

        // Warm tactical lantern light tracking the controlled squad member
        if (light_idx < malazan3d::kMaxDynamicLights) {
            ubo.lights[light_idx].position_radius = {tactical.controlled_world_pos() + glm::vec3(0.0f, 1.8f, 0.0f), 11.0f};
            ubo.lights[light_idx].color_intensity = {0.26f, 0.85f, 1.00f, 16.0f};
            light_idx++;
        }

        if (burst_flash > 0.01f && light_idx < malazan3d::kMaxDynamicLights) {
            ubo.lights[light_idx].position_radius = {burst_pos, 24.0f};
            ubo.lights[light_idx].color_intensity = {spell_col, 75.0f * burst_flash};
            light_idx++;
            burst_flash = std::max(0.0f, burst_flash - dt * 2.2f);
        }

        ubo.light_count_preset = {light_idx, static_cast<uint32_t>(active_preset), 0, 0};

        // Evaluate optional glTF rig into slots [0..63] and live tactical actors into slots [64..114]
        if (has_gltf_skin) {
            loaded_asset.skeleton.evaluate(elapsed, skin_ubo, 0);
        }
        tactical.update(dt, elapsed, skin_ubo);

        malazan3d::ParticleComputePush part_pc{};
        part_pc.emitter_origin_dt = {scene.rift_origin, dt};
        part_pc.burst_origin_power = {burst_pos, trigger_burst};
        part_pc.time = elapsed;
        part_pc.particle_count = malazan3d::kDefaultParticleCount;
        part_pc.spell_preset = static_cast<uint32_t>(active_preset);
        part_pc.curl_strength = 3.2f;

        malazan3d::PostProcessPush post_pc{};
        post_pc.exposure = 1.08f;
        post_pc.bloom_strength = 0.34f;
        post_pc.threshold = 1.35f;
        post_pc.horizontal = 1;

        if (!vk.draw_frame(ubo, part_pc, post_pc, &skin_ubo, true)) {
            std::cerr << "[Malazan3D] Frame draw error.\n";
            break;
        }

        if (fps_accum >= 0.45f) {
            const float avg_fps = static_cast<float>(fps_frames) / fps_accum;
            const float avg_ms = (fps_accum * 1000.0f) / std::max(1, fps_frames);
            char perf_buf[64];
            std::snprintf(perf_buf, sizeof(perf_buf), "%.0f FPS (%.2f ms)", avg_fps, avg_ms);
            const char* mode_tag = (camera.mode() == malazan3d::CameraMode::TacticalIsometric) ? "[战术视角]" : "[自由漫游]";
            const std::string title =
                "Malazan 3D " + std::string(mode_tag) + " [" + vk.gpu_name() + "] " + perf_buf +
                loaded_model_tag + " | " + tactical.hud_status_line();
            SDL_SetWindowTitle(window, title.c_str());
            fps_accum = 0.0f;
            fps_frames = 0;
        }
    }

    vk.shutdown();
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
