#pragma once
#include <SDL3/SDL.h>
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include "Components/BossComponent.hpp"
#include "Story/SideQuestSystem.hpp"
#include "World/DarujhistanMap.hpp"
#include "World/WorldSector.hpp"
#include "Render/Font8x8.hpp"
#include "Render/IsoPicking.hpp"
#include "Render/ViewportState.hpp"

#include <cmath>
#include <string>

namespace Malazan {

// 跨区块实时战术小地图渲染器（支持点击切页查看三区块与点击当前区块网格直接寻路）
class MinimapRenderer {
public:
    static SectorId displayed_sector(const ViewportState& vp) {
        if (vp.minimap_sector_override.has_value()) {
            return *vp.minimap_sector_override;
        }
        if (vp.world) {
            return vp.world->active_sector_id();
        }
        return SectorId::PhoenixInnQuarter;
    }

    static void render_minimap(
        SDL_Renderer* renderer,
        const ViewportState& vp,
        Registry& reg,
        const DarujhistanMap& fallback_map,
        const WorldState& state,
        Entity player_kalam,
        float pulse
    ) {
        if (!vp.show_minimap) return;

        float px = MinimapGeometry::PANEL_X;
        float py = MinimapGeometry::panel_y(vp.height);
        float pw = MinimapGeometry::PANEL_W;
        float ph = MinimapGeometry::PANEL_H;

        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_FRect bg{px, py, pw, ph};
        SDL_SetRenderDrawColor(renderer, 12, 16, 24, 232);
        SDL_RenderFillRect(renderer, &bg);
        SDL_SetRenderDrawColor(renderer, 80, 145, 195, 255);
        SDL_RenderRect(renderer, &bg);

        SectorId active_sec = vp.world ? vp.world->active_sector_id() : SectorId::PhoenixInnQuarter;
        SectorId view_sec = displayed_sector(vp);

        std::string hdr = "[N] 跨区块战术小地图";
        if (view_sec != active_sec) {
            hdr += " (预览)";
        }
        FontRenderer::draw_text(renderer, hdr, px + 8.0f, py + 4.0f, 1.15f, {160, 225, 255, 255});

        // 顶部 5 个可点击区块标签页
        const SectorId tabs[5] = {
            SectorId::PhoenixInnQuarter,
            SectorId::DarujhistanCatacombs,
            SectorId::GadrobiHillsBarrow,
            SectorId::MajestyHallEstate,
            SectorId::LakeAzurShore
        };
        const char* tab_names[5] = {"客栈", "古墓", "丘陵", "庄园", "蓝湖"};
        float tab_w = (pw - 16.0f) / 5.0f;
        float tab_y = py + MinimapGeometry::TAB_Y_OFFSET;

        for (int i = 0; i < 5; ++i) {
            float tx = px + 8.0f + static_cast<float>(i) * tab_w;
            SDL_FRect tr{tx, tab_y, tab_w - 2.0f, MinimapGeometry::TAB_H};
            bool is_viewed = (tabs[i] == view_sec);
            bool is_player_here = (tabs[i] == active_sec);

            if (is_viewed) {
                SDL_SetRenderDrawColor(renderer, 35, 70, 105, 255);
            } else {
                SDL_SetRenderDrawColor(renderer, 20, 26, 36, 255);
            }
            SDL_RenderFillRect(renderer, &tr);

            if (is_player_here) {
                SDL_SetRenderDrawColor(renderer, 255, 215, 0, 255);
            } else if (is_viewed) {
                SDL_SetRenderDrawColor(renderer, 0, 220, 255, 255);
            } else {
                SDL_SetRenderDrawColor(renderer, 70, 85, 105, 255);
            }
            SDL_RenderRect(renderer, &tr);

            SDL_Color tc = is_player_here ? SDL_Color{255, 230, 120, 255}
                                          : (is_viewed ? SDL_Color{200, 245, 255, 255} : SDL_Color{150, 165, 180, 255});
            FontRenderer::draw_text(renderer, tab_names[i], tx + 4.0f, tab_y + 3.0f, 1.05f, tc);
        }

        // 获取当前预览区块的地图与传送门列表
        const DarujhistanMap* map_ptr = &fallback_map;
        const std::vector<SectorPortal>* portals_ptr = nullptr;
        if (vp.world && vp.world->has_sector(view_sec)) {
            const auto& sec = vp.world->get_sector(view_sec);
            map_ptr = &sec.map();
            portals_ptr = &sec.get_portals();
        }

        int32_t mw = map_ptr->width();
        int32_t mh = map_ptr->height();
        float gx0 = px + MinimapGeometry::GRID_X_OFFSET;
        float gy0 = py + MinimapGeometry::GRID_Y_OFFSET;
        float cell_w = MinimapGeometry::GRID_SIZE / static_cast<float>(mw);
        float cell_h = MinimapGeometry::GRID_SIZE / static_cast<float>(mh);

        // 1. 绘制地形缩略格
        ElevationLevel sample_elev = (view_sec == SectorId::DarujhistanCatacombs)
                                         ? ElevationLevel::Underground
                                         : ((view_sec == active_sec) ? vp.view_elevation : ElevationLevel::Street);
        for (int32_t y = 0; y < mh; ++y) {
            for (int32_t x = 0; x < mw; ++x) {
                Vec2i c{x, y};
                Uint8 r = 24, g = 30, b = 38;
                if (sample_elev == ElevationLevel::Underground) {
                    const auto& cell = map_ptr->get_cell(c, ElevationLevel::Underground);
                    if (cell.terrain == TileTerrain::CatacombWall || cell.blocks_movement) {
                        r = 12; g = 14; b = 18;
                    } else if (cell.terrain == TileTerrain::SewerGrateStairs) {
                        r = 45; g = 165; b = 155;
                    } else if (cell.terrain == TileTerrain::AzathRootNode) {
                        r = 40; g = 115; b = 60;
                    } else if (cell.terrain == TileTerrain::GasMainPipe) {
                        r = 55; g = 90; b = 130;
                    } else {
                        r = 38; g = 42; b = 52;
                    }
                } else {
                    const auto& roof = map_ptr->get_cell(c, ElevationLevel::Rooftop);
                    const auto& street = map_ptr->get_cell(c, ElevationLevel::Street);
                    if (roof.terrain == TileTerrain::SlateRooftop || roof.terrain == TileTerrain::FlatTerrace) {
                        r = 52; g = 68; b = 92;
                    } else if (street.terrain == TileTerrain::SewerGrateStairs) {
                        r = 45; g = 165; b = 155;
                    } else if (street.blocks_movement) {
                        r = 18; g = 20; b = 26;
                    } else {
                        r = 32; g = 38; b = 46;
                    }
                }

                SDL_FRect tile_r{gx0 + static_cast<float>(x) * cell_w, gy0 + static_cast<float>(y) * cell_h, cell_w - 0.5f, cell_h - 0.5f};
                SDL_SetRenderDrawColor(renderer, r, g, b, 255);
                SDL_RenderFillRect(renderer, &tile_r);
            }
        }

        // 2. 绘制跨区块传送门（金色脉冲方块）
        if (portals_ptr) {
            Uint8 glow = static_cast<Uint8>(190 + 60 * std::sin(pulse * 2.5f));
            for (const auto& pt : *portals_ptr) {
                SDL_FRect pr{gx0 + static_cast<float>(pt.trigger_pos.x) * cell_w - 1.0f, gy0 + static_cast<float>(pt.trigger_pos.y) * cell_h - 1.0f,
                             cell_w + 2.0f, cell_h + 2.0f};
                SDL_SetRenderDrawColor(renderer, 255, glow, 30, 255);
                SDL_RenderFillRect(renderer, &pr);
            }
        }

        // 3. 绘制活跃跨区支线目标点（琥珀脉冲框）
        auto draw_quest_ping = [&](Vec2i qpos) {
            SDL_FRect qr{gx0 + static_cast<float>(qpos.x) * cell_w - 2.0f, gy0 + static_cast<float>(qpos.y) * cell_h - 2.0f,
                         cell_w + 4.0f, cell_h + 4.0f};
            SDL_SetRenderDrawColor(renderer, 255, 200, 40, 255);
            SDL_RenderRect(renderer, &qr);
        };
        if (view_sec == SectorId::DarujhistanCatacombs) {
            const auto* q1 = SideQuestSystem::find_quest(state, SideQuestId::CatacombGasSabotage);
            if (q1 && q1->status != QuestStatus::Completed) draw_quest_ping({10, 10});
        } else if (view_sec == SectorId::GadrobiHillsBarrow) {
            const auto* q2 = SideQuestSystem::find_quest(state, SideQuestId::BarrowFinnestEcho);
            if (q2 && q2->status != QuestStatus::Completed) draw_quest_ping({10, 10});
        } else if (view_sec == SectorId::MajestyHallEstate) {
            const auto* q4 = SideQuestSystem::find_quest(state, SideQuestId::SimtalMasqueradePlot);
            if (q4 && q4->status != QuestStatus::Completed) draw_quest_ping({6, 10});
        } else if (view_sec == SectorId::LakeAzurShore) {
            const auto* q5 = SideQuestSystem::find_quest(state, SideQuestId::LakeAzurConvergence);
            if (q5 && q5->status != QuestStatus::Completed) draw_quest_ping({8, 6});
        }

        // 4. 绘制当前预览区块内的鼠标寻路路径
        if (view_sec == active_sec && !vp.active_mouse_path.empty()) {
            SDL_SetRenderDrawColor(renderer, 0, 230, 255, 220);
            for (const auto& node : vp.active_mouse_path) {
                SDL_FRect nr{gx0 + static_cast<float>(node.pos.x) * cell_w + 2.0f, gy0 + static_cast<float>(node.pos.y) * cell_h + 2.0f,
                             std::max(2.0f, cell_w - 4.0f), std::max(2.0f, cell_h - 4.0f)};
                SDL_RenderFillRect(renderer, &nr);
            }
        }

        // 5. 绘制该区块内的活跃实体（玩家/友军/NPC/敌人/Boss）
        for (auto [ent, pos, actor] : reg.view<PositionComponent, ActorComponent>()) {
            if (!actor.is_alive || pos.sector != view_sec) continue;
            float ex = gx0 + static_cast<float>(pos.coord.x) * cell_w;
            float ey = gy0 + static_cast<float>(pos.coord.y) * cell_h;

            if (ent == player_kalam) {
                SDL_FRect pr{ex - 1.0f, ey - 1.0f, cell_w + 2.0f, cell_h + 2.0f};
                SDL_SetRenderDrawColor(renderer, 60, 255, 120, 255);
                SDL_RenderFillRect(renderer, &pr);
            } else if (reg.has<JaghutTyrantComponent>(ent)) {
                SDL_FRect br{ex - 2.0f, ey - 2.0f, cell_w + 4.0f, cell_h + 4.0f};
                SDL_SetRenderDrawColor(renderer, 0, 240, 255, 255);
                SDL_RenderFillRect(renderer, &br);
            } else if (actor.faction == Faction::Bridgeburners) {
                SDL_FRect ar{ex + 1.0f, ey + 1.0f, cell_w - 2.0f, cell_h - 2.0f};
                SDL_SetRenderDrawColor(renderer, 185, 110, 255, 255);
                SDL_RenderFillRect(renderer, &ar);
            } else if (actor.faction == Faction::ImperialClaw || actor.faction == Faction::ChaosVoidDemons || actor.faction == Faction::TlanImass) {
                SDL_FRect er{ex + 1.0f, ey + 1.0f, cell_w - 2.0f, cell_h - 2.0f};
                SDL_SetRenderDrawColor(renderer, 255, 70, 70, 255);
                SDL_RenderFillRect(renderer, &er);
            } else {
                SDL_FRect nr{ex + 1.5f, ey + 1.5f, cell_w - 3.0f, cell_h - 3.0f};
                SDL_SetRenderDrawColor(renderer, 245, 200, 70, 255);
                SDL_RenderFillRect(renderer, &nr);
            }
        }

        // 网格边框
        SDL_FRect grid_border{gx0, gy0, MinimapGeometry::GRID_SIZE, MinimapGeometry::GRID_SIZE};
        SDL_SetRenderDrawColor(renderer, 95, 130, 165, 255);
        SDL_RenderRect(renderer, &grid_border);
    }
};

} // namespace Malazan
