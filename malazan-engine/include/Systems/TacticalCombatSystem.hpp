#pragma once
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include "Components/InventoryComponent.hpp"
#include "Components/StatusEffectComponent.hpp"
#include "World/DarujhistanMap.hpp"
#include "World/HazardSystem.hpp"
#include "Systems/FactionSystem.hpp"
#include "Systems/LootSystem.hpp"
#include "Systems/VfxSystem.hpp"
#include "Systems/CombatSystem.hpp"
#include "Systems/FOVSystem.hpp"
#include "Render/ScreenEffects.hpp"
#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace Malazan {

struct TacticalModifiers {
    bool has_high_ground{false};
    bool has_low_ground{false};
    bool target_in_cover{false};
    bool is_flanked{false};
    bool is_stealthed{false};
    int32_t flanking_allies{0};
    float damage_multiplier{1.0f};
    int32_t crit_bonus_pct{0};
    std::string tag_summary;
};

struct LosResult {
    bool clear{true};
    bool elevated_over_obstacles{false};
    bool obscured_by_gas{false};
    float obscuration{0.0f};
    int32_t distance{0};
    Vec2i blocked_at{-1, -1};
};

class TacticalCombatSystem {
public:
    static int32_t elevation_rank(ElevationLevel elev) {
        if (elev == ElevationLevel::Underground) return 0;
        if (elev == ElevationLevel::Street) return 1;
        return 2; // Rooftop
    }

    // 1. 施加状态异常
    static void apply_status(
        Entity target,
        StatusEffectType type,
        int32_t turns,
        int32_t potency,
        Registry& reg,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        if (target == NULL_ENTITY || !reg.has<ActorComponent>(target) || !reg.get<ActorComponent>(target).is_alive) {
            return;
        }
        if (!reg.has<StatusEffectComponent>(target)) {
            reg.emplace<StatusEffectComponent>(target, StatusEffectComponent{});
        }
        reg.get<StatusEffectComponent>(target).apply(type, turns, potency);

        const auto& act = reg.get<ActorComponent>(target);
        out_logs.push_back("【状态异常】[" + act.name + "] 陷入【" + status_effect_to_string(type) +
                           "】状态 (" + std::to_string(turns) + " 回合)");

        if (reg.has<PositionComponent>(target)) {
            const auto& pos = reg.get<PositionComponent>(target);
            uint8_t r = 255, g = 180, b = 60;
            if (type == StatusEffectType::Poisoned)         { r = 110; g = 235; b = 120; }
            else if (type == StatusEffectType::Chilled)     { r = 90;  g = 225; b = 255; }
            else if (type == StatusEffectType::Stunned)     { r = 255; g = 235; b = 70;  }
            else if (type == StatusEffectType::OtataralSilenced) { r = 225; g = 90; b = 60; }
            VfxSystem::spawn_floating_text(state, pos.sector, pos.coord, pos.elevation,
                                           status_effect_to_string(type) + "!", r, g, b, 1.25f);
        }
    }

    [[nodiscard]] static bool is_stunned(Entity ent, Registry& reg) {
        return ent != NULL_ENTITY && reg.has<StatusEffectComponent>(ent) &&
               reg.get<StatusEffectComponent>(ent).has(StatusEffectType::Stunned);
    }

    [[nodiscard]] static bool is_silenced(Entity ent, Registry& reg) {
        return ent != NULL_ENTITY && reg.has<StatusEffectComponent>(ent) &&
               reg.get<StatusEffectComponent>(ent).has(StatusEffectType::OtataralSilenced);
    }

    // 2. 每回合结算全图状态异常（DoT、灼烧引爆煤气、过期回收）
    static void tick_all_status_effects(
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        std::vector<Entity> affected;
        for (auto [ent, st] : reg.view<StatusEffectComponent>()) {
            if (!st.effects.empty()) affected.push_back(ent);
        }

        for (Entity ent : affected) {
            if (!reg.has<StatusEffectComponent>(ent) || !reg.has<ActorComponent>(ent)) continue;
            auto& st = reg.get<StatusEffectComponent>(ent);
            auto& act = reg.get<ActorComponent>(ent);
            if (!act.is_alive) {
                st.effects.clear();
                continue;
            }

            for (auto it = st.effects.begin(); it != st.effects.end(); ) {
                int32_t dot_dmg = 0;
                DamageType dt = DamageType::PhysicalPierce;
                uint8_t cr = 255, cg = 120, cb = 60;

                if (it->type == StatusEffectType::Burning) {
                    dot_dmg = std::max(8, it->potency);
                    dt = DamageType::WarrenFire;
                    cr = 255; cg = 145; cb = 40;
                    if (reg.has<PositionComponent>(ent)) {
                        const auto& p = reg.get<PositionComponent>(ent);
                        HazardSystem::check_and_detonate_gas(p.coord, p.elevation, reg, map, state, out_logs, p.sector);
                    }
                } else if (it->type == StatusEffectType::Poisoned) {
                    dot_dmg = std::max(6, it->potency);
                    dt = DamageType::PhysicalPierce;
                    cr = 100; cg = 230; cb = 110;
                } else if (it->type == StatusEffectType::Bleeding) {
                    dot_dmg = std::max(6, it->potency);
                    dt = DamageType::PhysicalSlash;
                    cr = 230; cg = 55; cb = 65;
                }

                if (dot_dmg > 0) {
                    CombatSystem::apply_damage(NULL_ENTITY, ent, dot_dmg, dt, reg, &state, &out_logs, false, false);
                    state.tactics.total_status_ticks++;
                    out_logs.push_back("【持续状态】[" + act.name + "] 因【" +
                                       status_effect_to_string(it->type) + "】承受 " +
                                       std::to_string(dot_dmg) + " 点伤害 (剩余 HP: " +
                                       std::to_string(act.hp) + ")");
                    if (reg.has<PositionComponent>(ent)) {
                        const auto& p = reg.get<PositionComponent>(ent);
                        VfxSystem::spawn_hit_sparks(state, p.sector, p.coord, p.elevation, false);
                        VfxSystem::spawn_floating_text(state, p.sector, p.coord, p.elevation,
                                                       "-" + std::to_string(dot_dmg) + " " + status_effect_to_string(it->type),
                                                       cr, cg, cb, 1.15f);
                    }
                }

                it->remaining_turns--;
                if (it->remaining_turns <= 0) {
                    it = st.effects.erase(it);
                } else {
                    ++it;
                }
            }
        }

        // 隐匿持续回合递减（到点自动显形，避免永久隐身免疫 AI 反击）
        for (auto [ent, stealth, act] : reg.view<StealthComponent, ActorComponent>()) {
            (void)ent;
            if (!act.is_alive || !stealth.in_stealth) continue;
            if (stealth.stealth_turns > 0) {
                stealth.stealth_turns--;
                if (stealth.stealth_turns <= 0) {
                    stealth.in_stealth = false;
                    stealth.stealth_turns = 0;
                    out_logs.push_back("【隐匿消散】" + act.name + " 的暗影伪装已到期，行踪暴露！");
                }
            }
        }
    }

    // 3. 掩体判定（检测目标面向攻击者方向或紧邻的建筑外墙/墓穴岩壁）
    [[nodiscard]] static bool has_directional_cover(
        Vec2i attacker_coord,
        Vec2i target_coord,
        ElevationLevel target_elev,
        const DarujhistanMap& map
    ) {
        int32_t dx = attacker_coord.x - target_coord.x;
        int32_t dy = attacker_coord.y - target_coord.y;
        std::vector<Vec2i> check_dirs;
        if (dx != 0) check_dirs.push_back({(dx > 0 ? 1 : -1), 0});
        if (dy != 0) check_dirs.push_back({0, (dy > 0 ? 1 : -1)});

        for (Vec2i d : check_dirs) {
            Vec2i adj{target_coord.x + d.x, target_coord.y + d.y};
            if (!map.in_bounds(adj)) continue;
            const Cell& cell = map.get_cell(adj, target_elev);
            if (cell.blocks_sight || cell.terrain == TileTerrain::BuildingWall ||
                cell.terrain == TileTerrain::CatacombWall || cell.has_gas_lamp) {
                return true;
            }
        }
        return false;
    }

    // 4. 综合战术修正评估：高地压制 + 掩体减伤 + 多人夹击破掩体 + 潜行背刺
    // 3b. 3D 视野线检测 (Bresenham Raycast)：屋顶高空视野可越过街面建筑墙与路灯，且沿途累积瓦斯/蓝火遮蔽度
    [[nodiscard]] static LosResult check_line_of_sight(
        Vec2i from,
        ElevationLevel from_elev,
        Vec2i to,
        ElevationLevel to_elev,
        const DarujhistanMap& map,
        const WorldState* state = nullptr,
        SectorId sector = SectorId::PhoenixInnQuarter
    ) {
        LosResult res;
        res.distance = from.manhattan_dist(to);
        if (from == to) return res;

        // 地下与地表之间仅允许在铁栅格处 1 格内互视
        if ((from_elev == ElevationLevel::Underground) != (to_elev == ElevationLevel::Underground)) {
            if (res.distance > 1) {
                res.clear = false;
                res.blocked_at = from;
            }
            return res;
        }

        bool rooftop_overwatch = (from_elev == ElevationLevel::Rooftop && to_elev == ElevationLevel::Street);

        int32_t x0 = from.x, y0 = from.y;
        int32_t x1 = to.x, y1 = to.y;
        int32_t dx = std::abs(x1 - x0), sx = (x0 < x1) ? 1 : -1;
        int32_t dy = -std::abs(y1 - y0), sy = (y0 < y1) ? 1 : -1;
        int32_t err = dx + dy;

        while (true) {
            int32_t e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
            if (x0 == x1 && y0 == y1) break;

            Vec2i cur{x0, y0};
            if (!map.in_bounds(cur)) {
                res.clear = false;
                res.blocked_at = cur;
                return res;
            }
            if (rooftop_overwatch) {
                // 屋顶俯瞰街面：街面墙体不再阻挡高空弹道，但记录越障标志
                if (map.get_cell(cur, ElevationLevel::Street).blocks_sight) {
                    res.elevated_over_obstacles = true;
                }
                if (map.get_cell(cur, ElevationLevel::Rooftop).blocks_sight) {
                    res.clear = false;
                    res.blocked_at = cur;
                    return res;
                }
            } else {
                ElevationLevel check_elev = (from_elev == ElevationLevel::Underground)
                    ? ElevationLevel::Underground : ElevationLevel::Street;
                if (map.get_cell(cur, check_elev).blocks_sight) {
                    res.clear = false;
                    res.blocked_at = cur;
                    return res;
                }
            }

            if (state) {
                ElevationLevel obs_elev = rooftop_overwatch ? ElevationLevel::Rooftop :
                    ((from_elev == ElevationLevel::Underground) ? ElevationLevel::Underground : ElevationLevel::Street);
                res.obscuration += FOVSystem::tile_obscuration(cur, obs_elev, state, sector);
                if (res.obscuration >= FOVSystem::OBSCURATION_THRESHOLD) {
                    res.clear = false;
                    res.obscured_by_gas = true;
                    res.blocked_at = cur;
                    return res;
                }
            }
        }
        return res;
    }

    // 3c. 可破坏掩体爆破：莫兰斯炸药/定向雷摧毁半径内街面建筑掩体与煤气灯，开放视野与通道
    static int32_t breach_cover_in_radius(
        Vec2i center,
        ElevationLevel elev,
        int32_t radius,
        int32_t blast_dmg,
        DarujhistanMap& map,
        WorldState& state,
        SectorId sector,
        std::vector<std::string>& out_logs
    ) {
        if (elev != ElevationLevel::Street) return 0;
        int32_t destroyed = 0;
        for (int32_t dy = -radius; dy <= radius; ++dy) {
            for (int32_t dx = -radius; dx <= radius; ++dx) {
                if (std::abs(dx) + std::abs(dy) > radius) continue;
                Vec2i pt{center.x + dx, center.y + dy};
                bool lamp_ruptured = false;
                if (map.damage_cover_at(pt, ElevationLevel::Street, blast_dmg, &lamp_ruptured)) {
                    destroyed++;
                    state.tactics.total_covers_destroyed++;
                    VfxSystem::spawn_blue_fire_explosion(state, sector, pt, ElevationLevel::Street, 14);
                    VfxSystem::spawn_floating_text(state, sector, pt, ElevationLevel::Street,
                                                   "掩体摧毁!", 255, 190, 70, 1.35f);
                    out_logs.push_back("【地形破坏】(" + std::to_string(pt.x) + "," + std::to_string(pt.y) +
                                       ") 处街面掩体被爆破化为瓦砾，视野与通道已完全打开！");
                    if (lamp_ruptured) {
                        state.hazards.active_gas_clouds.push_back(GasCloud{
                            .pos = pt,
                            .elev = ElevationLevel::Street,
                            .concentration = 90.0f,
                            .is_combustible = true,
                            .sector = sector
                        });
                        out_logs.push_back("【煤气灯破裂】爆破震裂蓝火煤气路灯，高压易燃瓦斯涌出街面！");
                    }
                }
            }
        }
        return destroyed;
    }

    [[nodiscard]] static TacticalModifiers evaluate_tactical_modifiers(
        Entity attacker,
        Entity target,
        Registry& reg,
        const DarujhistanMap& map,
        bool ignores_cover = false,
        const WorldState* state = nullptr
    ) {
        TacticalModifiers mod;
        if (attacker == NULL_ENTITY || target == NULL_ENTITY ||
            !reg.has<PositionComponent>(attacker) || !reg.has<PositionComponent>(target) ||
            !reg.has<ActorComponent>(attacker)) {
            return mod;
        }

        const auto& apos = reg.get<PositionComponent>(attacker);
        const auto& tpos = reg.get<PositionComponent>(target);
        const auto& aact = reg.get<ActorComponent>(attacker);

        // 4a. 高地 / 低地立体层级差
        int32_t arank = elevation_rank(apos.elevation);
        int32_t trank = elevation_rank(tpos.elevation);
        if (arank > trank) {
            mod.has_high_ground = true;
            mod.damage_multiplier *= 1.25f;
            mod.crit_bonus_pct += 15;
            mod.tag_summary += "[高地压制+25%]";
        } else if (arank < trank) {
            mod.has_low_ground = true;
            mod.damage_multiplier *= 0.85f;
            mod.tag_summary += "[仰攻受限-15%]";
        }

        // 4b. 夹击围攻判定（统计目标 2 格内攻击方的其他存活盟友）
        int32_t flankers = 0;
        for (auto [ent, pos, act] : reg.view<PositionComponent, ActorComponent>()) {
            if (ent == attacker || ent == target || !act.is_alive) continue;
            if (pos.sector != tpos.sector) continue;
            if (act.faction == aact.faction && pos.coord.manhattan_dist(tpos.coord) <= 2) {
                flankers++;
            }
        }
        if (flankers > 0) {
            mod.flanking_allies = std::min(flankers, 2);
            mod.is_flanked = true;
            mod.damage_multiplier *= (1.0f + 0.15f * static_cast<float>(mod.flanking_allies));
            mod.crit_bonus_pct += 10 * mod.flanking_allies;
            mod.tag_summary += "[夹击破防+" + std::to_string(15 * mod.flanking_allies) + "%]";
        }

        // 4c. 掩体防护判定（夹击或莫兰斯爆破可直接无视掩体）
        if (!ignores_cover && !mod.is_flanked &&
            has_directional_cover(apos.coord, tpos.coord, tpos.elevation, map)) {
            mod.target_in_cover = true;
            mod.damage_multiplier *= 0.70f;
            mod.tag_summary += "[掩体减伤-30%]";
        }

        // 4d. 潜行背刺加成
        if (reg.has<StealthComponent>(attacker) && reg.get<StealthComponent>(attacker).in_stealth) {
            mod.is_stealthed = true;
            mod.damage_multiplier *= 1.35f;
            mod.crit_bonus_pct += 20;
            mod.tag_summary += "[潜行突袭+35%]";
        }

        // 4e. 攻击者自身的异常减速/严寒削弱
        if (reg.has<StatusEffectComponent>(attacker)) {
            mod.damage_multiplier *= reg.get<StatusEffectComponent>(attacker).get_outgoing_damage_mult();
        }

        // 4f. 焚桥者三人小队战术阵型加成 (Phase 14)
        if (state != nullptr) {
            if (aact.faction == Faction::Bridgeburners) {
                if (state->squad.formation == SquadFormation::WedgeAssault) {
                    mod.damage_multiplier *= 1.15f;
                    mod.tag_summary += "[楔形突击+15%]";
                } else if (state->squad.formation == SquadFormation::RooftopOverwatch && mod.has_high_ground) {
                    mod.damage_multiplier *= 1.15f;
                    mod.tag_summary += "[散兵狙击+15%]";
                }
            }
            if (reg.has<ActorComponent>(target) &&
                reg.get<ActorComponent>(target).faction == Faction::Bridgeburners &&
                state->squad.formation == SquadFormation::PhalanxShield) {
                mod.damage_multiplier *= 0.80f;
                mod.tag_summary += "[盾墙减伤-20%]";
            }
        }

        return mod;
    }

    // 5. 执行完整战术打击（应用高地/夹击/掩体/护甲/状态异常/浮字/掉落）
    static int32_t execute_tactical_attack(
        Entity attacker,
        Entity target,
        int32_t base_damage,
        DamageType dmg_type,
        Registry& reg,
        const DarujhistanMap& map,
        WorldState& state,
        std::vector<std::string>& out_logs,
        std::optional<StatusEffectType> inflict_status = std::nullopt,
        int32_t status_turns = 2,
        int32_t status_potency = 10,
        bool force_ignore_cover = false
    ) {
        if (attacker == NULL_ENTITY || target == NULL_ENTITY ||
            !reg.has<ActorComponent>(attacker) || !reg.has<ActorComponent>(target) ||
            !reg.get<ActorComponent>(target).is_alive) {
            return 0;
        }

        bool ignores_cover = force_ignore_cover || (dmg_type == DamageType::MoranthExplosive);
        TacticalModifiers mod = evaluate_tactical_modifiers(attacker, target, reg, map, ignores_cover, &state);
        if (mod.has_high_ground) state.tactics.total_high_ground_strikes++;
        if (mod.is_flanked)      state.tactics.total_flanks_executed++;

        auto& aact = reg.get<ActorComponent>(attacker);
        auto& tact = reg.get<ActorComponent>(target);

        DamageOutcome outcome = CombatSystem::apply_damage(
            DamageSpec{
                .attacker = attacker,
                .target = target,
                .base_damage = base_damage,
                .multiplier = mod.damage_multiplier,
                .dmg_type = dmg_type,
                .apply_armor_reduction = true,
                .allow_oponn_crit = true,
                .emit_vfx = true,
                .is_crit = false,
                .floating_suffix = mod.is_flanked ? " 夹击!" : (mod.has_high_ground ? " 高地!" : "")
            },
            reg, &state, &out_logs
        );
        int32_t dmg = outcome.final_damage;

        out_logs.push_back(">>> 【战术打击】[" + aact.name + "] 命中 [" + tact.name + "] 造成 " +
                           std::to_string(dmg) + " 点伤害 " + mod.tag_summary);

        if (dmg_type == DamageType::MoranthExplosive && reg.has<PositionComponent>(target)) {
            const auto& tpos = reg.get<PositionComponent>(target);
            VfxSystem::spawn_blue_fire_explosion(state, tpos.sector, tpos.coord, tpos.elevation, 18);
        }

        if (inflict_status.has_value() && tact.is_alive) {
            apply_status(target, *inflict_status, status_turns, status_potency, reg, state, out_logs);
        }

        return dmg;
    }

    // 5b. 高空狙击视野打击 (High-Ground Snipe, Hotkey L)
    static int32_t execute_high_ground_snipe(
        Entity sniper,
        Entity target,
        Registry& reg,
        const DarujhistanMap& map,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        if (sniper == NULL_ENTITY || target == NULL_ENTITY ||
            !reg.has<PositionComponent>(sniper) || !reg.has<PositionComponent>(target) ||
            !reg.has<ActorComponent>(sniper) || !reg.has<ActorComponent>(target) ||
            !reg.get<ActorComponent>(target).is_alive) {
            return 0;
        }
        const auto& spos = reg.get<PositionComponent>(sniper);
        const auto& tpos = reg.get<PositionComponent>(target);
        if (spos.sector != tpos.sector) return 0;

        int32_t max_range = (spos.elevation == ElevationLevel::Rooftop) ? 8 : 5;
        if (state.squad.formation == SquadFormation::RooftopOverwatch) max_range += 2;

        LosResult los = check_line_of_sight(spos.coord, spos.elevation, tpos.coord, tpos.elevation, map, &state, spos.sector);
        if (los.distance > max_range) {
            out_logs.push_back("【狙击受阻】目标距离 " + std::to_string(los.distance) +
                               " 格超出当前狙击射程 (" + std::to_string(max_range) + " 格)。");
            return 0;
        }
        if (!los.clear) {
            if (los.obscured_by_gas) {
                out_logs.push_back("【瓦斯遮蔽】沿途浓重蓝火瓦斯/烟雾遮蔽度达 " +
                                   std::to_string(static_cast<int32_t>(std::lround(los.obscuration))) +
                                   "，无法锁定目标！");
            } else {
                out_logs.push_back("【视线受阻】弹道被 (" + std::to_string(los.blocked_at.x) + "," +
                                   std::to_string(los.blocked_at.y) + ") 建筑掩体阻挡！可攀登屋顶或使用莫兰斯炸药爆破掩体。");
            }
            return 0;
        }

        int32_t base_dmg = (spos.elevation == ElevationLevel::Rooftop && tpos.elevation == ElevationLevel::Street) ? 54 : 38;
        if (los.elevated_over_obstacles) {
            out_logs.push_back("【高空狙击视野】屋顶制高点越过街面建筑掩体锁定目标，发射精准狙杀！");
        }
        state.tactics.total_sniper_shots++;
        StatusEffectType st = (state.squad.active_slot == SquadMemberSlot::QuickBen)
            ? StatusEffectType::Burning : StatusEffectType::Bleeding;
        bool high_snipe_bypass = (spos.elevation == ElevationLevel::Rooftop && tpos.elevation == ElevationLevel::Street);
        return execute_tactical_attack(sniper, target, base_dmg, DamageType::PhysicalPierce,
                                       reg, map, state, out_logs, st, 2, 10, high_snipe_bypass);
    }

    // 6. 警戒哨戒 / 伏击拦截姿态 (Overwatch Stance)
    static bool enter_overwatch(
        Entity watcher,
        SquadMemberSlot slot,
        Registry& reg,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        if (watcher == NULL_ENTITY || !reg.has<ActorComponent>(watcher) || !reg.has<PositionComponent>(watcher) ||
            !reg.get<ActorComponent>(watcher).is_alive) {
            return false;
        }
        const auto& pos = reg.get<PositionComponent>(watcher);
        const auto& act = reg.get<ActorComponent>(watcher);

        // 刷新已有哨戒或新增哨戒令
        for (auto& ow : state.tactics.active_overwatches) {
            if (ow.watcher == watcher) {
                int32_t ow_range = (state.squad.formation == SquadFormation::RooftopOverwatch) ? 6 : 4;
                ow.sector = pos.sector;
                ow.range = ow_range;
                ow.shots_remaining = 1;
                out_logs.push_back("【警戒伏击】[" + act.name + "] 维持 4 格哨戒伏击姿态，准备拦截逼近之敌！");
                return true;
            }
        }

        int32_t ow_range = (state.squad.formation == SquadFormation::RooftopOverwatch) ? 6 : 4;
        state.tactics.active_overwatches.push_back(OverwatchOrder{
            .watcher = watcher,
            .slot = slot,
            .sector = pos.sector,
            .range = ow_range,
            .shots_remaining = 1
        });
        VfxSystem::spawn_floating_text(state, pos.sector, pos.coord, pos.elevation,
                                       "警戒伏击就绪!", 80, 235, 255, 1.4f);
        state.audio.emit_sfx(SfxEvent::UiClick);
        out_logs.push_back("【警戒伏击】[" + act.name + "] 进入 4 格哨戒伏击姿态！敌军踏入射程将触发自动拦截反击。");
        return true;
    }

    // OpenXcom 风格反应分数：反应力属性 × 当前剩余行动力占比 (energy / 1000)
    [[nodiscard]] static float compute_reaction_score(Entity ent, Registry& reg) {
        if (ent == NULL_ENTITY || !reg.has<TurnEnergyComponent>(ent)) return 0.0f;
        int32_t base = reg.has<ReactionComponent>(ent)
            ? reg.get<ReactionComponent>(ent).reactions : 50;
        float ready_frac = std::clamp(
            static_cast<float>(reg.get<TurnEnergyComponent>(ent).energy) / 1000.0f,
            0.0f, 1.0f
        );
        return static_cast<float>(base) * ready_frac;
    }

    // 当敌方单位移动或行动时检测所有警戒哨戒并按反应分数比拼（隐匿伏击必中）触发拦截
    static bool check_overwatch_triggers(
        Entity mover,
        Registry& reg,
        const DarujhistanMap& map,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        if (mover == NULL_ENTITY || !reg.has<ActorComponent>(mover) || !reg.has<PositionComponent>(mover)) {
            return false;
        }
        const auto& mact = reg.get<ActorComponent>(mover);
        if (!mact.is_alive) return false;
        const auto& mpos = reg.get<PositionComponent>(mover);

        bool triggered_any = false;
        auto& list = state.tactics.active_overwatches;
        for (auto it = list.begin(); it != list.end(); ) {
            if (it->shots_remaining <= 0 || it->watcher == NULL_ENTITY ||
                !reg.has<ActorComponent>(it->watcher) || !reg.get<ActorComponent>(it->watcher).is_alive ||
                !reg.has<PositionComponent>(it->watcher)) {
                it = list.erase(it);
                continue;
            }

            const auto& wact = reg.get<ActorComponent>(it->watcher);
            const auto& wpos = reg.get<PositionComponent>(it->watcher);
            if (wpos.sector == mpos.sector &&
                FactionSystem::are_factions_hostile(wact.faction, mact.faction) &&
                wpos.coord.manhattan_dist(mpos.coord) <= it->range &&
                check_line_of_sight(wpos.coord, wpos.elevation, mpos.coord, mpos.elevation, map, &state, wpos.sector).clear) {

                bool is_ambush = reg.has<StealthComponent>(it->watcher) &&
                                 reg.get<StealthComponent>(it->watcher).in_stealth;
                float watcher_score = compute_reaction_score(it->watcher, reg);
                float mover_score = compute_reaction_score(mover, reg);

                if (!is_ambush && watcher_score <= mover_score) {
                    if (wact.faction == Faction::Bridgeburners || mact.faction == Faction::Bridgeburners) {
                        out_logs.push_back(
                            "【警戒未触发】[" + wact.name + "] 反应分数(" +
                            std::to_string(static_cast<int32_t>(std::lround(watcher_score))) +
                            ") 未能压过 [" + mact.name + "](" +
                            std::to_string(static_cast<int32_t>(std::lround(mover_score))) + ")，哨戒继续保留。"
                        );
                    }
                    ++it;
                    continue;
                }

                int32_t base_dmg = 38;
                DamageType dtype = DamageType::PhysicalPierce;
                StatusEffectType status = StatusEffectType::Poisoned;
                int32_t st_turns = 2;
                int32_t st_pot = 10;

                if (it->slot == SquadMemberSlot::QuickBen) {
                    base_dmg = 42;
                    dtype = DamageType::WarrenFire;
                    status = StatusEffectType::Burning;
                    st_pot = 12;
                } else if (it->slot == SquadMemberSlot::Fiddler) {
                    base_dmg = 44;
                    dtype = DamageType::MoranthExplosive;
                    status = StatusEffectType::Stunned;
                    st_turns = 1;
                    st_pot = 0;
                }

                if (is_ambush) {
                    out_logs.push_back("【隐匿警戒伏击!】[" + wact.name + "] 自暗影暴起截击 [" + mact.name + "]！（无视反应判定）");
                } else {
                    out_logs.push_back(
                        "【警戒拦截触发!】[" + wact.name + "] 反应压制(" +
                        std::to_string(static_cast<int32_t>(std::lround(watcher_score))) + " > " +
                        std::to_string(static_cast<int32_t>(std::lround(mover_score))) +
                        ") 截击移动中的 [" + mact.name + "]！"
                    );
                }

                execute_tactical_attack(it->watcher, mover, base_dmg, dtype, reg, map, state, out_logs,
                                        status, st_turns, st_pot);
                if (is_ambush && reg.has<StealthComponent>(it->watcher)) {
                    reg.get<StealthComponent>(it->watcher).in_stealth = false;
                    reg.get<StealthComponent>(it->watcher).stealth_turns = 0;
                }
                state.tactics.total_overwatch_triggers++;
                it->shots_remaining--;
                triggered_any = true;

                if (it->shots_remaining <= 0) {
                    it = list.erase(it);
                } else {
                    ++it;
                }
                if (!reg.get<ActorComponent>(mover).is_alive) break;
            } else {
                ++it;
            }
        }
        return triggered_any;
    }
};

} // namespace Malazan
