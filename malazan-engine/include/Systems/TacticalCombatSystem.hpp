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
                        HazardSystem::check_and_detonate_gas(p.coord, p.elevation, reg, map, state, out_logs);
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
                    act.take_damage(dot_dmg, dt);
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
                    if (!act.is_alive && act.faction != Faction::Bridgeburners) {
                        LootSystem::roll_enemy_loot(ent, reg, state, out_logs);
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
    [[nodiscard]] static TacticalModifiers evaluate_tactical_modifiers(
        Entity attacker,
        Entity target,
        Registry& reg,
        const DarujhistanMap& map,
        bool ignores_cover = false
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
        int32_t status_potency = 10
    ) {
        if (attacker == NULL_ENTITY || target == NULL_ENTITY ||
            !reg.has<ActorComponent>(attacker) || !reg.has<ActorComponent>(target) ||
            !reg.get<ActorComponent>(target).is_alive) {
            return 0;
        }

        bool ignores_cover = (dmg_type == DamageType::MoranthExplosive);
        TacticalModifiers mod = evaluate_tactical_modifiers(attacker, target, reg, map, ignores_cover);
        if (mod.has_high_ground) state.tactics.total_high_ground_strikes++;
        if (mod.is_flanked)      state.tactics.total_flanks_executed++;

        int32_t dmg = static_cast<int32_t>(std::round(static_cast<float>(base_damage) * mod.damage_multiplier));
        if (reg.has<InventoryComponent>(target)) {
            int32_t armor = reg.get<InventoryComponent>(target).get_total_armor_bonus();
            if (armor > 0) dmg = std::max(4, dmg - armor / 2);
        }

        auto& aact = reg.get<ActorComponent>(attacker);
        auto& tact = reg.get<ActorComponent>(target);
        tact.take_damage(dmg, dmg_type);

        out_logs.push_back(">>> 【战术打击】[" + aact.name + "] 命中 [" + tact.name + "] 造成 " +
                           std::to_string(dmg) + " 点伤害 " + mod.tag_summary);

        if (reg.has<PositionComponent>(target)) {
            const auto& tpos = reg.get<PositionComponent>(target);
            if (dmg_type == DamageType::MoranthExplosive) {
                VfxSystem::spawn_blue_fire_explosion(state, tpos.sector, tpos.coord, tpos.elevation, 18);
            } else {
                VfxSystem::spawn_hit_sparks(state, tpos.sector, tpos.coord, tpos.elevation, false);
            }
            VfxSystem::spawn_floating_text(state, tpos.sector, tpos.coord, tpos.elevation,
                                           "-" + std::to_string(dmg) + (mod.is_flanked ? " 夹击!" : (mod.has_high_ground ? " 高地!" : "")),
                                           255, 200, 70, 1.3f);
        }

        if (inflict_status.has_value() && tact.is_alive) {
            apply_status(target, *inflict_status, status_turns, status_potency, reg, state, out_logs);
        }

        if (!tact.is_alive) {
            FactionSystem::on_kill(attacker, target, reg, out_logs);
            if (tact.faction != Faction::Bridgeburners) {
                LootSystem::roll_enemy_loot(target, reg, state, out_logs);
            }
        }
        return dmg;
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
                ow.sector = pos.sector;
                ow.range = 4;
                ow.shots_remaining = 1;
                out_logs.push_back("【警戒伏击】[" + act.name + "] 维持 4 格哨戒伏击姿态，准备拦截逼近之敌！");
                return true;
            }
        }

        state.tactics.active_overwatches.push_back(OverwatchOrder{
            .watcher = watcher,
            .slot = slot,
            .sector = pos.sector,
            .range = 4,
            .shots_remaining = 1
        });
        VfxSystem::spawn_floating_text(state, pos.sector, pos.coord, pos.elevation,
                                       "警戒伏击就绪!", 80, 235, 255, 1.4f);
        state.audio.emit_sfx(SfxEvent::UiClick);
        out_logs.push_back("【警戒伏击】[" + act.name + "] 进入 4 格哨戒伏击姿态！敌军踏入射程将触发自动拦截反击。");
        return true;
    }

    // 当敌方单位移动或行动时检测所有警戒哨戒并触发自动拦截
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
                wpos.coord.manhattan_dist(mpos.coord) <= it->range) {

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

                out_logs.push_back("【警戒拦截触发!】[" + wact.name + "] 伏击截击移动中的 [" + mact.name + "]！");
                execute_tactical_attack(it->watcher, mover, base_dmg, dtype, reg, map, state, out_logs,
                                        status, st_turns, st_pot);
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
