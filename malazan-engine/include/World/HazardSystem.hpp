#pragma once
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include "Components/StatusEffectComponent.hpp"
#include "World/DarujhistanMap.hpp"
#include "Systems/CombatSystem.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace Malazan {

class HazardSystem {
public:
    static void spawn_gas_leak(
        WorldState& state,
        Vec2i pos,
        ElevationLevel elev,
        float conc,
        SectorId sector
    ) {
        for (auto& c : state.hazards.active_gas_clouds) {
            if (c.pos == pos && c.elev == elev && c.sector == sector) {
                c.concentration = std::min(100.0f, std::max(c.concentration, conc));
                c.is_combustible = true;
                return;
            }
        }
        state.hazards.active_gas_clouds.push_back(GasCloud{
            .pos = pos,
            .elev = elev,
            .concentration = std::clamp(conc, 0.0f, 100.0f),
            .is_combustible = true,
            .sector = sector
        });
    }

    static void spawn_fire(
        WorldState& state,
        Vec2i pos,
        ElevationLevel elev,
        int32_t turns,
        int32_t burn_dmg,
        SectorId sector
    ) {
        for (auto& f : state.hazards.active_fires) {
            if (f.pos == pos && f.elev == elev && f.sector == sector) {
                f.turns_remaining = std::max(f.turns_remaining, turns);
                f.burn_damage = std::max(f.burn_damage, burn_dmg);
                return;
            }
        }
        state.hazards.active_fires.push_back(BurningTile{
            .pos = pos,
            .elev = elev,
            .turns_remaining = turns,
            .burn_damage = burn_dmg,
            .sector = sector
        });
    }

    // OpenXcom 风格：轰塌屋顶时自动令站立其上的单位坠落至街面，结算坠落伤害与 1 回合眩晕
    static int32_t collapse_rooftop_with_fall(
        Vec2i pos,
        Registry& reg,
        DarujhistanMap& map,
        WorldState* state,
        SectorId sector,
        std::vector<std::string>* out_logs = nullptr,
        Entity instigator = NULL_ENTITY
    ) {
        if (!map.in_bounds(pos)) return 0;
        bool had_roof = (map.get_cell(pos, ElevationLevel::Rooftop).terrain != TileTerrain::EmptyAir);
        map.collapse_rooftop(pos);
        if (!had_roof) return 0;

        int32_t fallen_count = 0;
        for (auto [ent, epos, actor] : reg.view<PositionComponent, ActorComponent>()) {
            if (!actor.is_alive) continue;
            if (epos.sector == sector && epos.coord == pos && epos.elevation == ElevationLevel::Rooftop) {
                epos.elevation = ElevationLevel::Street;
                fallen_count++;

                constexpr int32_t kFallDamage = 32;
                CombatSystem::apply_damage(
                    instigator, ent, kFallDamage, DamageType::PhysicalPierce,
                    reg, state, out_logs, state != nullptr, false
                );
                if (actor.is_alive) {
                    if (!reg.has<StatusEffectComponent>(ent)) {
                        reg.emplace<StatusEffectComponent>(ent);
                    }
                    reg.get<StatusEffectComponent>(ent).apply(StatusEffectType::Stunned, 1, 0);
                }
                if (out_logs) {
                    out_logs->push_back(
                        "    * 【屋顶塌方坠落】[" + actor.name + "] 随崩塌瓦砾自高空坠落街面！"
                        "承受 32 点坠落伤害并眩晕 1 回合！(HP: " + std::to_string(actor.hp) + ")"
                    );
                }
            }
        }
        return fallen_count;
    }

    // BrogueCE 风格密闭判定：地下通道、窄巷、高浓度(>=75)或被墙体/气云/火焰半围合(>=2面)时触发剧烈爆燃，
    // 否则在开阔街面转为持续燃烧的蓝火火墙
    [[nodiscard]] static bool is_confined_gas_cell(
        Vec2i pos,
        ElevationLevel elev,
        float conc,
        const DarujhistanMap& map,
        const WorldState& state,
        SectorId sector
    ) {
        if (conc >= 75.0f) return true;
        if (elev == ElevationLevel::Underground) return true;
        if (map.in_bounds(pos) && map.get_cell(pos, ElevationLevel::Street).terrain == TileTerrain::NarrowAlley) {
            return true;
        }
        int32_t enclosed_sides = 0;
        const Vec2i dirs[4] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (const Vec2i& d : dirs) {
            Vec2i nb = pos + d;
            if (!map.in_bounds(nb)) {
                enclosed_sides++;
                continue;
            }
            if (map.get_cell(nb, elev).blocks_movement) {
                enclosed_sides++;
                continue;
            }
            bool has_gas_or_fire = false;
            for (const auto& c : state.hazards.active_gas_clouds) {
                if (c.sector == sector && c.elev == elev && c.pos == nb && c.concentration >= 25.0f) {
                    has_gas_or_fire = true;
                    break;
                }
            }
            if (!has_gas_or_fire) {
                for (const auto& f : state.hazards.active_fires) {
                    if (f.sector == sector && f.elev == elev && f.pos == nb && f.turns_remaining > 0) {
                        has_gas_or_fire = true;
                        break;
                    }
                }
            }
            if (has_gas_or_fire) enclosed_sides++;
        }
        return enclosed_sides >= 2;
    }

    // 明火诱爆判定：按区块与高度层精准引爆触及的瓦斯气云（密闭爆燃 vs 敞开蓝火墙）
    static bool check_and_detonate_gas(
        Vec2i spark_pos,
        ElevationLevel elev,
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        std::vector<std::string>& out_logs,
        SectorId sector
    ) {
        auto& clouds = state.hazards.active_gas_clouds;
        std::vector<size_t> ignited_indices;
        for (size_t i = 0; i < clouds.size(); ++i) {
            const auto& cloud = clouds[i];
            if (cloud.sector == sector && cloud.elev == elev &&
                cloud.pos.manhattan_dist(spark_pos) <= 2 && cloud.concentration >= 30.0f) {
                ignited_indices.push_back(i);
            }
        }

        if (ignited_indices.empty()) return false;

        struct IgnitedInfo {
            Vec2i pos;
            float conc;
            bool confined;
        };
        std::vector<IgnitedInfo> ignited;
        ignited.reserve(ignited_indices.size());
        for (size_t idx : ignited_indices) {
            const auto& c = clouds[idx];
            bool conf = is_confined_gas_cell(c.pos, elev, c.concentration, map, state, sector);
            ignited.push_back({c.pos, c.concentration, conf});
        }

        // 先删除已被点燃的气云，避免后续连锁重入
        for (auto it = ignited_indices.rbegin(); it != ignited_indices.rend(); ++it) {
            clouds.erase(clouds.begin() + static_cast<std::ptrdiff_t>(*it));
        }

        bool any_detonation = false;
        for (const auto& ig : ignited) {
            if (ig.confined) any_detonation = true;
        }

        if (any_detonation) {
            out_logs.push_back("=================================================================");
            out_logs.push_back("【高压瓦斯密闭爆燃!】受限空间内的蓝火煤气被明火剧烈引爆！");
            out_logs.push_back("高压冲击波瞬间席卷受波及区域并震裂周边屋顶！");
        } else {
            out_logs.push_back("【蓝火蔓延】开阔街面的稀薄瓦斯被点燃，化作熊熊燃烧的幽蓝火墙（持续 3 回合）！");
        }

        for (const auto& ig : ignited) {
            if (ig.confined) {
                collapse_rooftop_with_fall(ig.pos, reg, map, &state, sector, &out_logs);
                spawn_fire(state, ig.pos, elev, 2, 16, sector);

                for (auto [ent, pos, actor] : reg.view<PositionComponent, ActorComponent>()) {
                    if (!actor.is_alive) continue;
                    if (pos.sector == sector && pos.elevation == elev && pos.coord.manhattan_dist(ig.pos) <= 2) {
                        int32_t gas_dmg = std::max(1, static_cast<int32_t>(std::round(65.0f * state.deck.active_card.moranth_blast_mult)));
                        CombatSystem::apply_damage(NULL_ENTITY, ent, gas_dmg, DamageType::MoranthExplosive, reg, &state, &out_logs);
                        out_logs.push_back("    * [" + actor.name + "] 遭受瓦斯云爆冲击！承受 " + std::to_string(gas_dmg) + " 点剧烈爆震伤害！(HP: "
                                           + std::to_string(actor.hp) + ")");
                    }
                }
            } else {
                // 开阔处仅转为蓝火火墙并灼烧同格生物，不引发屋顶坍塌
                spawn_fire(state, ig.pos, elev, 3, 18, sector);
                for (auto [ent, pos, actor] : reg.view<PositionComponent, ActorComponent>()) {
                    if (!actor.is_alive) continue;
                    if (pos.sector == sector && pos.elevation == elev && pos.coord == ig.pos) {
                        CombatSystem::apply_damage(NULL_ENTITY, ent, 18, DamageType::WarrenFire, reg, &state, &out_logs);
                        out_logs.push_back("    * [" + actor.name + "] 被幽蓝火墙吞噬，承受 18 点灼烧伤害！(HP: "
                                           + std::to_string(actor.hp) + ")");
                    }
                }
            }
        }

        if (any_detonation) {
            out_logs.push_back("=================================================================");
        }
        return true;
    }

    // BrogueCE 风格回合末环境元胞推进：瓦斯四向扩散、下水道格栅上下渗流、火墙连锁引燃与灼烧衰减
    static void update_environment(
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        std::vector<std::string>& out_logs,
        SectorId active_sector
    ) {
        // 1. 瓦斯元胞扩散与跨下水道格栅垂直渗流
        std::vector<GasCloud> additions;
        const Vec2i dirs[4] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        bool seeped_notice = false;

        for (auto& c : state.hazards.active_gas_clouds) {
            if (c.sector != active_sector) continue;
            if (c.concentration >= 24.0f) {
                float spread = c.concentration * 0.22f;
                for (const Vec2i& d : dirs) {
                    Vec2i nb = c.pos + d;
                    if (!map.in_bounds(nb)) continue;
                    if (map.get_cell(nb, c.elev).blocks_movement) continue;
                    additions.push_back(GasCloud{
                        .pos = nb,
                        .elev = c.elev,
                        .concentration = spread,
                        .is_combustible = true,
                        .sector = active_sector
                    });
                }

                // 下水道铁格栅上下垂直渗流（Underground <-> Street）
                if (map.in_bounds(c.pos) && map.get_cell(c.pos, c.elev).terrain == TileTerrain::SewerGrateStairs) {
                    if (c.elev == ElevationLevel::Underground || c.elev == ElevationLevel::Street) {
                        ElevationLevel other_elev = (c.elev == ElevationLevel::Underground)
                            ? ElevationLevel::Street : ElevationLevel::Underground;
                        additions.push_back(GasCloud{
                            .pos = c.pos,
                            .elev = other_elev,
                            .concentration = c.concentration * 0.30f,
                            .is_combustible = true,
                            .sector = active_sector
                        });
                        seeped_notice = true;
                    }
                }
            }
            c.concentration *= 0.86f;
        }

        for (const auto& add : additions) {
            bool merged = false;
            for (auto& existing : state.hazards.active_gas_clouds) {
                if (existing.sector == add.sector && existing.elev == add.elev && existing.pos == add.pos) {
                    existing.concentration = std::min(100.0f, existing.concentration + add.concentration * 0.55f);
                    merged = true;
                    break;
                }
            }
            if (!merged && add.concentration >= 14.0f) {
                state.hazards.active_gas_clouds.push_back(add);
            }
        }

        // 清除稀薄散尽的气云，并限制单区块气云上限防止长局膨胀
        auto& clouds = state.hazards.active_gas_clouds;
        clouds.erase(std::remove_if(clouds.begin(), clouds.end(), [](const GasCloud& c) {
            return c.concentration < 12.0f;
        }), clouds.end());

        size_t sector_count = 0;
        for (const auto& c : clouds) {
            if (c.sector == active_sector) sector_count++;
        }
        if (sector_count > 48) {
            std::stable_sort(clouds.begin(), clouds.end(), [](const GasCloud& a, const GasCloud& b) {
                return a.concentration > b.concentration;
            });
            size_t kept = 0;
            clouds.erase(std::remove_if(clouds.begin(), clouds.end(), [&](const GasCloud& c) {
                if (c.sector != active_sector) return false;
                return (++kept) > 48;
            }), clouds.end());
        }

        if (seeped_notice) {
            out_logs.push_back("[环境连锁] 幽蓝煤气正顺着下水道铁格栅在地下管道与街面之间渗流蔓延！");
        }

        // 2. 活跃火墙连锁引燃邻格瓦斯 + 灼烧停留生物 + 回合衰减
        std::vector<std::pair<Vec2i, ElevationLevel>> fire_sparks;
        for (const auto& f : state.hazards.active_fires) {
            if (f.sector == active_sector && f.turns_remaining > 0) {
                fire_sparks.push_back({f.pos, f.elev});
            }
        }
        for (const auto& sp : fire_sparks) {
            bool adjacent_gas = false;
            for (const auto& c : state.hazards.active_gas_clouds) {
                if (c.sector == active_sector && c.elev == sp.second &&
                    c.pos.manhattan_dist(sp.first) <= 1 && c.concentration >= 30.0f) {
                    adjacent_gas = true;
                    break;
                }
            }
            if (adjacent_gas) {
                check_and_detonate_gas(sp.first, sp.second, reg, map, state, out_logs, active_sector);
            }
        }

        auto& fires = state.hazards.active_fires;
        for (auto& f : fires) {
            if (f.sector != active_sector || f.turns_remaining <= 0) continue;
            for (auto [ent, pos, actor] : reg.view<PositionComponent, ActorComponent>()) {
                if (!actor.is_alive) continue;
                if (pos.sector == active_sector && pos.elevation == f.elev && pos.coord == f.pos) {
                    CombatSystem::apply_damage(NULL_ENTITY, ent, f.burn_damage, DamageType::WarrenFire, reg, &state, &out_logs);
                    out_logs.push_back("    * [蓝火灼烧] [" + actor.name + "] 身陷燃烧火墙，受到 "
                                       + std::to_string(f.burn_damage) + " 点烈焰伤害！(HP: " + std::to_string(actor.hp) + ")");
                }
            }
            f.turns_remaining--;
        }
        fires.erase(std::remove_if(fires.begin(), fires.end(), [](const BurningTile& f) {
            return f.turns_remaining <= 0;
        }), fires.end());
    }
};

} // namespace Malazan
