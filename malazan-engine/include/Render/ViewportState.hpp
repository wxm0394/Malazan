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

    // 鼠标交互、目标选择与路径预览状态 (Phase 7)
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

    void add_log(const std::string& msg) {
        std::cout << msg << "\n";
        logs.push_back(msg);
        if (logs.size() > 14) {
            logs.pop_front();
        }
    }

    void update_fov(Registry& reg, const DarujhistanMap& map, Entity kalam) {
        if (kalam == NULL_ENTITY || !reg.has<PositionComponent>(kalam)) return;
        auto& pos = reg.get<PositionComponent>(kalam);
        uint16_t fog_key = static_cast<uint16_t>((static_cast<uint16_t>(pos.sector) << 4) |
                                                 static_cast<uint16_t>(pos.elevation));
        auto& grid = sector_fog_grids[fog_key];
        FOVSystem::compute_fov(pos.coord, pos.elevation, 8, map, grid);
        fog_grid = grid;
    }
};

} // namespace Malazan
