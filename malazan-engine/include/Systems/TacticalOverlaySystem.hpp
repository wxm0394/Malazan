#pragma once
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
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

struct TacticalOverlaySnapshot {
    std::vector<Vec2i> rubble_tiles;
    SniperSightlineOverlay sniper_line;
    SquadFormation formation{SquadFormation::WedgeAssault};
    std::vector<Vec2i> formation_anchors;
    std::vector<ElevationLevel> formation_anchor_elevs;
    std::vector<FormationLinkOverlay> formation_links;
    std::vector<OverwatchZoneOverlay> overwatch_zones;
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
                    lpos.coord, lpos.elevation, tpos.coord, tpos.elevation, map);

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
                    snap.sniper_line.label = "掩体阻挡";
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

        return snap;
    }
};

} // namespace Malazan
