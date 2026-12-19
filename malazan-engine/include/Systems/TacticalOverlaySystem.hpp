#pragma once
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include "Components/AIComponent.hpp"
#include "Systems/FactionSystem.hpp"
#include "Systems/PathfindingSystem.hpp"
#include <algorithm>
#include <cmath>
#include "World/DarujhistanMap.hpp"
#include "Systems/SquadTacticsSystem.hpp"
#include "Systems/TacticalCombatSystem.hpp"

#include <string>
#include <vector>

namespace Malazan {

struct SniperSightlineOverlay {
    bool active{false};
    Vec2i from{0, 0};
    ElevationLevel from_elev{ElevationLevel::Street};
    Vec2i to{0, 0};
    ElevationLevel to_elev{ElevationLevel::Street};
    LosResult los{};
    bool is_high_ground_snipe{false};
    bool in_range{false};
    std::string label;
};

struct FormationLinkOverlay {
    Vec2i from{0, 0};
    ElevationLevel from_elev{ElevationLevel::Street};
    Vec2i to{0, 0};
    ElevationLevel to_elev{ElevationLevel::Street};
};

struct OverwatchZoneOverlay {
    Entity watcher{NULL_ENTITY};
    SquadMemberSlot slot{SquadMemberSlot::Kalam};
    Vec2i center{0, 0};
    ElevationLevel elev{ElevationLevel::Street};
    int32_t range{4};
};

struct EnemyVisionIntentOverlay {
    Entity enemy{NULL_ENTITY};
    Vec2i origin{0, 0};
    ElevationLevel elev{ElevationLevel::Street};
    AIBehaviorState ai_state{AIBehaviorState::Patrol};
    float facing_angle{0.0f};
    int32_t sight_range{6};
    std::vector<Vec2i> vision_tiles;
    std::vector<PathNode> intent_path;
    Vec2i intent_goal{0, 0};
    bool has_intent_goal{false};
    std::string intent_tag;
};

struct TacticalOverlaySnapshot {
    std::vector<Vec2i> rubble_tiles;
    SniperSightlineOverlay sniper_line;
    SquadFormation formation{SquadFormation::WedgeAssault};
    std::vector<Vec2i> formation_anchors;
    std::vector<ElevationLevel> formation_anchor_elevs;
    std::vector<FormationLinkOverlay> formation_links;
    std::vector<OverwatchZoneOverlay> overwatch_zones;
    std::vector<EnemyVisionIntentOverlay> enemy_vision_intents;
};

class TacticalOverlaySystem {
public:
    [[nodiscard]] static TacticalOverlaySnapshot build_overlay_snapshot(
        Registry& reg,
        const DarujhistanMap& map,
        const WorldState& state,
        Entity selected_target,
        SectorId active_sector
    ) {
        TacticalOverlaySnapshot snap;
        snap.formation = state.squad.formation;

        // 1. 收集当前区块已被爆破摧毁的瓦砾残骸格位
        for (int32_t y = 0; y < map.height(); ++y) {
            for (int32_t x = 0; x < map.width(); ++x) {
                const Cell& c = map.get_cell({x, y}, ElevationLevel::Street);
                if (c.terrain == TileTerrain::DestroyedRubble || c.cover_destroyed) {
                    snap.rubble_tiles.push_back({x, y});
                }
            }
        }

        // 2. 收集焚桥者三人小队成员阵位与阵型连线
        std::vector<Entity> squad_members;
        for (SquadMemberSlot s : {SquadMemberSlot::Kalam, SquadMemberSlot::QuickBen, SquadMemberSlot::Fiddler}) {
            Entity m = SquadTacticsSystem::get_member(state, s);
            if (m == NULL_ENTITY || !reg.has<ActorComponent>(m) || !reg.get<ActorComponent>(m).is_alive ||
                !reg.has<PositionComponent>(m)) {
                continue;
            }
            const auto& pos = reg.get<PositionComponent>(m);
            if (pos.sector != active_sector) continue;
            squad_members.push_back(m);
            snap.formation_anchors.push_back(pos.coord);
            snap.formation_anchor_elevs.push_back(pos.elevation);
        }

        Entity leader = SquadTacticsSystem::get_active_member(state, reg);
        if (leader != NULL_ENTITY && reg.has<PositionComponent>(leader) &&
            reg.get<PositionComponent>(leader).sector == active_sector) {
            const auto& lpos = reg.get<PositionComponent>(leader);
            for (Entity m : squad_members) {
                if (m == leader) continue;
                const auto& mpos = reg.get<PositionComponent>(m);
                snap.formation_links.push_back(FormationLinkOverlay{
                    .from = lpos.coord,
                    .from_elev = lpos.elevation,
                    .to = mpos.coord,
                    .to_elev = mpos.elevation
                });
            }
        }

        // 3. 构建主控队员到锁定目标的高空狙击红线 / 视野阻挡预览
        if (leader != NULL_ENTITY && selected_target != NULL_ENTITY && leader != selected_target &&
            reg.has<PositionComponent>(leader) && reg.has<PositionComponent>(selected_target) &&
            reg.has<ActorComponent>(selected_target) && reg.get<ActorComponent>(selected_target).is_alive) {
            const auto& lpos = reg.get<PositionComponent>(leader);
            const auto& tpos = reg.get<PositionComponent>(selected_target);
            if (lpos.sector == active_sector && tpos.sector == active_sector) {
                int32_t max_range = (lpos.elevation == ElevationLevel::Rooftop) ? 8 : 5;
                if (state.squad.formation == SquadFormation::RooftopOverwatch) max_range += 2;

                LosResult los = TacticalCombatSystem::check_line_of_sight(
                    lpos.coord, lpos.elevation, tpos.coord, tpos.elevation, map, &state, active_sector);

                snap.sniper_line.active = true;
                snap.sniper_line.from = lpos.coord;
                snap.sniper_line.from_elev = lpos.elevation;
                snap.sniper_line.to = tpos.coord;
                snap.sniper_line.to_elev = tpos.elevation;
                snap.sniper_line.los = los;
                snap.sniper_line.in_range = (los.distance <= max_range);
                snap.sniper_line.is_high_ground_snipe =
                    (lpos.elevation == ElevationLevel::Rooftop && tpos.elevation == ElevationLevel::Street && los.clear);

                if (!los.clear) {
                    snap.sniper_line.label = los.obscured_by_gas ? "瓦斯遮蔽" : "掩体阻挡";
                } else if (!snap.sniper_line.in_range) {
                    snap.sniper_line.label = "超出射程";
                } else if (snap.sniper_line.is_high_ground_snipe) {
                    snap.sniper_line.label = "高空狙击 [L]";
                } else {
                    snap.sniper_line.label = "视野贯通 [L]";
                }
            }
        }

        // 4. 收集当前区块警戒哨戒范围标记
        for (const auto& ow : state.tactics.active_overwatches) {
            if (ow.sector != active_sector || ow.shots_remaining <= 0 || ow.watcher == NULL_ENTITY) continue;
            if (!reg.has<ActorComponent>(ow.watcher) || !reg.get<ActorComponent>(ow.watcher).is_alive ||
                !reg.has<PositionComponent>(ow.watcher)) {
                continue;
            }
            const auto& wpos = reg.get<PositionComponent>(ow.watcher);
            snap.overwatch_zones.push_back(OverwatchZoneOverlay{
                .watcher = ow.watcher,
                .slot = ow.slot,
                .center = wpos.coord,
                .elev = wpos.elevation,
                .range = ow.range
            });
        }

        // 5. 收集当前区块敌对 AI 的可见视野扇区（受建筑/墙体 LOS 遮挡）与巡逻/追击意图路径
        constexpr float kPi = 3.14159265f;
        auto wrap_angle = [](float a) -> float {
            while (a > kPi) a -= 2.0f * kPi;
            while (a < -kPi) a += 2.0f * kPi;
            return a;
        };

        for (auto [ent, ai, actor, pos] : reg.view<AIComponent, ActorComponent, PositionComponent>()) {
            if (!actor.is_alive || pos.sector != active_sector) continue;
            if (!FactionSystem::are_factions_hostile(Faction::Bridgeburners, actor.faction)) continue;

            EnemyVisionIntentOverlay ov;
            ov.enemy = ent;
            ov.origin = pos.coord;
            ov.elev = pos.elevation;
            ov.ai_state = ai.state;
            ov.sight_range = std::clamp(ai.sight_range, 2, 8);

            // 5A. 推导下一阶段移动目标与 A* 意图路径
            ElevationLevel goal_elev = pos.elevation;
            if (ai.state == AIBehaviorState::Patrol) {
                ov.intent_tag = "巡逻";
                if (!ai.patrol_waypoints.empty()) {
                    size_t wp_idx = ai.current_waypoint_idx % ai.patrol_waypoints.size();
                    Vec2i wp = ai.patrol_waypoints[wp_idx];
                    if (wp == pos.coord && ai.patrol_waypoints.size() > 1) {
                        wp = ai.patrol_waypoints[(wp_idx + 1) % ai.patrol_waypoints.size()];
                    }
                    ov.intent_goal = wp;
                    ov.has_intent_goal = (wp != pos.coord);
                }
            } else if (ai.state == AIBehaviorState::Suspicious) {
                ov.intent_tag = "调查";
                ov.intent_goal = ai.target_interest_pos;
                ov.has_intent_goal = (ov.intent_goal != pos.coord && map.in_bounds(ov.intent_goal));
            } else if (ai.state == AIBehaviorState::Combat) {
                ov.intent_tag = "追击";
                if (leader != NULL_ENTITY && reg.has<PositionComponent>(leader) &&
                    reg.get<PositionComponent>(leader).sector == active_sector) {
                    ov.intent_goal = reg.get<PositionComponent>(leader).coord;
                    goal_elev = reg.get<PositionComponent>(leader).elevation;
                    ov.has_intent_goal = (ov.intent_goal != pos.coord);
                } else if (map.in_bounds(ai.target_interest_pos) && ai.target_interest_pos != pos.coord) {
                    ov.intent_goal = ai.target_interest_pos;
                    ov.has_intent_goal = true;
                }
            } else if (ai.state == AIBehaviorState::Panicked) {
                ov.intent_tag = "恐慌";
                ov.intent_goal = ai.target_interest_pos;
                ov.has_intent_goal = (ov.intent_goal != pos.coord && map.in_bounds(ov.intent_goal));
            } else {
                ov.intent_tag = "撤退";
                ov.intent_goal = ai.target_interest_pos;
                ov.has_intent_goal = (ov.intent_goal != pos.coord && map.in_bounds(ov.intent_goal));
            }

            if (ov.has_intent_goal) {
                auto path = PathfindingSystem::find_path(
                    PathNode{pos.coord, pos.elevation},
                    PathNode{ov.intent_goal, goal_elev},
                    map, pos.can_climb_roofs
                );
                if (path.size() > 7) path.resize(7);
                ov.intent_path = std::move(path);
            }

            // 5B. 推导朝向角（优先沿 A* 第一步方向，其次目标点，默认面向主控或正东）
            if (ov.intent_path.size() >= 2) {
                float dx = static_cast<float>(ov.intent_path[1].pos.x - pos.coord.x);
                float dy = static_cast<float>(ov.intent_path[1].pos.y - pos.coord.y);
                ov.facing_angle = std::atan2(dy, dx);
            } else if (ov.has_intent_goal) {
                float dx = static_cast<float>(ov.intent_goal.x - pos.coord.x);
                float dy = static_cast<float>(ov.intent_goal.y - pos.coord.y);
                ov.facing_angle = std::atan2(dy, dx);
            } else if (leader != NULL_ENTITY && reg.has<PositionComponent>(leader) &&
                       reg.get<PositionComponent>(leader).sector == active_sector) {
                const auto& lp = reg.get<PositionComponent>(leader).coord;
                ov.facing_angle = std::atan2(static_cast<float>(lp.y - pos.coord.y),
                                             static_cast<float>(lp.x - pos.coord.x));
            }

            // 5C. 计算受建筑/墙体视线遮挡的可见视野扇区瓦片
            // Patrol: ±48° 扇区 | Suspicious: ±70° 警戒扇区 | Combat: 全向 360° 感知
            float half_cone = 0.84f;
            if (ai.state == AIBehaviorState::Suspicious) half_cone = 1.22f;
            else if (ai.state == AIBehaviorState::Combat) half_cone = kPi + 0.05f;

            int32_t r = ov.sight_range;
            float max_euclid = static_cast<float>(r) + 0.35f;
            for (int32_t dy = -r; dy <= r; ++dy) {
                for (int32_t dx = -r; dx <= r; ++dx) {
                    if (dx == 0 && dy == 0) continue;
                    Vec2i cand{pos.coord.x + dx, pos.coord.y + dy};
                    if (!map.in_bounds(cand)) continue;
                    float dist = std::hypot(static_cast<float>(dx), static_cast<float>(dy));
                    if (dist > max_euclid) continue;

                    float ang = std::atan2(static_cast<float>(dy), static_cast<float>(dx));
                    if (std::fabs(wrap_angle(ang - ov.facing_angle)) > half_cone) continue;

                    const Cell& c = map.get_cell(cand, pos.elevation);
                    if (c.terrain == TileTerrain::BuildingWall || c.terrain == TileTerrain::CatacombWall) continue;

                    LosResult los = TacticalCombatSystem::check_line_of_sight(
                        pos.coord, pos.elevation, cand, pos.elevation, map, &state, active_sector);
                    if (los.clear) {
                        ov.vision_tiles.push_back(cand);
                    }
                }
            }

            snap.enemy_vision_intents.push_back(std::move(ov));
        }

        return snap;
    }
};

} // namespace Malazan
