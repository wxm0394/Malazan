#pragma once
#include <SDL3/SDL.h>
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "World/DarujhistanMap.hpp"
#include "World/WorldSector.hpp"
#include "Render/Font8x8.hpp"
#include "Render/SpriteAtlas.hpp"
#include "Render/AudioSystem.hpp"
#include "Render/ScreenEffects.hpp"
#include "Systems/VfxSystem.hpp"
#include "Render/ViewportState.hpp"
#include "Render/IsoWorldRenderer.hpp"
#include "Render/HudRenderer.hpp"
#include "Render/MinimapRenderer.hpp"
#include "Render/ModalRenderer.hpp"
#include "Render/ViewportInputHandler.hpp"

#include <algorithm>
#include <string>

namespace Malazan {

class GameViewport {
public:
    GameViewport(int width = 1440, int height = 860) {
        m_vp.width = width;
        m_vp.height = height;
    }

    ~GameViewport() {
        m_audio.shutdown();
        SpriteAtlas::shutdown();
        FontRenderer::shutdown_ttf();
        if (m_renderer) SDL_DestroyRenderer(m_renderer);
        if (m_window) SDL_DestroyWindow(m_window);
        SDL_Quit();
    }

    bool init() {
        if (!SDL_Init(SDL_INIT_VIDEO)) {
            SDL_Log("SDL_Init failed: %s", SDL_GetError());
            return false;
        }

        m_window = SDL_CreateWindow(
            "Malazan: Gardens of the Moon - Darujhistan Tactical Core (Phase 15)",
            m_vp.width, m_vp.height,
            SDL_WINDOW_RESIZABLE
        );
        if (!m_window) {
            SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
            return false;
        }

        m_renderer = SDL_CreateRenderer(m_window, nullptr);
        if (!m_renderer) {
            SDL_Log("SDL_CreateRenderer failed: %s", SDL_GetError());
            return false;
        }

        sync_window_size();

        FontRenderer::init_ttf();
        bool atlas_ok = SpriteAtlas::init(m_renderer);
        bool audio_ok = m_audio.init();
        m_vp.add_log("=== 达鲁基斯坦 (Darujhistan) 战术视口已启动 [Phase 15] ===");
        m_vp.add_log(audio_ok ? "[音频引擎] SDL3 原生音效与动态 BGM 已启用 ([V] 静音切换)" : "[音频引擎] 静音降级模式");
        m_vp.add_log(FontRenderer::is_ttf_active()
            ? "[字体引擎] 已启用 SDL3_ttf 原生 UTF-8 中文渲染: " + FontRenderer::active_font_path()
            : "[字体引擎] 当前使用内置 8x8 点阵字库（安装 libsdl3-ttf-dev 可开启窗口原生中文渲染）");
        m_vp.add_log(atlas_ok
            ? "[精灵图集] 已加载 SDL3 原生像素图集 ([F3] 切换 像素图集 / 2.5D 矢量模式)"
            : "[精灵图集] 未找到 .bmp 图集，自动回退至 2.5D 矢量渲染模式");
        m_vp.add_log("[F1] 操作指南 | [F2] 新手引导 | [F3] 图集/矢量切换 | [F4] 敌人视野扇区与巡逻意图");
        m_vp.add_log("[P] 穿过附近金色传送门实现多区块无缝切图 (凤凰客栈 / 古墓 / 丘陵 / 西蒙迪庄园 / 蓝湖畔)");
        m_vp.add_log("[TAB] 循环切换 街面 / 屋顶 / 地下墓穴 立体层级视口 | [G] 上下穿行下水道铁格栅梯");
        m_vp.add_log("[F5] 全实体快速存档 | [F9] 全实体快速读档 | [E] NPC 对话 | [8/X] 德拉格尼普尔");
        m_vp.add_log("[左键] 点击寻路/选目标/点选按钮与小地图 | [右键] 取消锁定 | [W,A,S,D] 移动/飞跃");
        return true;
    }

    void add_log(const std::string& msg) {
        m_vp.add_log(msg);
    }

    void run(Registry& reg, WorldManager& world, WorldState& state,
             Entity player_kalam, Entity quick_ben, Entity claw_agent) {
        m_vp.world = &world;
        bool running = true;
        SDL_Event event;
        float pulse_timer = 0.0f;

        if (reg.has<PositionComponent>(player_kalam)) {
            m_vp.view_elevation = reg.get<PositionComponent>(player_kalam).elevation;
        }
        m_vp.add_log(world.active_sector().loaded_from_tiled()
            ? "[地图管线] 已从 Tiled JSON (.tmj) 加载达鲁基斯坦 5 大区块立体地图"
            : "[地图管线] 使用内置程序化地形布局（未检测到 .tmj 文件）");
        if (state.narrative.chronicle.empty()) {
            std::vector<std::string> ologs;
            NarrativeSystem::seed_opening_chronicle(state, ologs);
            for (const auto& ol : ologs) m_vp.add_log(ol);
        }
        m_vp.update_fov(reg, m_vp.world->active_map(), player_kalam);

        while (running) {
            pulse_timer += 0.05f;
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_EVENT_QUIT) {
                    running = false;
                } else if (event.type == SDL_EVENT_WINDOW_RESIZED ||
                           event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
                    sync_window_size();
                } else if (event.type == SDL_EVENT_KEY_DOWN) {
                    ViewportInputHandler::handle_key(
                        event.key.key, m_vp, reg, m_vp.world->active_map(), state,
                        player_kalam, quick_ben, claw_agent
                    );
                } else if (event.type == SDL_EVENT_MOUSE_MOTION) {
                    ViewportInputHandler::handle_mouse_motion(
                        event.motion.x, event.motion.y, m_vp, m_vp.world->active_map()
                    );
                } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                    ViewportInputHandler::handle_mouse_click(
                        event.button.x, event.button.y, event.button.button,
                        m_vp, reg, m_vp.world->active_map(), state,
                        player_kalam, quick_ben, claw_agent
                    );
                }
            }
            if (m_vp.request_quit) {
                running = false;
                break;
            }
            render(reg, m_vp.world->active_map(), state, player_kalam, quick_ben, claw_agent, pulse_timer);
            SDL_Delay(16);
        }
        m_vp.world = nullptr;
    }

    void run(Registry& reg, DarujhistanMap& map, WorldState& state,
             Entity player_kalam, Entity quick_ben, Entity claw_agent) {
        bool running = true;
        SDL_Event event;
        float pulse_timer = 0.0f;

        m_vp.update_fov(reg, map, player_kalam);

        while (running) {
            pulse_timer += 0.05f;
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_EVENT_QUIT) {
                    running = false;
                } else if (event.type == SDL_EVENT_WINDOW_RESIZED ||
                           event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
                    sync_window_size();
                } else if (event.type == SDL_EVENT_KEY_DOWN) {
                    ViewportInputHandler::handle_key(
                        event.key.key, m_vp, reg, map, state,
                        player_kalam, quick_ben, claw_agent
                    );
                } else if (event.type == SDL_EVENT_MOUSE_MOTION) {
                    ViewportInputHandler::handle_mouse_motion(
                        event.motion.x, event.motion.y, m_vp, map
                    );
                } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                    ViewportInputHandler::handle_mouse_click(
                        event.button.x, event.button.y, event.button.button,
                        m_vp, reg, map, state,
                        player_kalam, quick_ben, claw_agent
                    );
                }
            }
            if (m_vp.request_quit) {
                running = false;
                break;
            }
            render(reg, map, state, player_kalam, quick_ben, claw_agent, pulse_timer);
            SDL_Delay(16);
        }
    }

private:
    void sync_window_size() {
        if (!m_window) return;
        int w = 0;
        int h = 0;
        if (SDL_GetWindowSize(m_window, &w, &h) && w > 0 && h > 0) {
            m_vp.width = w;
            m_vp.height = h;
        }
    }

    void render(Registry& reg, DarujhistanMap& map, WorldState& state,
                Entity kalam, Entity quick_ben, Entity claw, float pulse) {
        SDL_SetRenderDrawColor(m_renderer, 10, 13, 18, 255);
        SDL_RenderClear(m_renderer);

        IsoWorldRenderer::render_iso_world(m_renderer, m_vp, reg, map, state, pulse);

        if (!m_vp.show_title_screen && state.screen_fx.blood_flash > 0.01f) {
            SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(m_renderer, 180, 20, 20,
                                   static_cast<Uint8>(std::clamp(state.screen_fx.blood_flash * 150.0f, 0.0f, 150.0f)));
            SDL_FRect scr{0.0f, 0.0f, static_cast<float>(m_vp.width), static_cast<float>(m_vp.height)};
            SDL_RenderFillRect(m_renderer, &scr);
        }

        m_vp.ui_buttons.clear();
        if (m_vp.show_title_screen) {
            ModalRenderer::render_title_screen(m_renderer, m_vp, pulse);
            if (m_vp.show_help_modal) {
                ModalRenderer::render_help_modal(m_renderer, m_vp);
            }
        } else {
            MinimapRenderer::render_minimap(m_renderer, m_vp, reg, map, state, kalam, pulse);
            HudRenderer::render_hud(m_renderer, m_vp, reg, state, kalam, quick_ben, claw);

            if (m_vp.show_inventory) {
                ModalRenderer::render_inventory_modal(m_renderer, m_vp, reg, kalam);
            }
            if (m_vp.show_spell_modal) {
                ModalRenderer::render_spell_modal(m_renderer, m_vp, reg, state, quick_ben);
            }
            if (m_vp.show_crafting_modal) {
                ModalRenderer::render_crafting_modal(m_renderer, m_vp, reg, kalam);
            }
            if (m_vp.active_dialogue_npc != NULL_ENTITY) {
                ModalRenderer::render_dialogue_modal(m_renderer, m_vp);
            }
            if (m_vp.show_dragnipur_wagon) {
                ModalRenderer::render_dragnipur_modal(m_renderer, m_vp, reg);
            }
            if (m_vp.show_chronicle_modal) {
                ModalRenderer::render_chronicle_modal(m_renderer, m_vp, state);
            }
            if (m_vp.show_epilogue_modal) {
                ModalRenderer::render_epilogue_modal(m_renderer, m_vp, state);
            }
            if (m_vp.show_game_over_modal) {
                ModalRenderer::render_game_over_modal(m_renderer, m_vp);
            }
            if (m_vp.show_help_modal) {
                ModalRenderer::render_help_modal(m_renderer, m_vp);
            }
        }

        m_audio.update(state.audio);
        VfxSystem::update(state, 0.016f);
        ScreenEffects::update_frame(state.screen_fx);
        SDL_RenderPresent(m_renderer);
    }

    SDL_Window* m_window{nullptr};
    SDL_Renderer* m_renderer{nullptr};
    ViewportState m_vp;
    AudioSystem m_audio;
};

} // namespace Malazan
