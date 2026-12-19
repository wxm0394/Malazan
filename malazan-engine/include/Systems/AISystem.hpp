#pragma once
#include "Core/ECS.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include "Components/AIComponent.hpp"
#include "Components/BossComponent.hpp"
#include "Components/OtataralComponent.hpp"
#include "Components/InventoryComponent.hpp"
#include "World/DarujhistanMap.hpp"
#include "Systems/DeckOfDragonsSystem.hpp"
#include "Systems/PathfindingSystem.hpp"
#include "Systems/OtataralSystem.hpp"
#include "Systems/WarrenRiftSystem.hpp"
#include "Systems/FactionSystem.hpp"
#include "Systems/LootSystem.hpp"
#include "Systems/VfxSystem.hpp"
#include "Systems/TurnSystem.hpp"
#include "Systems/TacticalCombatSystem.hpp"
#include "Systems/CombatSystem.hpp"
#include "Render/ScreenEffects.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <random>

namespace Malazan {

class AISystem {
public:
    // 按 ToME 能量与 speed 调度推进世界回合：高速度角色（如卡拉姆 1350）可相对低速敌人（1000）获得额外行动回合
    static int32_t advance_energy_scheduled_turns(
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        Entity player_ent,
        std::vector<std::string>& out_logs,
        int32_t player_action_cost = 1000
    ) {
        if (player_ent == NULL_ENTITY || !reg.has<PositionComponent>(player_ent) || !reg.has<ActorComponent>(player_ent)) {
            return 0;
        }
        if (!reg.has<TurnEnergyComponent>(player_ent)) {
            update_ai_turns(reg, map, state, player_ent, out_logs);
            return 1;
        }

        auto& p_energy = reg.get<TurnEnergyComponent>(player_ent);
        const auto& p_actor = reg.get<ActorComponent>(player_ent);
        const auto& p_pos = reg.get<PositionComponent>(player_ent);
        if (player_action_cost > 0) p_energy.consume(player_action_cost);

        // 预先收集一次本区块活跃 AI 实体，避免每次 AI 行动都 O(n^2) 全表重建
        std::vector<Entity> sector_ai_entities;
        for (auto [e_it, aic_it, act_it, pos_it, en_it] :
             reg.view<AIComponent, ActorComponent, PositionComponent, TurnEnergyComponent>()) {
            (void)aic_it; (void)en_it;
            if (act_it.is_alive && act_it.faction != p_actor.faction && pos_it.sector == p_pos.sector) {
                sector_ai_entities.push_back(e_it);
            }
        }

        int32_t ai_actions_taken = 0;
        constexpr int32_t MAX_AI_ACTIONS_PER_TURN = 64;
        for (int32_t guard = 0; guard < MAX_AI_ACTIONS_PER_TURN; ++guard) {
            Entity ready = TurnSystem::advance_until_actor_ready(reg, state);
            if (ready == NULL_ENTITY || ready == player_ent) {
                break;
            }
            if (!reg.has<TurnEnergyComponent>(ready) || !reg.has<ActorComponent>(ready)) {
                break;
            }
            auto& r_act = reg.get<ActorComponent>(ready);
            if (!r_act.is_alive) {
                reg.get<TurnEnergyComponent>(ready).consume(1000);
                continue;
            }
            // 同阵营队友或非 AI 实体，或异区实体：消耗本时间片能量但不越区行动
            if (!reg.has<AIComponent>(ready) || r_act.faction == p_actor.faction ||
                !reg.has<PositionComponent>(ready) || reg.get<PositionComponent>(ready).sector != p_pos.sector) {
                reg.get<TurnEnergyComponent>(ready).consume(1000);
                continue;
            }
            execute_single_ai_turn(ready, player_ent, sector_ai_entities, reg, map, state, out_logs);
            ai_actions_taken++;
        }
        return ai_actions_taken;
    }

    // 执行所有 AI 实体的自主战术决策回合（含 Boss 三阶段机制、敌人差异化技能与 3D A* 寻路）
    static void update_ai_turns(
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        Entity player_ent,
        std::vector<std::string>& out_logs
    ) {
        if (player_ent == NULL_ENTITY || !reg.has<PositionComponent>(player_ent) || !reg.has<ActorComponent>(player_ent)) {
            return;
        }

        auto& player_pos = reg.get<PositionComponent>(player_ent);
        auto& player_actor = reg.get<ActorComponent>(player_ent);

        // 先收集当前活跃 AI 实体，避免在 Boss 三阶段裂隙生成新实体时影响迭代
        std::vector<Entity> ai_entities;
        for (auto [ai_ent, ai_comp, actor, pos, energy] :
             reg.view<AIComponent, ActorComponent, PositionComponent, TurnEnergyComponent>()) {
            (void)ai_comp;
            (void)energy;
            if (!actor.is_alive) continue;
            if (actor.faction == player_actor.faction) continue;
            if (pos.sector != player_pos.sector) continue; // 跨区块隔离
            ai_entities.push_back(ai_ent);
        }

        for (Entity ai_ent : ai_entities) {
            execute_single_ai_turn(ai_ent, player_ent, ai_entities, reg, map, state, out_logs);
        }
    }

private:
    static void execute_single_ai_turn(
        Entity ai_ent,
        Entity player_ent,
        const std::vector<Entity>& ai_entities,
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        if (player_ent == NULL_ENTITY || !reg.has<PositionComponent>(player_ent) || !reg.has<ActorComponent>(player_ent)) {
            return;
        }
        auto& player_pos = reg.get<PositionComponent>(player_ent);
        auto& player_actor = reg.get<ActorComponent>(player_ent);
        bool player_stealthed = false;
        float player_stealth_val = 0.0f;
        if (reg.has<StealthComponent>(player_ent)) {
            auto& st = reg.get<StealthComponent>(player_ent);
            player_stealthed = st.in_stealth;
            player_stealth_val = st.stealth_power * state.deck.active_card.stealth_mult;
        }
            if (!reg.has<AIComponent>(ai_ent) || !reg.has<ActorComponent>(ai_ent) ||
                !reg.has<PositionComponent>(ai_ent) || !reg.has<TurnEnergyComponent>(ai_ent)) {
                return;
            }
            auto& ai_comp = reg.get<AIComponent>(ai_ent);
            auto& actor = reg.get<ActorComponent>(ai_ent);
            auto& pos = reg.get<PositionComponent>(ai_ent);
            auto& energy = reg.get<TurnEnergyComponent>(ai_ent);
            if (!actor.is_alive) return;

            if (ai_comp.skill_cooldown > 0) {
                ai_comp.skill_cooldown--;
            }

            if (TacticalCombatSystem::is_stunned(ai_ent, reg)) {
                out_logs.push_back("【震荡眩晕】[" + actor.name + "] 陷入眩晕状态，本回合无法行动！");
                energy.consume(1000);
                return;
            }

            // OpenXcom 风格恐慌状态：弃战向远离玩家的方向仓皇逃窜（无法攻击或施放技能）
            bool is_panicked = (ai_comp.state == AIBehaviorState::Panicked) ||
                               (reg.has<MoraleComponent>(ai_ent) && reg.get<MoraleComponent>(ai_ent).panicked_turns > 0);
            if (is_panicked && !reg.has<JaghutTyrantComponent>(ai_ent)) {
                ai_comp.state = AIBehaviorState::Panicked;
                static constexpr Vec2i kDirs[4] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                Vec2i best_tile = pos.coord;
                int32_t best_dist = pos.coord.manhattan_dist(player_pos.coord);
                for (Vec2i d : kDirs) {
                    Vec2i cand{pos.coord.x + d.x, pos.coord.y + d.y};
                    if (!map.in_bounds(cand)) continue;
                    const Cell& c = map.get_cell(cand, pos.elevation);
                    if (c.blocks_movement) continue;
                    int32_t cd = cand.manhattan_dist(player_pos.coord);
                    if (cd > best_dist) {
                        best_dist = cd;
                        best_tile = cand;
                    }
                }
                if (best_tile != pos.coord) {
                    pos.coord = best_tile;
                    ai_comp.target_interest_pos = best_tile;
                    out_logs.push_back("【士气恐慌】[" + actor.name + "] 陷入惊恐，弃战仓皇逃至 (" +
                                       std::to_string(pos.coord.x) + "," + std::to_string(pos.coord.y) + ")！");
                    TacticalCombatSystem::check_overwatch_triggers(ai_ent, reg, map, state, out_logs);
                } else {
                    out_logs.push_back("【士气恐慌】[" + actor.name + "] 陷入惊恐，蜷缩原地放弃攻击！");
                }
                energy.consume(1000);
                return;
            }

            // 0. 若是贾格特暴君 Boss，执行专属三阶段状态机与首领技能
            if (reg.has<JaghutTyrantComponent>(ai_ent)) {
                execute_boss_raest_turn(ai_ent, player_ent, reg, map, state, out_logs);
                energy.consume(1000);
                return;
            }

            // 1. 多阵营目标检索（支持达鲁基斯坦阵营遭遇战 AI 互殴）与玩家感知检定
            Entity target_ent = NULL_ENTITY;
            int32_t target_dist = 999999;

            bool skirmish_active_here = false;
            for (const auto& sk : state.skirmishes.skirmishes) {
                if (sk.started && !sk.resolved && sk.sector == pos.sector) {
                    skirmish_active_here = true;
                    break;
                }
            }
            bool hostile_to_player_pre = FactionSystem::are_factions_hostile(actor.faction, player_actor.faction);

            // 在遭遇战进行中（或对玩家非敌对阵营）检索同区块敌对阵营 AI 实体展开混战
            if (skirmish_active_here || !hostile_to_player_pre) {
                for (Entity other_ent : ai_entities) {
                    if (other_ent == ai_ent) continue;
                    if (!reg.has<ActorComponent>(other_ent) || !reg.has<PositionComponent>(other_ent)) continue;
                    const auto& other_actor = reg.get<ActorComponent>(other_ent);
                    if (!other_actor.is_alive) continue;
                    if (!FactionSystem::are_factions_hostile(actor.faction, other_actor.faction)) continue;
                    const auto& other_pos = reg.get<PositionComponent>(other_ent);
                    if (other_pos.sector != pos.sector) continue;
                    int32_t d = pos.coord.manhattan_dist(other_pos.coord);
                    if (d <= ai_comp.sight_range + 4 && d < target_dist) {
                        target_dist = d;
                        target_ent = other_ent;
                    }
                }
            }

            bool hostile_to_player = FactionSystem::are_factions_hostile(actor.faction, player_actor.faction);
            // 敌对判定统一走 FactionSystem::are_factions_hostile 单一真相来源
            bool can_target_player = hostile_to_player;
            int32_t dist_to_player = pos.coord.manhattan_dist(player_pos.coord);
            bool can_see_player = false;
            if (can_target_player && dist_to_player <= ai_comp.sight_range) {
                if (pos.elevation == player_pos.elevation || pos.elevation == ElevationLevel::Rooftop) {
                    float stealth_bonus = reg.has<InventoryComponent>(player_ent)
                        ? static_cast<float>(reg.get<InventoryComponent>(player_ent).get_total_stealth_bonus())
                        : 0.0f;
                    if (!player_stealthed || (player_stealth_val + stealth_bonus) < 50.0f) {
                        // 沿途累积瓦斯/蓝火遮蔽度超过阈值时，敌人无法穿透浓雾锁定玩家
                        LosResult sight_los = TacticalCombatSystem::check_line_of_sight(
                            pos.coord, pos.elevation, player_pos.coord, player_pos.elevation, map, &state, pos.sector
                        );
                        if (!sight_los.obscured_by_gas) {
                            can_see_player = true;
                        }
                    }
                }
            }

            if (can_see_player && dist_to_player <= target_dist) {
                target_ent = player_ent;
                target_dist = dist_to_player;
            }

            if (target_ent != NULL_ENTITY) {
                ai_comp.state = AIBehaviorState::Combat;
                ai_comp.target_interest_pos = reg.get<PositionComponent>(target_ent).coord;
                ai_comp.alert_meter = 100.0f;
            } else if (can_target_player && dist_to_player <= ai_comp.hearing_range && ai_comp.state == AIBehaviorState::Patrol) {
                ai_comp.state = AIBehaviorState::Suspicious;
                ai_comp.target_interest_pos = player_pos.coord;
            }

            // 2. 战斗态：优先尝试各阵营专属战术技能，再执行常规攻击或 3D A* 逼近
            if (ai_comp.state == AIBehaviorState::Combat) {
                Entity active_target = (target_ent != NULL_ENTITY) ? target_ent : (can_target_player ? player_ent : NULL_ENTITY);
                if (active_target == NULL_ENTITY || !reg.has<ActorComponent>(active_target) || !reg.get<ActorComponent>(active_target).is_alive) {
                    energy.consume(1000);
                    return;
                }
                const auto& active_target_pos = reg.get<PositionComponent>(active_target);
                int32_t active_dist = pos.coord.manhattan_dist(active_target_pos.coord);

                if (try_faction_special_skill(ai_ent, active_target, active_dist, reg, map, state, out_logs)) {
                    energy.consume(1000);
                    return;
                }

                if (active_dist <= ai_comp.attack_range) {
                    execute_ai_attack(ai_ent, active_target, player_ent, reg, map, state, out_logs);
                    energy.consume(1000);
                    return;
                }

                PathNode start{pos.coord, pos.elevation};
                PathNode goal{active_target_pos.coord, active_target_pos.elevation};
                auto path = PathfindingSystem::find_path(start, goal, map, pos.can_climb_roofs);

                if (path.size() >= 2) {
                    pos.coord = path[1].pos;
                    pos.elevation = path[1].elev;
                    energy.consume(250);
                    out_logs.push_back("[" + actor.name + "] 施展暗影步沿巷道绕行逼近 ("
                                       + std::to_string(pos.coord.x) + "," + std::to_string(pos.coord.y) + ")");
                    TacticalCombatSystem::check_overwatch_triggers(ai_ent, reg, map, state, out_logs);
                    energy.consume(750);
                } else {
                    energy.consume(1000);
                }

            } else if (ai_comp.state == AIBehaviorState::Suspicious) {
                if (pos.coord == ai_comp.target_interest_pos) {
                    ai_comp.state = AIBehaviorState::Patrol;
                    ai_comp.alert_meter = 0.0f;
                } else {
                    PathNode start{pos.coord, pos.elevation};
                    PathNode goal{ai_comp.target_interest_pos, pos.elevation};
                    auto path = PathfindingSystem::find_path(start, goal, map, pos.can_climb_roofs);
                    if (path.size() >= 2) {
                        pos.coord = path[1].pos;
                        pos.elevation = path[1].elev;
                        energy.consume(250);
                        TacticalCombatSystem::check_overwatch_triggers(ai_ent, reg, map, state, out_logs);
                        energy.consume(750);
                    } else {
                        energy.consume(1000);
                    }
                }
            } else if (ai_comp.state == AIBehaviorState::Patrol) {
                if (!ai_comp.patrol_waypoints.empty()) {
                    Vec2i target_wp = ai_comp.patrol_waypoints[ai_comp.current_waypoint_idx];
                    if (pos.coord == target_wp) {
                        ai_comp.current_waypoint_idx = (ai_comp.current_waypoint_idx + 1) % ai_comp.patrol_waypoints.size();
                    } else {
                        PathNode start{pos.coord, pos.elevation};
                        PathNode goal{target_wp, pos.elevation};
                        auto path = PathfindingSystem::find_path(start, goal, map, pos.can_climb_roofs);
                        if (path.size() >= 2) {
                            pos.coord = path[1].pos;
                            pos.elevation = path[1].elev;
                            energy.consume(250);
                            TacticalCombatSystem::check_overwatch_triggers(ai_ent, reg, map, state, out_logs);
                            energy.consume(750);
                            return;
                        }
                    }
                }
                energy.consume(1000);
            }
    }

    // ========================================================================
    // Boss 雷斯特 (Raest) 三阶段状态机与首领技能
    // ========================================================================
    static void execute_boss_raest_turn(
        Entity boss_ent,
        Entity player_ent,
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        auto& boss_actor = reg.get<ActorComponent>(boss_ent);
        auto& boss_pos = reg.get<PositionComponent>(boss_ent);
        auto& tyrant = reg.get<JaghutTyrantComponent>(boss_ent);
        auto& player_pos = reg.get<PositionComponent>(player_ent);
        auto& player_actor = reg.get<ActorComponent>(player_ent);

        if (tyrant.is_sealed_in_azath) return;

        // 1. 阶段跃迁判定 (Phase1 -> Phase2 -> Phase3)
        BossPhase target_phase = BossPhase::Phase1_FrostBastion;
        float hp_ratio = static_cast<float>(boss_actor.hp) / static_cast<float>(std::max(1, boss_actor.max_hp));
        if (tyrant.frost_armor <= 0 || hp_ratio <= 0.30f) {
            target_phase = BossPhase::Phase3_DesperateUnleashing;
        } else if (tyrant.frost_armor <= 50 || hp_ratio <= 0.60f) {
            target_phase = BossPhase::Phase2_OmtoseTempest;
        }

        if (static_cast<uint8_t>(target_phase) > static_cast<uint8_t>(tyrant.phase)) {
            tyrant.phase = target_phase;
            ScreenEffects::add_trauma(state.screen_fx, 0.65f);
            state.audio.emit_sfx(SfxEvent::BossRoar);
            if (target_phase == BossPhase::Phase2_OmtoseTempest) {
                out_logs.push_back("=================================================================");
                out_logs.push_back("【BOSS 阶段二：太古暴风雪 (Omtose Tempest)】");
                out_logs.push_back("雷斯特双目燃起幽蓝极寒，Omtose Phellack 暴风雪席卷全街区！");
                out_logs.push_back("=================================================================");
            } else if (target_phase == BossPhase::Phase3_DesperateUnleashing) {
                out_logs.push_back("=================================================================");
                out_logs.push_back("【BOSS 阶段三：绝境释放 (Desperate Unleashing)】");
                out_logs.push_back("失去冰甲庇护的暴君彻底狂暴，撕裂空间帷幕并引动阿扎斯地脉！");
                out_logs.push_back("=================================================================");
                if (!tyrant.phase3_rift_opened) {
                    tyrant.phase3_rift_opened = true;
                    WarrenRiftSystem::open_rift(boss_pos.coord, boss_pos.elevation, RiftType::ChaosDistortion, state, out_logs, boss_pos.sector);
                }
            }
        }

        if (tyrant.bulwark_cooldown > 0) tyrant.bulwark_cooldown--;
        if (tyrant.omtose_blizzard_timer > 0.0f) tyrant.omtose_blizzard_timer = std::max(0.0f, tyrant.omtose_blizzard_timer - 1.0f);

        int32_t dist = boss_pos.coord.manhattan_dist(player_pos.coord);

        // 2. 按当前阶段施放首领技能（若遭奥塔拉尔禁魔则跳过沃伦首领技）
        if (TacticalCombatSystem::is_silenced(boss_ent, reg)) {
            out_logs.push_back("【奥塔拉尔禁魔】[" + boss_actor.name + "] 的太古冰霜沃伦遭反魔矿封锁，无法施放首领法术！");
        } else if (tyrant.phase == BossPhase::Phase1_FrostBastion) {
            if (tyrant.is_empowered && tyrant.bulwark_cooldown == 0 && tyrant.frost_armor < 100) {
                tyrant.frost_armor = std::min(100, tyrant.frost_armor + 15);
                tyrant.bulwark_cooldown = 3;
                state.audio.emit_sfx(SfxEvent::WarrenCast);
                out_logs.push_back(">>> [BOSS 技能·坚冰壁垒] 雷斯特抽取精魄寒流，修复 +15 点坚冰护甲！(当前: "
                                   + std::to_string(tyrant.frost_armor) + ")");
                return;
            }
            if (dist <= 4) {
                CombatSystem::apply_damage(boss_ent, player_ent, 32, DamageType::WarrenFire, reg, &state, &out_logs);
                ScreenEffects::trigger_blood_flash(state.screen_fx, 0.45f);
                state.audio.emit_sfx(SfxEvent::WarrenCast);
                out_logs.push_back(">>> [BOSS 技能·寒霜长矛] 雷斯特掷出冰晶长矛刺中 [" + player_actor.name
                                   + "]！造成 32 点极寒穿刺伤害！(HP: " + std::to_string(player_actor.hp) + ")");
                return;
            }
        } else if (tyrant.phase == BossPhase::Phase2_OmtoseTempest) {
            if (tyrant.omtose_blizzard_timer <= 0.0f && dist <= tyrant.aura_radius) {
                tyrant.omtose_blizzard_timer = 2.0f;
                ScreenEffects::add_trauma(state.screen_fx, 0.5f);
                ScreenEffects::trigger_blood_flash(state.screen_fx, 0.55f);
                state.audio.emit_sfx(SfxEvent::BossRoar);
                out_logs.push_back(">>> [BOSS 技能·太古暴风雪] Omtose Phellack 极寒冲击席卷半径 "
                                   + std::to_string(tyrant.aura_radius) + " 格！");
                for (auto [ent, pos, act] : reg.view<PositionComponent, ActorComponent>()) {
                    if (!act.is_alive || ent == boss_ent || pos.sector != boss_pos.sector) continue;
                    if (pos.coord.manhattan_dist(boss_pos.coord) <= tyrant.aura_radius) {
                        CombatSystem::apply_damage(boss_ent, ent, 28, DamageType::WarrenFire, reg, &state, &out_logs);
                        if (reg.has<TurnEnergyComponent>(ent)) {
                            reg.get<TurnEnergyComponent>(ent).energy -= 250;
                        }
                        out_logs.push_back("    * [" + act.name + "] 遭极寒冻结：-28 HP，行动能量 -250！");
                    }
                }
                return;
            }
        } else {
            // Phase 3: 暴君灵魂震慑
            if (dist <= 4) {
                CombatSystem::apply_damage(boss_ent, player_ent, 48, DamageType::ChaosDisruption, reg, &state, &out_logs);
                state.warren.azath_house_alertness = std::min(100.0f, state.warren.azath_house_alertness + 12.0f);
                ScreenEffects::add_trauma(state.screen_fx, 0.6f);
                ScreenEffects::trigger_blood_flash(state.screen_fx, 0.7f);
                state.audio.emit_sfx(SfxEvent::BossRoar);
                out_logs.push_back(">>> [BOSS 技能·暴君灵魂震慑] 雷斯特引爆太古精神冲击！[" + player_actor.name
                                   + "] 承受 48 点混沌真伤，阿扎斯警觉度飙升 +12%！");
                return;
            }
        }

        // 3. 距离过远则向玩家推进
        PathNode start{boss_pos.coord, boss_pos.elevation};
        PathNode goal{player_pos.coord, player_pos.elevation};
        auto path = PathfindingSystem::find_path(start, goal, map, false);
        if (path.size() >= 2) {
            boss_pos.coord = path[1].pos;
            out_logs.push_back("[" + boss_actor.name + "] 踏碎青石板大步逼近 ("
                               + std::to_string(boss_pos.coord.x) + "," + std::to_string(boss_pos.coord.y) + ")");
            TacticalCombatSystem::check_overwatch_triggers(boss_ent, reg, map, state, out_logs);
        }
    }

    // ========================================================================
    // 普通/精英敌人差异化战术技能
    // ========================================================================
    static bool try_faction_special_skill(
        Entity ai_ent,
        Entity player_ent,
        int32_t dist_to_player,
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        auto& ai_comp = reg.get<AIComponent>(ai_ent);
        auto& actor = reg.get<ActorComponent>(ai_ent);
        auto& pos = reg.get<PositionComponent>(ai_ent);
        auto& player_pos = reg.get<PositionComponent>(player_ent);
        auto& player_actor = reg.get<ActorComponent>(player_ent);

        if (ai_comp.skill_cooldown > 0) return false;
        if (TacticalCombatSystem::is_silenced(ai_ent, reg) && !reg.has<OtataralComponent>(ai_ent)) {
            out_logs.push_back("【奥塔拉尔禁魔】[" + actor.name + "] 的沃伦脉络遭反魔压制，无法施放阵营特技！");
            return false;
        }

        // 0. 帝国副官洛恩 (持有奥塔拉尔铁剑)：近距离 (<=2 格) 触发【奥塔拉尔断魔斩】
        if (actor.faction == Faction::ImperialClaw && reg.has<OtataralComponent>(ai_ent) && dist_to_player <= 2) {
            CombatSystem::apply_damage(ai_ent, player_ent, 34, DamageType::PhysicalSlash, reg, &state, &out_logs);
            state.rifts.local_planar_stress = std::max(0.0f, state.rifts.local_planar_stress - 12.0f);
            if (reg.has<TurnEnergyComponent>(player_ent)) {
                reg.get<TurnEnergyComponent>(player_ent).energy -= 200;
            }
            ai_comp.skill_cooldown = 3;
            ScreenEffects::add_trauma(state.screen_fx, 0.45f);
            ScreenEffects::trigger_blood_flash(state.screen_fx, 0.5f);
            state.audio.emit_sfx(SfxEvent::SwordSlash);
            out_logs.push_back(">>> [精英技能·奥塔拉尔断魔斩] [" + actor.name + "] 挥落赭红反魔铁剑重斩 ["
                               + player_actor.name + "]！造成 34 伤害、压制沃伦应力并震荡 -200 行动能量！");
            return true;
        }

        // 1. 帝国爪牙：血量低于 50% 触发【暗影烟雾闪避】
        if (actor.faction == Faction::ImperialClaw && actor.hp * 2 < actor.max_hp) {
            actor.hp = std::min(actor.max_hp, actor.hp + 15);
            ai_comp.skill_cooldown = 3;
            if (reg.has<StealthComponent>(ai_ent)) {
                auto& ai_st = reg.get<StealthComponent>(ai_ent);
                ai_st.in_stealth = true;
                ai_st.stealth_turns = 3;
            }
            state.audio.emit_sfx(SfxEvent::WarrenCast);
            out_logs.push_back(">>> [AI 技能·暗影烟雾闪避] [" + actor.name + "] 掷出暗影烟雾弹，隐入阴影并包扎恢复 +15 HP！");
            return true;
        }

        // 2. 泰兰·伊玛斯：中距离 (2~4 格) 触发【提兰化尘步】闪现贴脸斩击
        if (actor.faction == Faction::TlanImass && dist_to_player >= 2 && dist_to_player <= 4) {
            const Vec2i dirs[] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            for (const auto& d : dirs) {
                Vec2i cand = player_pos.coord + d;
                if (map.in_bounds(cand) && !map.get_cell(cand, player_pos.elevation).blocks_movement) {
                    pos.coord = cand;
                    pos.elevation = player_pos.elevation;
                    break;
                }
            }
            CombatSystem::apply_damage(ai_ent, player_ent, 36, DamageType::PhysicalSlash, reg, &state, &out_logs);
            ai_comp.skill_cooldown = 3;
            ScreenEffects::add_trauma(state.screen_fx, 0.35f);
            state.audio.emit_sfx(SfxEvent::SwordSlash);
            out_logs.push_back(">>> [AI 技能·提兰化尘步] [" + actor.name + "] 化作旋风骨尘瞬移贴脸，燧石巨剑重劈 ["
                               + player_actor.name + "]！(-36 HP)");
            return true;
        }

        // 3. 混沌裂隙恶魔：近距离 (<=2 格) 触发【虚空脉冲】拉高空间应力
        if (actor.faction == Faction::ChaosVoidDemons && dist_to_player <= 2) {
            CombatSystem::apply_damage(ai_ent, player_ent, 24, DamageType::ChaosDisruption, reg, &state, &out_logs);
            state.rifts.local_planar_stress += 18.0f;
            ai_comp.skill_cooldown = 3;
            ScreenEffects::trigger_distortion_wave(state.screen_fx, 0.5f);
            state.audio.emit_sfx(SfxEvent::WarrenCast);
            out_logs.push_back(">>> [AI 技能·虚空脉冲] [" + actor.name + "] 释放紫黑空间震荡！["
                               + player_actor.name + "] 承受 24 点混沌伤害，局部空间应力 +18！");
            return true;
        }

        return false;
    }

    static void execute_ai_attack(
        Entity attacker,
        Entity target,
        Entity player_ent,
        Registry& reg,
        const DarujhistanMap& map,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        auto& atk_actor = reg.get<ActorComponent>(attacker);
        auto& atk_comp = reg.get<AIComponent>(attacker);
        auto& vic_actor = reg.get<ActorComponent>(target);

        TacticalModifiers mod = TacticalCombatSystem::evaluate_tactical_modifiers(attacker, target, reg, map, false, &state);
        int32_t dmg = std::max(1, static_cast<int32_t>(std::round(static_cast<float>(atk_comp.attack_power) * mod.damage_multiplier)));

        // 奥塔拉尔仅压制沃伦魔法，不对普通物理斩击/穿刺提供常驻减伤

        // 装备护甲减伤
        if (reg.has<InventoryComponent>(target)) {
            int32_t armor = reg.get<InventoryComponent>(target).get_total_armor_bonus();
            if (armor > 0) {
                dmg = std::max(4, dmg - armor / 2);
            }
        }

        DamageOutcome outcome = CombatSystem::apply_damage(
            DamageSpec{
                .attacker = attacker,
                .target = target,
                .base_damage = dmg,
                .multiplier = 1.0f,
                .dmg_type = DamageType::PhysicalPierce,
                .apply_armor_reduction = false,
                .allow_oponn_crit = true,
                .emit_vfx = true
            },
            reg, &state, &out_logs
        );
        dmg = outcome.final_damage;
        if (target == player_ent) {
            ScreenEffects::trigger_blood_flash(state.screen_fx, 0.35f);
        }
        state.audio.emit_sfx(SfxEvent::SwordSlash);
        out_logs.push_back(">>> [" + atk_actor.name + "] 交锋重创 ["
                           + vic_actor.name + "]！造成 " + std::to_string(dmg) + " 点伤害！" +
                           (mod.tag_summary.empty() ? "" : (" " + mod.tag_summary)));

        // 阵营遭遇战或敌方倒下时掉落战场战利品
        if (target != player_ent && !vic_actor.is_alive) {
            LootSystem::roll_enemy_loot(target, reg, state, out_logs);
        }
    }
};

} // namespace Malazan
