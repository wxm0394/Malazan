#pragma once
#include <SDL3/SDL.h>
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include "Components/AIComponent.hpp"
#include "World/DarujhistanMap.hpp"
#include "Systems/OtataralSystem.hpp"
#include "Render/Font8x8.hpp"
#include "Render/IsometricMath.hpp"
#include "Render/ScreenEffects.hpp"
#include "Render/ViewportState.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace Malazan {

class IsoWorldRenderer {
public:
    static void render_iso_world(
        SDL_Renderer* renderer,
        ViewportState& vp,
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        float pulse
    ) {
        auto [shake_x, shake_y] = ScreenEffects::get_shake_offset(state.screen_fx, pulse);
        float origin_x = 440.0f + shake_x;
        float origin_y = 120.0f + shake_y;
        int32_t w = map.width();
        int32_t h = map.height();

        // A. 基础地面与地下层渲染
        if (vp.view_elevation == ElevationLevel::Underground) {
            for (int32_t y = 0; y < h; ++y) {
                for (int32_t x = 0; x < w; ++x) {
                    Vec2i p{x, y};
                    size_t fog_idx = static_cast<size_t>(y * w + x);
                    VisibilityState v_state = (vp.fog_enabled && fog_idx < vp.fog_grid.size())
                                              ? vp.fog_grid[fog_idx]
                                              : VisibilityState::Visible;

                    if (v_state == VisibilityState::Unexplored) {
                        SDL_FColor dark_col{0.02f, 0.02f, 0.03f, 1.0f};
                        IsometricRenderer::draw_iso_tile(renderer, static_cast<float>(x), static_cast<float>(y),
                                                        -1.0f, origin_x, origin_y, dark_col);
                        continue;
                    }

                    const auto& under_cell = map.get_cell(p, ElevationLevel::Underground);
                    SDL_FColor tile_col{0.09f, 0.10f, 0.13f, 1.0f};

                    if (under_cell.terrain == TileTerrain::CatacombTunnel) {
                        tile_col = {0.13f, 0.14f, 0.17f, 1.0f};
                    } else if (under_cell.terrain == TileTerrain::AzathRootNode) {
                        tile_col = {0.18f, 0.38f, 0.22f, 1.0f};
                    } else if (under_cell.terrain == TileTerrain::GasMainPipe) {
                        tile_col = {0.22f, 0.28f, 0.36f, 1.0f};
                    }

                    if (v_state == VisibilityState::Explored) {
                        tile_col.r *= 0.32f;
                        tile_col.g *= 0.32f;
                        tile_col.b *= 0.32f;
                    }

                    IsometricRenderer::draw_iso_tile(renderer, static_cast<float>(x), static_cast<float>(y),
                                                    -1.0f, origin_x, origin_y, tile_col);

                    if (under_cell.blocks_movement && under_cell.terrain == TileTerrain::CatacombWall) {
                        IsometricRenderer::draw_iso_catacomb_wall(renderer, static_cast<float>(x), static_cast<float>(y), origin_x, origin_y);
                    }

                    if (under_cell.terrain == TileTerrain::SewerGrateStairs) {
                        IsometricRenderer::draw_iso_sewer_grate(renderer, static_cast<float>(x), static_cast<float>(y), -1.0f, origin_x, origin_y);
                    }
                }
            }

            for (const auto& cloud : state.hazards.active_gas_clouds) {
                if (cloud.elev == ElevationLevel::Underground) {
                    IsometricRenderer::draw_iso_gas_cloud(renderer, static_cast<float>(cloud.pos.x), static_cast<float>(cloud.pos.y),
                                                         -1.0f, origin_x, origin_y, cloud.concentration, pulse);
                }
            }
        } else {
            for (int32_t y = 0; y < h; ++y) {
                for (int32_t x = 0; x < w; ++x) {
                    Vec2i p{x, y};
                    size_t fog_idx = static_cast<size_t>(y * w + x);
                    VisibilityState v_state = (vp.fog_enabled && fog_idx < vp.fog_grid.size())
                                              ? vp.fog_grid[fog_idx]
                                              : VisibilityState::Visible;

                    if (v_state == VisibilityState::Unexplored) {
                        SDL_FColor dark_col{0.03f, 0.04f, 0.05f, 1.0f};
                        IsometricRenderer::draw_iso_tile(renderer, static_cast<float>(x), static_cast<float>(y),
                                                        0.0f, origin_x, origin_y, dark_col);
                        continue;
                    }

                    const auto& street_cell = map.get_cell(p, ElevationLevel::Street);
                    bool checker = ((x + y) % 2 == 0);
                    SDL_FColor street_col = checker
                        ? SDL_FColor{0.14f, 0.16f, 0.20f, 1.0f}
                        : SDL_FColor{0.11f, 0.13f, 0.16f, 1.0f};

                    if (street_cell.terrain == TileTerrain::NarrowAlley) {
                        street_col = {0.18f, 0.14f, 0.12f, 1.0f};
                    }

                    if (v_state == VisibilityState::Explored) {
                        street_col.r *= 0.28f;
                        street_col.g *= 0.28f;
                        street_col.b *= 0.28f;
                    }

                    IsometricRenderer::draw_iso_tile(renderer, static_cast<float>(x), static_cast<float>(y),
                                                    0.0f, origin_x, origin_y, street_col);

                    if (street_cell.terrain == TileTerrain::SewerGrateStairs) {
                        IsometricRenderer::draw_iso_sewer_grate(renderer, static_cast<float>(x), static_cast<float>(y), 0.0f, origin_x, origin_y);
                    }
                }
            }
        }

        // B. 绘制奥塔拉尔反魔绝死力场
        auto ota_fields = OtataralSystem::get_active_fields(reg);
        for (const auto& field : ota_fields) {
            size_t c_idx = static_cast<size_t>(field.center.y * w + field.center.x);
            VisibilityState c_state = (vp.fog_enabled && c_idx < vp.fog_grid.size())
                                      ? vp.fog_grid[c_idx]
                                      : VisibilityState::Visible;
            if (c_state != VisibilityState::Unexplored) {
                float gz = 0.0f;
                if (field.elevation == ElevationLevel::Rooftop) gz = 1.0f;
                else if (field.elevation == ElevationLevel::Underground) gz = -1.0f;

                IsometricRenderer::draw_iso_otataral_field(
                    renderer,
                    static_cast<float>(field.center.x),
                    static_cast<float>(field.center.y),
                    gz, origin_x, origin_y,
                    field.radius, pulse
                );
            }
        }

        // C. 深度排序绘制：3D 建筑、路灯、地雷、沃伦裂隙、实体角色
        for (int32_t y = 0; y < h; ++y) {
            for (int32_t x = 0; x < w; ++x) {
                Vec2i p{x, y};
                size_t fog_idx = static_cast<size_t>(y * w + x);
                VisibilityState v_state = (vp.fog_enabled && fog_idx < vp.fog_grid.size())
                                          ? vp.fog_grid[fog_idx]
                                          : VisibilityState::Visible;

                if (v_state == VisibilityState::Unexplored) continue;

                if (vp.view_elevation != ElevationLevel::Underground) {
                    const auto& street_cell = map.get_cell(p, ElevationLevel::Street);
                    const auto& roof_cell = map.get_cell(p, ElevationLevel::Rooftop);

                    if (street_cell.terrain == TileTerrain::BuildingWall) {
                        bool is_terrace = (roof_cell.terrain == TileTerrain::FlatTerrace);
                        bool is_collapsed = roof_cell.roof_collapsed;
                        IsometricRenderer::draw_iso_building_block(renderer, static_cast<float>(x), static_cast<float>(y),
                                                                  origin_x, origin_y, is_terrace, is_collapsed);
                    }

                    for (auto [node_ent, node] : reg.view<BlueFireNodeComponent>()) {
                        (void)node_ent;
                        if (node.coord == p && node.is_lit) {
                            IsometricRenderer::draw_iso_blue_gas_lamp(renderer, static_cast<float>(x), static_cast<float>(y),
                                                                     origin_x, origin_y, pulse);
                        }
                    }
                }

                float gz_effect = 0.0f;
                if (vp.view_elevation == ElevationLevel::Rooftop) gz_effect = 1.0f;
                else if (vp.view_elevation == ElevationLevel::Underground) gz_effect = -1.0f;

                for (const auto& mine : state.squad.deployed_mines) {
                    if (mine.coord == p && mine.elevation == vp.view_elevation && mine.is_armed) {
                        IsometricRenderer::draw_iso_sapper_mine(renderer, static_cast<float>(x), static_cast<float>(y),
                                                               gz_effect, origin_x, origin_y, pulse);
                    }
                }

                for (const auto& rift : state.rifts.active_rifts) {
                    if (rift.coord == p && rift.elevation == vp.view_elevation && rift.is_open) {
                        IsometricRenderer::draw_iso_warren_rift(renderer, static_cast<float>(x), static_cast<float>(y),
                                                               gz_effect, origin_x, origin_y, static_cast<int>(rift.type), pulse);
                    }
                }

                for (auto [ent, pos, actor] : reg.view<PositionComponent, ActorComponent>()) {
                    if (pos.coord != p) continue;

                    if (vp.view_elevation == ElevationLevel::Underground) {
                        if (pos.elevation != ElevationLevel::Underground) continue;
                    } else {
                        if (pos.elevation == ElevationLevel::Underground) continue;
                    }

                    if (vp.fog_enabled && v_state != VisibilityState::Visible &&
                        actor.faction != Faction::Bridgeburners && actor.is_alive) {
                        continue;
                    }

                    if (vp.world && pos.sector != vp.world->active_sector_id()) continue;

                    float gz = 0.0f;
                    if (pos.elevation == ElevationLevel::Rooftop) gz = 1.0f;
                    else if (pos.elevation == ElevationLevel::Underground) gz = -1.0f;

                    if (!actor.is_alive) {
                        SDL_FPoint ground = IsometricRenderer::world_to_screen(static_cast<float>(x), static_cast<float>(y),
                                                                              gz, origin_x, origin_y);
                        FontRenderer::draw_char(renderer, 'X', ground.x - 6.0f, ground.y - 12.0f, 2.0f, {120, 120, 120, 180});
                        continue;
                    }

                    SDL_FColor color{1, 1, 1, 1};
                    char glyph = '?';
                    float scale = 1.0f;
                    classify_actor_visual(actor, color, glyph, scale);

                    IsometricRenderer::draw_iso_character_token(renderer, static_cast<float>(x), static_cast<float>(y),
                                                               gz, origin_x, origin_y, color, glyph, scale);

                    SDL_FPoint head = IsometricRenderer::world_to_screen(static_cast<float>(x), static_cast<float>(y),
                                                                        gz, origin_x, origin_y);
                    float bar_y = head.y - (32.0f * scale);
                    float bar_w = 26.0f * scale;
                    SDL_FRect hp_bg{head.x - bar_w * 0.5f, bar_y, bar_w, 4.0f};
                    SDL_SetRenderDrawColor(renderer, 30, 30, 30, 200);
                    SDL_RenderFillRect(renderer, &hp_bg);

                    float hp_pct = std::clamp(static_cast<float>(actor.hp) / std::max(1, actor.max_hp), 0.0f, 1.0f);
                    SDL_FRect hp_fg{head.x - bar_w * 0.5f, bar_y, bar_w * hp_pct, 4.0f};
                    SDL_SetRenderDrawColor(renderer, 50, 220, 90, 255);
                    SDL_RenderFillRect(renderer, &hp_fg);

                    if (reg.has<AIComponent>(ent)) {
                        auto& aic = reg.get<AIComponent>(ent);
                        if (aic.state == AIBehaviorState::Combat) {
                            FontRenderer::draw_char(renderer, '!', head.x + bar_w * 0.5f + 2.0f, bar_y - 6.0f, 1.5f, {255, 40, 40, 255});
                        } else if (aic.state == AIBehaviorState::Suspicious) {
                            FontRenderer::draw_char(renderer, '?', head.x + bar_w * 0.5f + 2.0f, bar_y - 6.0f, 1.5f, {255, 215, 0, 255});
                        }
                    }
                }
            }
        }

        // C2. 当前区块的跨区传送门光柱信标
        if (vp.world) {
            for (const auto& portal : vp.world->active_sector().get_portals()) {
                bool elev_match = (portal.trigger_elev == vp.view_elevation) ||
                                  (vp.view_elevation == ElevationLevel::Rooftop && portal.trigger_elev == ElevationLevel::Street);
                if (!elev_match) continue;
                float pz = 0.0f;
                if (portal.trigger_elev == ElevationLevel::Rooftop) pz = 1.0f;
                else if (portal.trigger_elev == ElevationLevel::Underground) pz = -1.0f;
                SDL_FPoint pt = IsometricRenderer::world_to_screen(
                    static_cast<float>(portal.trigger_pos.x),
                    static_cast<float>(portal.trigger_pos.y),
                    pz, origin_x, origin_y
                );
                float glow = 0.65f + 0.35f * std::sin(pulse * 2.5f);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                SDL_SetRenderDrawColor(renderer, 255, 215, 70, static_cast<Uint8>(190 * glow));
                SDL_FRect pillar{pt.x - 5.0f, pt.y - 34.0f, 10.0f, 34.0f};
                SDL_RenderFillRect(renderer, &pillar);
                SDL_SetRenderDrawColor(renderer, 0, 235, 255, 230);
                SDL_FRect ring{pt.x - 10.0f, pt.y - 4.0f, 20.0f, 8.0f};
                SDL_RenderRect(renderer, &ring);
            }
        }

        // D. 极寒暴风雪大气粒子特效（暴君出世时席卷达鲁基斯坦）
        if (state.storyline.current_act >= StoryAct::Act2_TyrantAwakening) {
            if (vp.snowflakes.empty()) {
                vp.snowflakes.reserve(90);
                for (int i = 0; i < 90; ++i) {
                    vp.snowflakes.push_back({static_cast<float>(std::rand() % 880), static_cast<float>(std::rand() % 860)});
                }
            }
            SDL_SetRenderDrawColor(renderer, 200, 240, 255, 180);
            for (auto& s : vp.snowflakes) {
                s.x -= 2.6f;
                s.y += 1.8f;
                if (s.x < 0) s.x += 880;
                if (s.y > 860) s.y -= 860;
                SDL_FRect flake{s.x, s.y, 2.0f, 2.0f};
                SDL_RenderFillRect(renderer, &flake);
            }
        }
    }

private:
    static void classify_actor_visual(
        const ActorComponent& actor,
        SDL_FColor& color,
        char& glyph,
        float& scale
    ) {
        if (actor.faction == Faction::Bridgeburners) {
            if (actor.name.find("Kalam") != std::string::npos || actor.name.find("卡拉姆") != std::string::npos) {
                color = {0.15f, 0.70f, 0.25f, 1.0f};
                glyph = 'K';
            } else {
                color = {0.60f, 0.20f, 0.90f, 1.0f};
                glyph = 'Q';
            }
        } else if (actor.faction == Faction::ImperialClaw) {
            color = {0.85f, 0.15f, 0.15f, 1.0f};
            glyph = 'C';
        } else if (actor.faction == Faction::JaghutTyrantRaest) {
            color = {0.0f, 0.85f, 1.0f, 1.0f};
            glyph = 'R';
            scale = 1.6f;
        } else if (actor.faction == Faction::PhoenixInnCircle) {
            if (actor.name.find("Kruppe") != std::string::npos || actor.name.find("克鲁普") != std::string::npos) {
                color = {0.95f, 0.75f, 0.20f, 1.0f};
                glyph = 'P';
                scale = 1.25f;
            } else {
                color = {0.85f, 0.50f, 0.20f, 1.0f};
                glyph = 'O';
            }
        } else if (actor.faction == Faction::TisteAndii) {
            color = {0.20f, 0.15f, 0.35f, 1.0f};
            glyph = 'A';
            scale = 1.4f;
        } else if (actor.faction == Faction::CityAssassinsGuild) {
            color = {0.45f, 0.65f, 0.25f, 1.0f};
            glyph = 'C';
        } else if (actor.faction == Faction::NeutralCivilians) {
            color = {0.60f, 0.65f, 0.70f, 1.0f};
            glyph = 'G';
        } else if (actor.faction == Faction::TlanImass) {
            color = {0.88f, 0.85f, 0.70f, 1.0f};
            glyph = 'T';
            scale = 1.35f;
        } else if (actor.faction == Faction::ChaosVoidDemons) {
            color = {0.85f, 0.20f, 0.95f, 1.0f};
            glyph = 'D';
            scale = 1.35f;
        }
    }
};

} // namespace Malazan
