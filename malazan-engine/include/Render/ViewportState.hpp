#pragma once
#include <SDL3/SDL.h>
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Components/Components.hpp"
#include "World/DarujhistanMap.hpp"
#include "World/WorldSector.hpp"
#include "Systems/FOVSystem.hpp"
#include "Systems/PathfindingSystem.hpp"
#include "Story/DialogueSystem.hpp"
#include "Render/IsoPicking.hpp"

#include <algorithm>
#include <deque>
#include <iostream>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace Malazan {

// 视口共享状态容器（供 IsoWorldRenderer / MinimapRenderer / HudRenderer / ModalRenderer / ViewportInputHandler 协作）
struct ViewportState {
    int width{1440};
    int height{860};
    ElevationLevel view_elevation{ElevationLevel::Rooftop};
    std::deque<std::string> logs;
    std::vector<VisibilityState> fog_grid;
    std::unordered_map<uint16_t, std::vector<VisibilityState>> sector_fog_grids;
    bool fog_enabled{true};
    bool use_sprite_atlas{true};
    bool show_enemy_intel{true};

    // 启动标题界面、新手引导与 F1 帮助弹窗
    bool show_title_screen{true};
    bool show_help_modal{false};
    bool show_tutorial{true};
    int tutorial_step{0}; // 0:移动/选格, 1:首击/法术, 2:NPC对话, 3:传送门/帮助, >=4:完成
    std::string title_notice;
    bool request_quit{false};

    // 模态弹窗开关
    bool show_inventory{false};
    bool show_dragnipur_wagon{false};
    bool show_crafting_modal{false};
    bool show_spell_modal{false};
    bool show_chronicle_modal{false};
    bool show_epilogue_modal{false};
    bool show_game_over_modal{false};

    // NPC 对话状态
    Entity active_dialogue_npc{NULL_ENTITY};
    DialogueNode current_dialogue;

    // 鼠标交互、悬停反馈、目标选择与路径预览状态
    float mouse_x{-1.0f};
    float mouse_y{-1.0f};
    std::optional<Vec2i> hovered_tile;
    Entity selected_target{NULL_ENTITY};
    std::vector<PathNode> active_mouse_path;
    std::vector<UiHitBox> ui_buttons;

    // 跨区块小地图状态 (Phase 7)
    bool show_minimap{true};
    std::optional<SectorId> minimap_sector_override;

    // 暴风雪粒子状态（替代原函数内 static 向量）
    std::vector<SDL_FPoint> snowflakes;

    // 可选大世界区块管理器指针
    WorldManager* world{nullptr};

    [[nodiscard]] bool is_hovered(const SDL_FRect& r) const {
        return mouse_x >= r.x && mouse_x <= (r.x + r.w) &&
               mouse_y >= r.y && mouse_y <= (r.y + r.h);
    }

    [[nodiscard]] bool has_blocking_modal() const {
        return show_title_screen || show_help_modal ||
               show_inventory || show_dragnipur_wagon || show_crafting_modal ||
               show_spell_modal || show_chronicle_modal || show_epilogue_modal ||
               show_game_over_modal || active_dialogue_npc != NULL_ENTITY;
    }

    // 响应式布局计算：根据当前窗口尺寸动态分割左侧等距地图区与右侧 HUD 面板
    [[nodiscard]] float map_panel_width() const {
        float w = static_cast<float>(std::max(width, 640));
        float hud_panel = std::clamp(w * 0.34f, 360.0f, 490.0f);
        return std::max(320.0f, w - hud_panel);
    }

    [[nodiscard]] float hud_x() const {
        return map_panel_width() + 14.0f;
    }

    [[nodiscard]] float hud_width() const {
        float w = static_cast<float>(std::max(width, 640));
        return std::max(240.0f, w - hud_x() - 14.0f);
    }

    [[nodiscard]] float iso_origin_x() const {
        return map_panel_width() * 0.50f;
    }

    [[nodiscard]] float iso_origin_y() const {
        return std::clamp(static_cast<float>(height) * 0.135f, 82.0f, 126.0f);
    }

    // 底部战术技能栏几何（位于地图区底部、小地图右侧，零重叠）
    [[nodiscard]] SDL_FRect hotbar_rect() const {
        float map_w = map_panel_width();
        float left_bound = show_minimap
            ? (MinimapGeometry::PANEL_X + MinimapGeometry::PANEL_W + 12.0f)
            : 16.0f;
        float avail_w = std::max(240.0f, map_w - left_bound - 14.0f);
        float bar_w = std::min(560.0f, avail_w);
        float bar_x = left_bound + std::max(0.0f, (avail_w - bar_w) * 0.5f);
        float bar_h = 58.0f;
        float bar_y = static_cast<float>(height) - bar_h - 12.0f;
        return SDL_FRect{bar_x, bar_y, bar_w, bar_h};
    }

    void advance_tutorial(int next_step) {
        if (show_tutorial && tutorial_step < next_step) {
            tutorial_step = next_step;
            if (tutorial_step >= 4) {
                show_tutorial = false;
            }
        }
    }

    void add_log(const std::string& msg) {
        std::cout << msg << "\n";
        logs.push_back(msg);
        if (logs.size() > 16) {
            logs.pop_front();
        }
    }

    void update_fov(Registry& reg, const DarujhistanMap& map, Entity kalam, const WorldState* state = nullptr) {
        if (kalam == NULL_ENTITY || !reg.has<PositionComponent>(kalam)) return;
        auto& pos = reg.get<PositionComponent>(kalam);
        uint16_t fog_key = static_cast<uint16_t>((static_cast<uint16_t>(pos.sector) << 4) |
                                                 static_cast<uint16_t>(pos.elevation));
        auto& grid = sector_fog_grids[fog_key];
        FOVSystem::compute_fov(pos.coord, pos.elevation, 8, map, grid, state, pos.sector);
        fog_grid = grid;
    }
};

} // namespace Malazan
