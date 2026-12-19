#pragma once
#include <SDL3/SDL.h>
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include "Components/AIComponent.hpp"
#include "Components/BossComponent.hpp"
#include "World/DarujhistanMap.hpp"
#include "Systems/OtataralSystem.hpp"
#include "Systems/SquadTacticsSystem.hpp"
#include "Render/Font8x8.hpp"
#include "Render/IsometricMath.hpp"
#include "Render/ScreenEffects.hpp"
#include "Render/ViewportState.hpp"
#include "Render/VfxRenderer.hpp"
#include "Render/TacticalOverlayRenderer.hpp"
#include "Render/IsoPicking.hpp"
#include "Render/SpriteAtlas.hpp"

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
        // 锁定左侧等距地图剪裁区，防止传送门、地砖、粒子溢出到右侧 HUD 面板
        int clip_w = vp.show_title_screen ? vp.width : static_cast<int>(vp.map_panel_width());
        SDL_Rect map_clip{0, 0, std::max(1, clip_w), std::max(1, vp.height)};
        SDL_SetRenderClipRect(renderer, &map_clip);

        auto [shake_x, shake_y] = ScreenEffects::get_shake_offset(state.screen_fx, pulse);
        float origin_x = (vp.show_title_screen ? (static_cast<float>(vp.width) * 0.50f) : vp.iso_origin_x()) + shake_x;
        float origin_y = vp.iso_origin_y() + shake_y;
        int32_t w = map.width();
        int32_t h = map.height();
        Entity active_squad_ent = SquadTacticsSystem::get_active_member(state, reg);
        const bool use_atlas = vp.use_sprite_atlas && SpriteAtlas::is_ready();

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
                        if (use_atlas) {
                            SDL_FPoint pt = IsometricRenderer::world_to_screen(static_cast<float>(x), static_cast<float>(y), -1.0f, origin_x, origin_y);
                            SpriteAtlas::draw_tile(renderer, TileSpriteId::Unexplored, pt.x, pt.y, 175, 255);
                        } else {
                            SDL_FColor dark_col{0.02f, 0.02f, 0.03f, 1.0f};
                            IsometricRenderer::draw_iso_tile(renderer, static_cast<float>(x), static_cast<float>(y),
                                                            -1.0f, origin_x, origin_y, dark_col);
                        }
                        continue;
                    }

                    const auto& under_cell = map.get_cell(p, ElevationLevel::Underground);
                    if (use_atlas && under_cell.terrain != TileTerrain::AzathRootNode) {
                        SDL_FPoint pt = IsometricRenderer::world_to_screen(static_cast<float>(x), static_cast<float>(y), -1.0f, origin_x, origin_y);
                        uint8_t shade = (v_state == VisibilityState::Explored) ? 95 : 255;
                        TileSpriteId tid = TileSpriteId::CatacombTunnel;
                        if (under_cell.terrain == TileTerrain::GasMainPipe) tid = TileSpriteId::GasPipe;
                        else if (under_cell.terrain == TileTerrain::SewerGrateStairs) tid = TileSpriteId::SewerGrate;
                        SpriteAtlas::draw_tile(renderer, tid, pt.x, pt.y, shade, 255);
                        if (under_cell.blocks_movement && under_cell.terrain == TileTerrain::CatacombWall) {
                            SpriteAtlas::draw_tile(renderer, TileSpriteId::CatacombWall, pt.x, pt.y, shade, 255);
                        }
                    } else {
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
            }

            SectorId active_sec = vp.world ? vp.world->active_sector_id() : SectorId::PhoenixInnQuarter;
            for (const auto& cloud : state.hazards.active_gas_clouds) {
                if (cloud.sector == active_sec && cloud.elev == ElevationLevel::Underground) {
                    IsometricRenderer::draw_iso_gas_cloud(renderer, static_cast<float>(cloud.pos.x), static_cast<float>(cloud.pos.y),
                                                         -1.0f, origin_x, origin_y, cloud.concentration, pulse);
                }
            }
            for (const auto& fire : state.hazards.active_fires) {
                if (fire.sector == active_sec && fire.elev == ElevationLevel::Underground && fire.turns_remaining > 0) {
                    draw_blue_fire_tile(renderer, fire.pos, -1.0f, origin_x, origin_y, pulse);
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
                        if (use_atlas) {
                            SDL_FPoint pt = IsometricRenderer::world_to_screen(static_cast<float>(x), static_cast<float>(y), 0.0f, origin_x, origin_y);
                            SpriteAtlas::draw_tile(renderer, TileSpriteId::Unexplored, pt.x, pt.y, 185, 255);
                        } else {
                            SDL_FColor dark_col{0.03f, 0.04f, 0.05f, 1.0f};
                            IsometricRenderer::draw_iso_tile(renderer, static_cast<float>(x), static_cast<float>(y),
                                                            0.0f, origin_x, origin_y, dark_col);
                        }
                        continue;
                    }

                    const auto& street_cell = map.get_cell(p, ElevationLevel::Street);
                    bool checker = ((x + y) % 2 == 0);
                    if (use_atlas) {
                        SDL_FPoint pt = IsometricRenderer::world_to_screen(static_cast<float>(x), static_cast<float>(y), 0.0f, origin_x, origin_y);
                        uint8_t shade = (v_state == VisibilityState::Explored) ? 88 : 255;
                        TileSpriteId tid = checker ? TileSpriteId::CobbleA : TileSpriteId::CobbleB;
                        if (street_cell.terrain == TileTerrain::NarrowAlley) tid = TileSpriteId::Alley;
                        else if (street_cell.terrain == TileTerrain::SewerGrateStairs) tid = TileSpriteId::SewerGrate;
                        else if (street_cell.terrain == TileTerrain::DestroyedRubble || street_cell.cover_destroyed) tid = TileSpriteId::Rubble;
                        SpriteAtlas::draw_tile(renderer, tid, pt.x, pt.y, shade, 255);
                        if (street_cell.is_scorched) {
                            IsometricRenderer::draw_iso_tile(renderer, static_cast<float>(x), static_cast<float>(y),
                                                             0.0f, origin_x, origin_y, {0.06f, 0.05f, 0.05f, 0.55f});
                        }
                    } else {
                        SDL_FColor street_col = checker
                            ? SDL_FColor{0.14f, 0.16f, 0.20f, 1.0f}
                            : SDL_FColor{0.11f, 0.13f, 0.16f, 1.0f};
                        if (street_cell.terrain == TileTerrain::NarrowAlley) {
                            street_col = {0.18f, 0.14f, 0.12f, 1.0f};
                        } else if (street_cell.terrain == TileTerrain::DestroyedRubble || street_cell.cover_destroyed) {
                            street_col = {0.24f, 0.19f, 0.16f, 1.0f};
                        }
                        if (v_state == VisibilityState::Explored) {
                            street_col.r *= 0.28f;
                            street_col.g *= 0.28f;
                            street_col.b *= 0.28f;
                        }
                        if (street_cell.is_scorched) {
                            street_col.r *= 0.45f;
                            street_col.g *= 0.42f;
                            street_col.b *= 0.42f;
                        }
                        IsometricRenderer::draw_iso_tile(renderer, static_cast<float>(x), static_cast<float>(y),
                                                        0.0f, origin_x, origin_y, street_col);
                        if (street_cell.terrain == TileTerrain::SewerGrateStairs) {
                            IsometricRenderer::draw_iso_sewer_grate(renderer, static_cast<float>(x), static_cast<float>(y), 0.0f, origin_x, origin_y);
                        } else if (street_cell.terrain == TileTerrain::DestroyedRubble || street_cell.cover_destroyed) {
                            TacticalOverlayRenderer::render_rubble_tile(renderer, x, y, origin_x, origin_y, pulse);
                        }
                    }
                }
            }
            SectorId active_sec = vp.world ? vp.world->active_sector_id() : SectorId::PhoenixInnQuarter;
            for (const auto& cloud : state.hazards.active_gas_clouds) {
                if (cloud.sector == active_sec && cloud.elev == ElevationLevel::Street) {
                    IsometricRenderer::draw_iso_gas_cloud(renderer, static_cast<float>(cloud.pos.x), static_cast<float>(cloud.pos.y),
                                                         0.0f, origin_x, origin_y, cloud.concentration, pulse);
                }
            }
            for (const auto& fire : state.hazards.active_fires) {
                if (fire.sector == active_sec && fire.elev == ElevationLevel::Street && fire.turns_remaining > 0) {
                    draw_blue_fire_tile(renderer, fire.pos, 0.0f, origin_x, origin_y, pulse);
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

        // B2. 敌人可见视野扇区地面覆盖层（置于建筑与角色之前，保持 2.5D 立体遮挡）
        TacticalOverlayRenderer::render_enemy_vision_cones(renderer, vp, reg, map, state, origin_x, origin_y, pulse);

        // C. 深度排序绘制：3D 建筑、路灯、地雷、沃伦裂隙、2.5D 角色立绘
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

                    uint8_t obj_shade = (v_state == VisibilityState::Explored) ? 105 : 255;
                    if (street_cell.terrain == TileTerrain::BuildingWall) {
                        bool is_terrace = (roof_cell.terrain == TileTerrain::FlatTerrace);
                        bool is_collapsed = roof_cell.roof_collapsed;
                        if (use_atlas) {
                            SDL_FPoint pt = IsometricRenderer::world_to_screen(static_cast<float>(x), static_cast<float>(y), 0.0f, origin_x, origin_y);
                            TileSpriteId btid = is_collapsed ? TileSpriteId::BuildingCollapsed
                                              : (is_terrace ? TileSpriteId::BuildingTerrace : TileSpriteId::BuildingSlate);
                            SpriteAtlas::draw_tile(renderer, btid, pt.x, pt.y, obj_shade, 255);
                        } else {
                            IsometricRenderer::draw_iso_building_block(renderer, static_cast<float>(x), static_cast<float>(y),
                                                                      origin_x, origin_y, is_terrace, is_collapsed);
                        }
                    } else if (street_cell.terrain == TileTerrain::AzathRootNode) {
                        if (use_atlas) {
                            SDL_FPoint pt = IsometricRenderer::world_to_screen(static_cast<float>(x), static_cast<float>(y), 0.0f, origin_x, origin_y);
                            SpriteAtlas::draw_tile(renderer, TileSpriteId::AzathMonolith, pt.x, pt.y, obj_shade, 255);
                        } else {
                            IsometricRenderer::draw_iso_azath_monolith(renderer, static_cast<float>(x), static_cast<float>(y),
                                                                       origin_x, origin_y, pulse);
                        }
                    }

                    for (auto [node_ent, node] : reg.view<BlueFireNodeComponent>()) {
                        (void)node_ent;
                        if (node.coord == p && node.is_lit) {
                            if (use_atlas) {
                                SDL_FPoint pt = IsometricRenderer::world_to_screen(static_cast<float>(x), static_cast<float>(y), 0.0f, origin_x, origin_y);
                                float glow = 0.72f + 0.28f * std::sin(pulse * 2.2f);
                                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                                IsometricRenderer::draw_ellipse_outline(renderer, pt.x, pt.y, 26.0f * glow, 13.0f * glow,
                                                                        {0, 210, 255, static_cast<uint8_t>(110.0f * glow)}, 16);
                                SpriteAtlas::draw_tile(renderer, TileSpriteId::BlueGasLamp, pt.x, pt.y, 255, 255);
                            } else {
                                IsometricRenderer::draw_iso_blue_gas_lamp(renderer, static_cast<float>(x), static_cast<float>(y),
                                                                         origin_x, origin_y, pulse);
                            }
                        }
                    }
                }

                float gz_effect = 0.0f;
                if (vp.view_elevation == ElevationLevel::Rooftop) gz_effect = 1.0f;
                else if (vp.view_elevation == ElevationLevel::Underground) gz_effect = -1.0f;

                for (const auto& mine : state.squad.deployed_mines) {
                    if (mine.coord == p && mine.elevation == vp.view_elevation && mine.is_armed) {
                        if (use_atlas) {
                            SDL_FPoint mpt = IsometricRenderer::world_to_screen(static_cast<float>(x), static_cast<float>(y), gz_effect, origin_x, origin_y);
                            SpriteAtlas::draw_tile(renderer, TileSpriteId::SapperMine, mpt.x, mpt.y, 255, 255);
                        } else {
                            IsometricRenderer::draw_iso_sapper_mine(renderer, static_cast<float>(x), static_cast<float>(y),
                                                                   gz_effect, origin_x, origin_y, pulse);
                        }
                    }
                }

                for (const auto& rift : state.rifts.active_rifts) {
                    if (rift.coord == p && rift.elevation == vp.view_elevation && rift.is_open) {
                        IsometricRenderer::draw_iso_warren_rift(renderer, static_cast<float>(x), static_cast<float>(y),
                                                               gz_effect, origin_x, origin_y, static_cast<uint8_t>(rift.type), pulse);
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
                        if (use_atlas) {
                            SpriteAtlas::draw_corpse(renderer, ground.x, ground.y);
                        } else {
                            FontRenderer::draw_char(renderer, 'X', ground.x - 6.0f, ground.y - 12.0f, 2.0f, {120, 120, 120, 180});
                        }
                        continue;
                    }

                    SDL_FColor color{1.0f, 1.0f, 1.0f, 1.0f};
                    char glyph = '?';
                    float scale = 1.0f;
                    CharacterArchetype archetype = CharacterArchetype::Generic;
                    classify_actor_visual(actor, color, glyph, scale, archetype);

                    bool is_stealthed = reg.has<StealthComponent>(ent) && reg.get<StealthComponent>(ent).in_stealth;
                    bool is_active_squad = (ent == active_squad_ent);
                    int32_t frost_armor = 0;
                    if (reg.has<JaghutTyrantComponent>(ent)) {
                        frost_armor = reg.get<JaghutTyrantComponent>(ent).frost_armor;
                    }

                    if (use_atlas) {
                        SDL_FPoint gp = IsometricRenderer::world_to_screen(static_cast<float>(x), static_cast<float>(y), gz, origin_x, origin_y);
                        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                        if (is_active_squad) {
                            float ring_p = 1.0f + 0.08f * std::sin(pulse * 3.0f);
                            IsometricRenderer::draw_ellipse_outline(renderer, gp.x, gp.y + 1.0f, 16.0f * scale * ring_p, 8.0f * scale * ring_p,
                                                                    {255, 215, 70, 240}, 16);
                        } else if (is_stealthed) {
                            IsometricRenderer::draw_ellipse_outline(renderer, gp.x, gp.y + 1.0f, 14.0f * scale, 7.0f * scale,
                                                                    {95, 225, 255, 190}, 14);
                        }
                        if (frost_armor > 0) {
                            IsometricRenderer::draw_ellipse_outline(renderer, gp.x, gp.y + 1.0f, 19.0f * scale, 9.5f * scale,
                                                                    {0, 230, 255, 225}, 16);
                        }
                        uint8_t sp_alpha = is_stealthed ? 155 : 255;
                        SpriteAtlas::draw_actor(renderer, archetype, gp.x, gp.y, scale, sp_alpha);
                    } else {
                        IsometricRenderer::draw_iso_character_figure(
                            renderer, static_cast<float>(x), static_cast<float>(y),
                            gz, origin_x, origin_y, color, glyph, archetype, scale,
                            pulse, is_stealthed, is_active_squad, frost_armor > 0
                        );
                    }

                    // 悬浮血条（按阵营区分颜色，雷斯特附加寒冰护甲条）
                    SDL_FPoint head = IsometricRenderer::world_to_screen(static_cast<float>(x), static_cast<float>(y),
                                                                        gz, origin_x, origin_y);
                    float bar_y = head.y - (37.0f * scale);
                    float bar_w = 28.0f * scale;
                    SDL_FRect hp_bg{head.x - bar_w * 0.5f, bar_y, bar_w, 4.0f};
                    SDL_SetRenderDrawColor(renderer, 18, 22, 28, 215);
                    SDL_RenderFillRect(renderer, &hp_bg);

                    float hp_pct = std::clamp(static_cast<float>(actor.hp) / static_cast<float>(std::max(1, actor.max_hp)), 0.0f, 1.0f);
                    SDL_FRect hp_fg{head.x - bar_w * 0.5f, bar_y, bar_w * hp_pct, 4.0f};
                    if (actor.faction == Faction::Bridgeburners) {
                        SDL_SetRenderDrawColor(renderer, 65, 228, 110, 255);
                    } else if (actor.faction == Faction::ImperialClaw ||
                               actor.faction == Faction::JaghutTyrantRaest ||
                               actor.faction == Faction::ChaosVoidDemons) {
                        SDL_SetRenderDrawColor(renderer, 238, 68, 68, 255);
                    } else {
                        SDL_SetRenderDrawColor(renderer, 235, 195, 75, 255);
                    }
                    SDL_RenderFillRect(renderer, &hp_fg);

                    if (frost_armor > 0) {
                        float f_pct = std::clamp(static_cast<float>(frost_armor) / 150.0f, 0.0f, 1.0f);
                        SDL_FRect f_fg{head.x - bar_w * 0.5f, bar_y - 3.0f, bar_w * f_pct, 2.5f};
                        SDL_SetRenderDrawColor(renderer, 0, 230, 255, 245);
                        SDL_RenderFillRect(renderer, &f_fg);
                    }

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

        // C1. 鼠标悬停格高亮、A* 路径预览与锁定目标指示 (Phase 7)
        float view_z = IsoPicking::elevation_to_z(vp.view_elevation);
        if (!vp.show_title_screen && vp.hovered_tile.has_value() && map.in_bounds(*vp.hovered_tile)) {
            SDL_FColor hov_col{0.0f, 0.90f, 1.0f, 0.28f};
            IsometricRenderer::draw_iso_tile(
                renderer,
                static_cast<float>(vp.hovered_tile->x),
                static_cast<float>(vp.hovered_tile->y),
                view_z, origin_x, origin_y, hov_col
            );
        }
        if (!vp.active_mouse_path.empty()) {
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            for (size_t pi = 1; pi < vp.active_mouse_path.size(); ++pi) {
                const auto& node = vp.active_mouse_path[pi];
                float nz = IsoPicking::elevation_to_z(node.elev);
                SDL_FPoint np = IsometricRenderer::world_to_screen(
                    static_cast<float>(node.pos.x), static_cast<float>(node.pos.y),
                    nz, origin_x, origin_y
                );
                bool is_goal = (pi + 1 == vp.active_mouse_path.size());
                SDL_SetRenderDrawColor(renderer, is_goal ? 255 : 0, is_goal ? 215 : 230, is_goal ? 40 : 255, 220);
                SDL_FRect dot{np.x - (is_goal ? 5.0f : 3.0f), np.y - (is_goal ? 5.0f : 3.0f),
                              is_goal ? 10.0f : 6.0f, is_goal ? 10.0f : 6.0f};
                SDL_RenderFillRect(renderer, &dot);
            }
        }
        if (vp.selected_target != NULL_ENTITY && reg.has<PositionComponent>(vp.selected_target) &&
            reg.has<ActorComponent>(vp.selected_target) && reg.get<ActorComponent>(vp.selected_target).is_alive) {
            const auto& tp = reg.get<PositionComponent>(vp.selected_target);
            SectorId cur_sec = vp.world ? vp.world->active_sector_id() : SectorId::PhoenixInnQuarter;
            if (tp.sector == cur_sec) {
                float tz = IsoPicking::elevation_to_z(tp.elevation);
                SDL_FPoint sp = IsometricRenderer::world_to_screen(
                    static_cast<float>(tp.coord.x), static_cast<float>(tp.coord.y),
                    tz, origin_x, origin_y
                );
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                IsometricRenderer::draw_ellipse_outline(renderer, sp.x, sp.y + 1.0f, 19.0f, 9.5f, {255, 75, 75, 245}, 16);
            }
        }

        // C1.4. 阵型连线、警戒范围与高空狙击红线覆盖层 (Phase 15)
        TacticalOverlayRenderer::render_tactical_overlays(renderer, vp, reg, map, state, origin_x, origin_y, pulse);

        // C1.5. 地面战利品稀有度光柱 (Phase 12)
        VfxRenderer::render_ground_loot_pillars(renderer, vp, state, origin_x, origin_y, pulse);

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
                SDL_SetRenderDrawColor(renderer, 255, 215, 70, static_cast<Uint8>(190.0f * glow));
                SDL_FRect pillar{pt.x - 5.0f, pt.y - 34.0f, 10.0f, 34.0f};
                SDL_RenderFillRect(renderer, &pillar);
                IsometricRenderer::draw_ellipse_outline(renderer, pt.x, pt.y, 12.0f, 6.0f, {0, 235, 255, 230}, 12);
            }
        }

        // D. 极寒暴风雪大气粒子特效（暴君出世时席卷达鲁基斯坦）
        if (state.storyline.current_act >= StoryAct::Act2_TyrantAwakening) {
            float snow_w = static_cast<float>(std::max(1, clip_w));
            float snow_h = static_cast<float>(std::max(1, vp.height));
            if (vp.snowflakes.empty()) {
                vp.snowflakes.reserve(90);
                int iw = std::max(1, clip_w);
                int ih = std::max(1, vp.height);
                for (int i = 0; i < 90; ++i) {
                    vp.snowflakes.push_back({static_cast<float>(std::rand() % iw), static_cast<float>(std::rand() % ih)});
                }
            }
            SDL_SetRenderDrawColor(renderer, 200, 240, 255, 180);
            for (auto& s : vp.snowflakes) {
                s.x -= 2.6f;
                s.y += 1.8f;
                if (s.x < 0.0f) s.x += snow_w;
                if (s.x > snow_w) s.x -= snow_w;
                if (s.y > snow_h) s.y -= snow_h;
                SDL_FRect flake{s.x, s.y, 2.0f, 2.0f};
                SDL_RenderFillRect(renderer, &flake);
            }
        }

        // E. 战场粒子特效与交锋浮字层 (Phase 12)
        VfxRenderer::render_particles_and_floating_text(renderer, vp, state, origin_x, origin_y);

        // 释放剪裁区
        SDL_SetRenderClipRect(renderer, nullptr);
    }

private:
    static void draw_blue_fire_tile(
        SDL_Renderer* renderer,
        Vec2i tile,
        float gz,
        float origin_x,
        float origin_y,
        float pulse
    ) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        float flick = 0.78f + 0.22f * std::sin(pulse * 7.5f + static_cast<float>(tile.x * 5 + tile.y * 3));
        IsometricRenderer::draw_iso_tile(
            renderer, static_cast<float>(tile.x), static_cast<float>(tile.y), gz, origin_x, origin_y,
            {0.05f, 0.55f, 0.98f, 0.36f * flick}
        );
        SDL_FPoint c = IsometricRenderer::world_to_screen(static_cast<float>(tile.x), static_cast<float>(tile.y), gz, origin_x, origin_y);
        float sway = std::sin(pulse * 6.0f + static_cast<float>(tile.x + tile.y)) * 3.0f;
        IsometricRenderer::draw_filled_tri(renderer, {c.x - 9.0f, c.y + 1.0f}, {c.x - 1.0f, c.y + 1.0f}, {c.x - 5.0f + sway, c.y - 16.0f * flick}, {0.10f, 0.78f, 1.0f, 0.85f});
        IsometricRenderer::draw_filled_tri(renderer, {c.x - 2.0f, c.y + 2.0f}, {c.x + 8.0f, c.y + 2.0f}, {c.x + 3.0f - sway, c.y - 20.0f * flick}, {0.35f, 0.90f, 1.0f, 0.90f});
        IsometricRenderer::draw_filled_tri(renderer, {c.x - 4.0f, c.y + 1.0f}, {c.x + 4.0f, c.y + 1.0f}, {c.x + sway * 0.5f, c.y - 11.0f * flick}, {0.88f, 0.98f, 1.0f, 0.92f});
    }

    static void classify_actor_visual(
        const ActorComponent& actor,
        SDL_FColor& color,
        char& glyph,
        float& scale,
        CharacterArchetype& archetype
    ) {
        archetype = CharacterArchetype::Generic;
        if (actor.faction == Faction::Bridgeburners) {
            if (actor.actor_id == "kalam_mekhar") {
                color = {0.16f, 0.72f, 0.30f, 1.0f};
                glyph = 'K';
                archetype = CharacterArchetype::KalamAssassin;
            } else if (actor.actor_id == "fiddler") {
                color = {0.92f, 0.62f, 0.22f, 1.0f};
                glyph = 'F';
                archetype = CharacterArchetype::FiddlerSapper;
            } else {
                color = {0.62f, 0.24f, 0.92f, 1.0f};
                glyph = 'Q';
                archetype = CharacterArchetype::QuickBenMage;
            }
        } else if (actor.faction == Faction::ImperialClaw) {
            color = {0.86f, 0.16f, 0.18f, 1.0f};
            glyph = 'C';
            archetype = CharacterArchetype::ImperialClaw;
        } else if (actor.faction == Faction::JaghutTyrantRaest) {
            color = {0.06f, 0.85f, 1.0f, 1.0f};
            glyph = 'R';
            scale = 1.55f;
            archetype = CharacterArchetype::TyrantRaest;
        } else if (actor.faction == Faction::PhoenixInnCircle) {
            if (actor.actor_id == "kruppe") {
                color = {0.95f, 0.75f, 0.22f, 1.0f};
                glyph = 'P';
                scale = 1.22f;
                archetype = CharacterArchetype::Kruppe;
            } else {
                color = {0.85f, 0.50f, 0.22f, 1.0f};
                glyph = 'O';
                archetype = CharacterArchetype::CrokusThief;
            }
        } else if (actor.faction == Faction::TisteAndii) {
            color = {0.22f, 0.16f, 0.38f, 1.0f};
            glyph = 'A';
            scale = 1.40f;
            archetype = CharacterArchetype::AnomanderRake;
        } else if (actor.faction == Faction::CityAssassinsGuild) {
            color = {0.42f, 0.64f, 0.26f, 1.0f};
            glyph = 'C';
            archetype = CharacterArchetype::KalamAssassin;
        } else if (actor.faction == Faction::NeutralCivilians) {
            color = {0.58f, 0.64f, 0.72f, 1.0f};
            glyph = 'G';
            archetype = CharacterArchetype::CityGuard;
        } else if (actor.faction == Faction::TlanImass) {
            color = {0.86f, 0.82f, 0.68f, 1.0f};
            glyph = 'T';
            scale = 1.32f;
            archetype = CharacterArchetype::TlanImass;
        } else if (actor.faction == Faction::ChaosVoidDemons) {
            color = {0.85f, 0.20f, 0.95f, 1.0f};
            glyph = 'D';
            scale = 1.35f;
            archetype = CharacterArchetype::ChaosDemon;
        }
    }
};

} // namespace Malazan
