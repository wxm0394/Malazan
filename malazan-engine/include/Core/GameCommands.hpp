#pragma once
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Core/SaveLoadSystem.hpp"
#include "Components/Components.hpp"
#include "Components/InventoryComponent.hpp"
#include "World/DarujhistanMap.hpp"
#include "World/WorldSector.hpp"
#include "World/HazardSystem.hpp"
#include "Systems/WarrenSystem.hpp"
#include "Systems/BlueFireGasSystem.hpp"
#include "Systems/RooftopTacticsSystem.hpp"
#include "Systems/DeckOfDragonsSystem.hpp"
#include "Systems/AISystem.hpp"
#include "Systems/SquadTacticsSystem.hpp"
#include "Systems/TacticalCombatSystem.hpp"
#include "Systems/SkirmishSystem.hpp"
#include "Systems/LootSystem.hpp"
#include "Systems/FactionSystem.hpp"
#include "Systems/WarrenRiftSystem.hpp"
#include "Systems/InteractionSystem.hpp"
#include "Story/StorylineSystem.hpp"
#include "Story/SideQuestSystem.hpp"
#include "Story/NarrativeSystem.hpp"
#include "Story/DialogueSystem.hpp"
#include "Systems/MoranthCraftingSystem.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace Malazan {

// 无 SDL 依赖的游戏核心动作枚举，供 GUI 输入映射与无头端到端测试共同驱动
enum class GameAction : uint8_t {
    None = 0,
    MoveNorth,
    MoveSouth,
    MoveWest,
    MoveEast,
    Wait,
    CastWarren,         // [1] 沃伦施法
    ThrowMoranth,       // [2] 莫兰斯炸药
    PlungingAmbush,     // [3] 屋顶俯冲刺杀（卡拉姆专属）
    DrawTarot,          // [4] 抽龙之塔罗牌
    AzathSeal,          // [5] 触发阿扎斯封印
    DrinkPotion,        // [6] 饮用德努尔愈合合剂（卡拉姆专属）
    ThrowCusser,        // [7] 投掷莫兰斯·卡瑟巨弹
    DragnipurExecution, // [8] 德拉格尼普尔黑剑斩杀
    CycleSquad,         // [Y] 切换小队主控
    SquadCombo,         // [K] 焚桥者小队合击
    Overwatch,          // [H] 进入警戒伏击
    CycleFormation,     // [T] 切换三人阵型
    HighGroundSnipe,    // [L] 高空狙击
    PickupLoot,         // [U] 拾取战利品与自动换装
    TriggerSkirmish,    // [B] 触发/查看阵营遭遇战
    PortalTravel,       // [P] 跨区块传送门
    ClimbGrate,         // [G] 攀爬下水道铁梯
    DeployMine,         // [M] 布设莫兰斯定向雷
    CoveringFire,       // [R] 快本火力掩护 / 幻象脱离
    QuickSave,          // [F5] 快速存档
    QuickLoad,          // [F9] 快速读档
    ReloadAutosave,     // 阵亡后读取自动存档重开
    ToggleElevation     // [TAB] 切换视口高度层
};

// 打包执行一条游戏动作所需的全部核心上下文，替代 8 参数散装传递
struct GameContext {
    Registry& reg;
    WorldManager* world{nullptr};
    DarujhistanMap* fallback_map{nullptr};
    WorldState& state;
    Entity& kalam;
    Entity& quick_ben;
    Entity& claw;
    Entity selected_target{NULL_ENTITY};
    ElevationLevel view_elevation{ElevationLevel::Rooftop};
    bool show_game_over_modal{false};
    bool show_epilogue_modal{false};
    std::vector<std::string> logs;

    [[nodiscard]] DarujhistanMap& active_map() {
        return world ? world->active_map() : *fallback_map;
    }

    [[nodiscard]] SectorId active_sector() const {
        if (world) return world->active_sector_id();
        if (kalam != NULL_ENTITY && reg.has<PositionComponent>(kalam)) {
            return reg.get<PositionComponent>(kalam).sector;
        }
        return SectorId::PhoenixInnQuarter;
    }

    [[nodiscard]] Entity controlled() const {
        Entity active = SquadTacticsSystem::get_active_member(state, reg);
        if (active != NULL_ENTITY && reg.has<ActorComponent>(active) &&
            reg.get<ActorComponent>(active).is_alive && reg.has<PositionComponent>(active)) {
            return active;
        }
        return kalam;
    }

    void add_log(const std::string& msg) {
        logs.push_back(msg);
    }
};

class GameCommands {
public:
    // OpenXcom 思路按比例行动力消耗表（以 1000 能量 = 1 次完整行动为基准）
    static constexpr int32_t action_cost(GameAction action) {
        switch (action) {
            case GameAction::MoveNorth:
            case GameAction::MoveSouth:
            case GameAction::MoveWest:
            case GameAction::MoveEast:
                return 250;
            case GameAction::PickupLoot:
            case GameAction::ClimbGrate:
            case GameAction::CycleSquad:
            case GameAction::CycleFormation:
            case GameAction::Overwatch:
                return 300;
            case GameAction::ToggleElevation:
            case GameAction::QuickSave:
            case GameAction::QuickLoad:
            case GameAction::ReloadAutosave:
            case GameAction::None:
                return 0;
            case GameAction::ThrowCusser:
                return 700;
            case GameAction::Wait:
            case GameAction::PlungingAmbush:
            case GameAction::SquadCombo:
            case GameAction::TriggerSkirmish:
            case GameAction::PortalTravel:
            case GameAction::AzathSeal:
            case GameAction::DragnipurExecution:
                return 1000;
            default:
                return 600;
        }
    }

    // 按动作代价扣除能量：若主控仍 can_act() (energy >= 1000) 则保留主动权（但即时刷新主线/支线与阵亡状态），否则推进世界回合
    static bool consume_action_energy_and_maybe_advance(GameContext& ctx, int32_t cost, bool force_yield = false) {
        if (cost <= 0 && !force_yield) return false;
        Entity ctrl = ctx.controlled();
        if (ctrl != NULL_ENTITY && ctx.reg.has<TurnEnergyComponent>(ctrl)) {
            auto& en = ctx.reg.get<TurnEnergyComponent>(ctrl);
            if (force_yield && en.energy >= 1000) {
                en.consume(std::max(cost, en.energy - 999));
            } else {
                en.consume(cost);
            }
            if (!force_yield && en.can_act()) {
                DarujhistanMap& active_m = ctx.active_map();
                std::vector<std::string> story_logs;
                StorylineSystem::check_progression(ctx.reg, active_m, ctx.state, story_logs);
                for (const auto& l : story_logs) ctx.add_log(l);
                std::vector<std::string> quest_logs;
                SideQuestSystem::update_quests(ctx.reg, ctx.state, ctrl, quest_logs);
                for (const auto& ql : quest_logs) ctx.add_log(ql);
                if (ctx.kalam != NULL_ENTITY && ctx.reg.has<ActorComponent>(ctx.kalam) &&
                    !ctx.reg.get<ActorComponent>(ctx.kalam).is_alive && !ctx.show_game_over_modal) {
                    ctx.show_game_over_modal = true;
                    ctx.state.audio.emit_sfx(SfxEvent::BossRoar);
                    ctx.add_log("【任务失败】卡拉姆已阵亡！请按 [F9] 读档或 [R] 读取自动存档重开。");
                }
                return false;
            }
        }
        advance_turn(ctx);
        return true;
    }

    // 执行对话分支选择（统一通过 GameCommands 保持参数顺序与回合推进一致，便于无头测试覆盖）
    static bool choose_dialogue(Entity npc, int choice_idx, GameContext& ctx) {
        if (ctx.show_game_over_modal || npc == NULL_ENTITY) return false;
        Entity ctrl = ctx.controlled();
        std::vector<std::string> d_logs;
        DialogueSystem::apply_dialogue_choice(npc, ctrl, choice_idx, ctx.reg, ctx.state, d_logs);
        for (const auto& l : d_logs) ctx.add_log(l);
        consume_action_energy_and_maybe_advance(ctx, 300);
        return true;
    }

    // 按配方列表索引执行莫兰斯炼金合成（直接取 get_all_recipes()[idx].type，保证按键与菜单顺序严格一致）
    // 按 spells.json 顺序施放指定编号法术（[1]..[4] 统一走此入口，支持敌/友/自身目标与伤害类型）
    static bool cast_spell_index(size_t spell_idx, GameContext& ctx) {
        if (ctx.show_game_over_modal) return false;
        const auto& spells = WarrenSystem::ordered_spells();
        if (spell_idx >= spells.size()) return false;
        const SpellDefinition& def = spells[spell_idx];

        DarujhistanMap& map = ctx.active_map();
        SectorId cur_sec = ctx.world ? ctx.world->active_sector_id() : SectorId::PhoenixInnQuarter;
        Entity caster = ctx.quick_ben;
        Entity target_ent = NULL_ENTITY;
        Vec2i target_coord = {10, 6};
        ElevationLevel target_elev = ElevationLevel::Street;
        SectorId target_sec = cur_sec;

        if (def.target == SpellTargetType::Self) {
            target_ent = caster;
            if (caster != NULL_ENTITY && ctx.reg.has<PositionComponent>(caster)) {
                auto cp = ctx.reg.get<PositionComponent>(caster);
                target_coord = cp.coord;
                target_elev = cp.elevation;
                target_sec = cp.sector;
            }
        } else if (def.target == SpellTargetType::Ally) {
            Entity ctrl = ctx.controlled();
            if (ctx.selected_target != NULL_ENTITY && ctx.reg.has<ActorComponent>(ctx.selected_target) &&
                ctx.reg.get<ActorComponent>(ctx.selected_target).faction == Faction::Bridgeburners &&
                ctx.reg.get<ActorComponent>(ctx.selected_target).is_alive) {
                target_ent = ctx.selected_target;
            } else if (ctrl != NULL_ENTITY && ctx.reg.has<ActorComponent>(ctrl) &&
                       ctx.reg.get<ActorComponent>(ctrl).hp < ctx.reg.get<ActorComponent>(ctrl).max_hp) {
                target_ent = ctrl;
            }
            if (target_ent != NULL_ENTITY && ctx.reg.has<PositionComponent>(target_ent)) {
                auto tp = ctx.reg.get<PositionComponent>(target_ent);
                target_coord = tp.coord;
                target_elev = tp.elevation;
                target_sec = tp.sector;
            }
        } else {
            target_ent = find_hostile_target(ctx, cur_sec);
            if (target_ent == NULL_ENTITY) {
                ctx.add_log("[无有效目标] 当前区块没有可锁定的敌对目标，已取消施放【" + def.name + "】（不消耗压力与冷却）。");
                return false;
            }
            if (ctx.reg.has<PositionComponent>(target_ent)) {
                auto tp = ctx.reg.get<PositionComponent>(target_ent);
                target_coord = tp.coord;
                target_elev = tp.elevation;
                target_sec = tp.sector;
            }
        }

        std::vector<std::string> cast_logs;
        bool cast_ok = WarrenSystem::cast_spell_by_id(
            caster, ctx.reg, ctx.state, def.id, target_coord, &cast_logs, true, target_ent
        );
        for (const auto& l : cast_logs) ctx.add_log(l);
        if (cast_ok) {
            ctx.state.audio.emit_sfx(SfxEvent::WarrenCast);
            if (def.damage > 0 && def.damage_type == DamageType::WarrenFire) {
                std::vector<std::string> haz_logs;
                HazardSystem::check_and_detonate_gas(target_coord, target_elev, ctx.reg, map, ctx.state, haz_logs, target_sec);
                for (const auto& hl : haz_logs) ctx.add_log(hl);
            }
            consume_action_energy_and_maybe_advance(ctx, 600);
        }
        return cast_ok;
    }

    static bool craft_recipe_index(size_t recipe_idx, GameContext& ctx) {
        if (ctx.show_game_over_modal) return false;
        const auto recipes = MoranthCraftingSystem::get_all_recipes();
        if (recipe_idx >= recipes.size()) return false;
        std::vector<std::string> c_logs;
        bool ok = MoranthCraftingSystem::craft(ctx.kalam, recipes[recipe_idx].type, ctx.reg, c_logs);
        for (const auto& l : c_logs) ctx.add_log(l);
        return ok;
    }

    static bool execute(GameAction action, GameContext& ctx) {
        if (action == GameAction::None) return false;

        // 阵亡锁定：仅允许 QuickLoad 或 ReloadAutosave
        if (ctx.show_game_over_modal) {
            if (action == GameAction::QuickLoad || action == GameAction::ReloadAutosave) {
                std::string target_save = (action == GameAction::QuickLoad)
                    ? "assets/saves/quick_save.json"
                    : "assets/saves/autosave.json";
                std::vector<std::string> l_logs;
                bool loaded = SaveLoadSystem::load_game(
                    target_save, ctx.reg, ctx.active_map(), ctx.state, ctx.kalam, l_logs, ctx.world);
                if (!loaded && action == GameAction::QuickLoad) {
                    loaded = SaveLoadSystem::load_game(
                        "assets/saves/autosave.json", ctx.reg, ctx.active_map(), ctx.state, ctx.kalam, l_logs, ctx.world);
                }
                if (loaded) {
                    SaveLoadSystem::resolve_key_entities(ctx.reg, ctx.quick_ben, ctx.claw);
                    if (ctx.kalam != NULL_ENTITY && ctx.reg.has<ActorComponent>(ctx.kalam) &&
                        ctx.reg.get<ActorComponent>(ctx.kalam).is_alive) {
                        ctx.show_game_over_modal = false;
                    }
                    Entity ctrl = ctx.controlled();
                    if (ctrl != NULL_ENTITY && ctx.reg.has<PositionComponent>(ctrl)) {
                        ctx.view_elevation = ctx.reg.get<PositionComponent>(ctrl).elevation;
                    }
                }
                for (const auto& l : l_logs) ctx.add_log(l);
                return loaded;
            }
            ctx.add_log("[阵亡锁定] 玩家已阵亡，请按 [F9] 读档或 [R] 读取自动存档重开。");
            return false;
        }

        bool action_took_turn = false;
        DarujhistanMap& map = ctx.active_map();
        Entity ctrl = ctx.controlled();
        SectorId cur_sec = ctx.active_sector();

        switch (action) {
            case GameAction::MoveNorth:
                action_took_turn = try_move_actor(ctx, ctrl, map, {0, -1});
                break;
            case GameAction::MoveSouth:
                action_took_turn = try_move_actor(ctx, ctrl, map, {0, 1});
                break;
            case GameAction::MoveWest:
                action_took_turn = try_move_actor(ctx, ctrl, map, {-1, 0});
                break;
            case GameAction::MoveEast:
                action_took_turn = try_move_actor(ctx, ctrl, map, {1, 0});
                break;
            case GameAction::Wait:
                ctx.add_log("时间片推移... (当前 Tick: " + std::to_string(ctx.state.turn.global_tick_count + 1) + ")");
                action_took_turn = true;
                break;

            case GameAction::ToggleElevation:
                if (ctx.view_elevation == ElevationLevel::Street) {
                    ctx.view_elevation = ElevationLevel::Rooftop;
                    ctx.add_log("[视口] 切换至【屋顶层 (Rooftop)】- 飞贼与刺客高空通道");
                } else if (ctx.view_elevation == ElevationLevel::Rooftop) {
                    ctx.view_elevation = ElevationLevel::Underground;
                    ctx.add_log("[视口] 切换至【地下层 (Underground)】- 远古墓穴与高压瓦斯管网");
                } else {
                    ctx.view_elevation = ElevationLevel::Street;
                    ctx.add_log("[视口] 切换至【街面层 (Street)】- 鹅卵石路与巡逻");
                }
                break;

            case GameAction::QuickSave: {
                if (ctx.kalam != NULL_ENTITY && ctx.reg.has<ActorComponent>(ctx.kalam) &&
                    !ctx.reg.get<ActorComponent>(ctx.kalam).is_alive) {
                    ctx.add_log("[存档禁止] 玩家已阵亡，禁止覆盖快速存档！");
                    break;
                }
                std::vector<std::string> s_logs;
                SaveLoadSystem::save_game("assets/saves/quick_save.json", ctx.reg, map, ctx.state, ctx.kalam, s_logs, ctx.world);
                for (const auto& l : s_logs) ctx.add_log(l);
                break;
            }

            case GameAction::QuickLoad:
            case GameAction::ReloadAutosave: {
                std::string path = (action == GameAction::QuickLoad)
                    ? "assets/saves/quick_save.json"
                    : "assets/saves/autosave.json";
                std::vector<std::string> l_logs;
                if (SaveLoadSystem::load_game(path, ctx.reg, map, ctx.state, ctx.kalam, l_logs, ctx.world)) {
                    SaveLoadSystem::resolve_key_entities(ctx.reg, ctx.quick_ben, ctx.claw);
                    Entity c_after = ctx.controlled();
                    if (c_after != NULL_ENTITY && ctx.reg.has<PositionComponent>(c_after)) {
                        ctx.view_elevation = ctx.reg.get<PositionComponent>(c_after).elevation;
                    }
                }
                for (const auto& l : l_logs) ctx.add_log(l);
                break;
            }

            case GameAction::PortalTravel: {
                if (!ctx.world) {
                    ctx.add_log("[区块传送] 当前运行于单区块模式。");
                    break;
                }
                std::vector<std::string> p_logs;
                std::vector<Entity> companions;
                for (Entity mem : {ctx.kalam, ctx.quick_ben, ctx.state.squad.fiddler_entity}) {
                    if (mem != NULL_ENTITY && mem != ctrl) companions.push_back(mem);
                }
                if (ctx.world->try_transition(ctrl, ctx.reg, p_logs, companions, &ctx.state.screen_fx)) {
                    ctx.view_elevation = ctx.reg.get<PositionComponent>(ctrl).elevation;
                    SideQuestSystem::on_sector_entered(ctx.world->active_sector_id(), ctx.reg, ctx.state, ctrl, p_logs);
                    std::vector<std::string> auto_logs;
                    SaveLoadSystem::save_game("assets/saves/autosave.json", ctx.reg, ctx.world->active_map(), ctx.state, ctx.kalam, auto_logs, ctx.world);
                    action_took_turn = true;
                }
                for (const auto& l : p_logs) ctx.add_log(l);
                break;
            }

            case GameAction::ClimbGrate: {
                if (!ctx.reg.has<PositionComponent>(ctrl)) break;
                auto& p_pos = ctx.reg.get<PositionComponent>(ctrl);
                if (p_pos.elevation == ElevationLevel::Street) {
                    if (map.get_cell(p_pos.coord, ElevationLevel::Street).terrain == TileTerrain::SewerGrateStairs) {
                        p_pos.elevation = ElevationLevel::Underground;
                        ctx.view_elevation = ElevationLevel::Underground;
                        ctx.add_log(">>> 掀开铁栅栏，顺着生锈铁梯滑入【地下深处阴暗墓穴】！");
                        action_took_turn = true;
                    } else {
                        ctx.add_log("当前街面位置没有通往地下的下水道铁格栅 (Sewer Grate)。");
                    }
                } else if (p_pos.elevation == ElevationLevel::Underground) {
                    if (map.get_cell(p_pos.coord, ElevationLevel::Underground).terrain == TileTerrain::SewerGrateStairs) {
                        p_pos.elevation = ElevationLevel::Street;
                        ctx.view_elevation = ElevationLevel::Street;
                        ctx.add_log(">>> 攀爬铁梯，推开街面铁栅栏返回【达鲁基斯坦街市】！");
                        action_took_turn = true;
                    } else {
                        ctx.add_log("当前地下墓穴位置没有向上攀爬的排水铁梯。");
                    }
                } else {
                    ctx.add_log("屋顶层无法直接使用下水道铁梯。");
                }
                break;
            }

            case GameAction::DeployMine: {
                if (!ctx.reg.has<PositionComponent>(ctrl)) break;
                auto& p_pos = ctx.reg.get<PositionComponent>(ctrl);
                std::vector<std::string> m_logs;
                if (SquadTacticsSystem::deploy_mine(ctrl, p_pos.coord, p_pos.elevation, ctx.reg, ctx.state, m_logs)) {
                    ctx.state.audio.emit_sfx(SfxEvent::MineArm);
                }
                for (const auto& l : m_logs) ctx.add_log(l);
                action_took_turn = true;
                break;
            }

            case GameAction::CoveringFire: {
                if (!ctx.reg.has<ActorComponent>(ctrl)) break;
                if (ctx.state.squad.covering_fire_cooldown > 0) {
                    ctx.add_log("[战术冷却] 快本火力掩护/幻象脱离还需冷却 " +
                                std::to_string(ctx.state.squad.covering_fire_cooldown) + " 回合。");
                    break;
                }
                std::vector<std::string> sq_logs;
                auto& ctrl_act = ctx.reg.get<ActorComponent>(ctrl);
                bool triggered = false;
                if (ctrl_act.hp * 2 < ctrl_act.max_hp) {
                    triggered = SquadTacticsSystem::trigger_meanas_veil(ctx.quick_ben, ctrl, ctx.reg, ctx.state, sq_logs);
                } else {
                    Entity target_enemy = find_hostile_target(ctx, cur_sec);
                    if (target_enemy != NULL_ENTITY) {
                        auto epos = ctx.reg.get<PositionComponent>(target_enemy);
                        triggered = SquadTacticsSystem::trigger_covering_fire(ctx.quick_ben, ctrl, epos.coord, ctx.reg, ctx.state, sq_logs);
                        if (triggered) {
                            ctx.state.squad.covering_fire_cooldown = 4;
                            std::vector<std::string> haz_logs;
                            HazardSystem::check_and_detonate_gas(epos.coord, epos.elevation, ctx.reg, map, ctx.state, haz_logs, epos.sector);
                            for (const auto& hl : haz_logs) ctx.add_log(hl);
                        }
                    } else {
                        triggered = SquadTacticsSystem::trigger_meanas_veil(ctx.quick_ben, ctrl, ctx.reg, ctx.state, sq_logs);
                    }
                }
                for (const auto& l : sq_logs) ctx.add_log(l);
                if (triggered) action_took_turn = true;
                break;
            }

            case GameAction::CastWarren: {
                return cast_spell_index(0, ctx);
            }

            case GameAction::ThrowMoranth: {
                constexpr int32_t MAX_THROW_RANGE = 6;
                ElevationLevel cur_elev = ctx.reg.has<PositionComponent>(ctrl)
                    ? ctx.reg.get<PositionComponent>(ctrl).elevation : ElevationLevel::Street;
                Vec2i bomb_target = resolve_bomb_target(ctx, cur_sec, ctrl, map);
                if (ctx.reg.has<PositionComponent>(ctrl)) {
                    int32_t dist = ctx.reg.get<PositionComponent>(ctrl).coord.manhattan_dist(bomb_target);
                    if (dist > MAX_THROW_RANGE) {
                        ctx.add_log("[射程不足] 莫兰斯炼金炸药最大投掷距离为 " + std::to_string(MAX_THROW_RANGE) +
                                    " 格（当前目标距离 " + std::to_string(dist) + " 格）！");
                        break;
                    }
                }
                std::vector<std::string> b_logs;
                bool thrown = BlueFireGasSystem::throw_moranth_munition(
                    ctrl, MoranthMunitionType::Burner, bomb_target, ctx.reg, map, false, &b_logs,
                    ctx.state.deck.active_card.moranth_blast_mult, &ctx.state);
                for (const auto& l : b_logs) ctx.add_log(l);
                if (thrown) {
                    if (ctx.reg.has<StealthComponent>(ctrl) && ctx.reg.get<StealthComponent>(ctrl).in_stealth) {
                        ctx.reg.get<StealthComponent>(ctrl).in_stealth = false;
                        ctx.reg.get<StealthComponent>(ctrl).stealth_turns = 0;
                    }
                    ctx.state.audio.emit_sfx(SfxEvent::Explosion);
                    std::vector<std::string> haz_logs;
                    ElevationLevel blast_elev = (cur_elev == ElevationLevel::Underground)
                        ? ElevationLevel::Underground : ElevationLevel::Street;
                    HazardSystem::check_and_detonate_gas(bomb_target, blast_elev, ctx.reg, map, ctx.state, haz_logs, cur_sec);
                    if (blast_elev == ElevationLevel::Street) {
                        TacticalCombatSystem::breach_cover_in_radius(bomb_target, ElevationLevel::Street, 1, 70, map, ctx.state, cur_sec, haz_logs);
                    }
                    for (const auto& hl : haz_logs) ctx.add_log(hl);
                    action_took_turn = true;
                }
                break;
            }

            case GameAction::PlungingAmbush: {
                if (ctrl != ctx.kalam) {
                    ctx.add_log("[操作受限] 屋顶俯冲刺杀 [3] 为卡拉姆专属动作，请按 [Y] 切回卡拉姆。");
                    break;
                }
                Entity target = find_hostile_target(ctx, cur_sec);
                if (target != NULL_ENTITY && ctx.reg.has<ActorComponent>(target) && ctx.reg.get<ActorComponent>(target).is_alive) {
                    std::vector<std::string> amb_logs;
                    bool amb_ok = RooftopTacticsSystem::execute_plunging_ambush(
                        ctx.kalam, target, ctx.reg, map, &amb_logs, &ctx.state
                    );
                    for (const auto& l : amb_logs) ctx.add_log(l);
                    if (amb_ok) {
                        ctx.state.audio.emit_sfx(SfxEvent::SwordSlash);
                        ctx.view_elevation = ctx.reg.get<PositionComponent>(ctx.kalam).elevation;
                        action_took_turn = true;
                    }
                } else {
                    ctx.add_log("目标已阵亡，无需再次刺杀。");
                }
                break;
            }

            case GameAction::DrawTarot: {
                const auto& card = DeckOfDragonsSystem::draw_next_card(ctx.state);
                ctx.add_log(">>> 翻开龙之塔罗牌: 【" + card.title + "】(" + card.patron_name + ")");
                ctx.add_log("神谕: " + card.omen_description);
                action_took_turn = true;
                break;
            }

            case GameAction::AzathSeal: {
                std::vector<std::string> story_logs;
                StorylineSystem::trigger_azath_sealing(ctx.reg, map, ctx.state, story_logs, ctrl, ctx.world);
                for (const auto& l : story_logs) ctx.add_log(l);
                if (ctx.state.narrative.epilogue_modal_pending) {
                    ctx.show_epilogue_modal = true;
                    ctx.state.narrative.epilogue_modal_pending = false;
                }
                action_took_turn = true;
                break;
            }

            case GameAction::DrinkPotion: {
                if (ctrl != ctx.kalam) {
                    ctx.add_log("[操作受限] 饮用合剂 [6] 使用卡拉姆行囊，请按 [Y] 切回卡拉姆。");
                    break;
                }
                if (ctx.reg.has<ActorComponent>(ctx.kalam) && ctx.reg.has<InventoryComponent>(ctx.kalam)) {
                    auto& actor = ctx.reg.get<ActorComponent>(ctx.kalam);
                    auto& inv = ctx.reg.get<InventoryComponent>(ctx.kalam);
                    bool used = false;
                    for (size_t i = 0; i < inv.backpack.size(); ++i) {
                        if (inv.backpack[i].id == "denul_draught") {
                            actor.hp = std::min(actor.max_hp, actor.hp + inv.backpack[i].heal_amount);
                            inv.backpack[i].charges--;
                            if (inv.backpack[i].charges <= 0) inv.remove_item(i);
                            used = true;
                            break;
                        }
                    }
                    if (used) {
                        ctx.add_log(">>> 卡拉姆饮下【德努尔愈合合剂】! 生命恢复至 "
                                    + std::to_string(actor.hp) + "/" + std::to_string(actor.max_hp));
                        action_took_turn = true;
                    } else {
                        ctx.add_log("行囊中已无德努尔合剂。");
                    }
                }
                break;
            }

            case GameAction::ThrowCusser: {
                constexpr int32_t MAX_CUSSER_RANGE = 6;
                ElevationLevel cur_elev = ctx.reg.has<PositionComponent>(ctrl)
                    ? ctx.reg.get<PositionComponent>(ctrl).elevation : ElevationLevel::Street;
                Vec2i blast_target = {10, 6};
                Entity boss = ctx.state.storyline.boss_raest_entity;
                if (boss != NULL_ENTITY && ctx.reg.has<PositionComponent>(boss) &&
                    ctx.reg.get<PositionComponent>(boss).sector == cur_sec) {
                    blast_target = ctx.reg.get<PositionComponent>(boss).coord;
                } else {
                    blast_target = resolve_bomb_target(ctx, cur_sec, ctrl, map);
                }
                if (ctx.reg.has<PositionComponent>(ctrl)) {
                    int32_t dist = ctx.reg.get<PositionComponent>(ctrl).coord.manhattan_dist(blast_target);
                    if (dist > MAX_CUSSER_RANGE) {
                        ctx.add_log("[射程不足] 莫兰斯·卡瑟巨弹最大投掷距离为 " + std::to_string(MAX_CUSSER_RANGE) +
                                    " 格（当前目标距离 " + std::to_string(dist) + " 格）！");
                        break;
                    }
                }
                std::vector<std::string> cusser_logs;
                bool thrown = BlueFireGasSystem::throw_moranth_munition(
                    ctrl, MoranthMunitionType::Sharper, blast_target, ctx.reg, map, true, &cusser_logs,
                    ctx.state.deck.active_card.moranth_blast_mult, &ctx.state);
                for (const auto& l : cusser_logs) ctx.add_log(l);
                if (thrown) {
                    if (ctx.reg.has<StealthComponent>(ctrl) && ctx.reg.get<StealthComponent>(ctrl).in_stealth) {
                        ctx.reg.get<StealthComponent>(ctrl).in_stealth = false;
                        ctx.reg.get<StealthComponent>(ctrl).stealth_turns = 0;
                    }
                    ctx.state.audio.emit_sfx(SfxEvent::Explosion);
                    std::vector<std::string> haz_logs;
                    ElevationLevel blast_elev = (cur_elev == ElevationLevel::Underground)
                        ? ElevationLevel::Underground : ElevationLevel::Street;
                    HazardSystem::check_and_detonate_gas(blast_target, blast_elev, ctx.reg, map, ctx.state, haz_logs, cur_sec);
                    if (blast_elev == ElevationLevel::Street) {
                        TacticalCombatSystem::breach_cover_in_radius(blast_target, ElevationLevel::Street, 1, 80, map, ctx.state, cur_sec, haz_logs);
                    }
                    for (const auto& hl : haz_logs) ctx.add_log(hl);
                    action_took_turn = true;
                }
                break;
            }

            case GameAction::DragnipurExecution: {
                std::vector<std::string> drag_logs;
                if (NarrativeSystem::trigger_dragnipur_execution(ctx.reg, ctx.state, ctx.kalam, drag_logs)) {
                    ctx.show_epilogue_modal = true;
                    ctx.state.narrative.epilogue_modal_pending = false;
                }
                for (const auto& dl : drag_logs) ctx.add_log(dl);
                break;
            }

            case GameAction::CycleSquad: {
                std::vector<std::string> sq_logs;
                SquadTacticsSystem::ensure_bridgeburners_squad(ctx.reg, ctx.state, ctx.kalam, ctx.quick_ben, &sq_logs);
                SquadTacticsSystem::cycle_active_member(ctx.reg, ctx.state, sq_logs);
                Entity next_ctrl = ctx.controlled();
                if (next_ctrl != NULL_ENTITY && ctx.reg.has<PositionComponent>(next_ctrl)) {
                    ctx.view_elevation = ctx.reg.get<PositionComponent>(next_ctrl).elevation;
                }
                for (const auto& sl : sq_logs) ctx.add_log(sl);
                break;
            }

            case GameAction::SquadCombo: {
                std::vector<std::string> sq_logs;
                SquadTacticsSystem::ensure_bridgeburners_squad(ctx.reg, ctx.state, ctx.kalam, ctx.quick_ben, &sq_logs);
                Entity target = find_hostile_target(ctx, cur_sec);
                SquadComboId combo = SquadComboId::ShadowVeilAssassination;
                if (ctx.state.squad.combo_gauge >= 80) combo = SquadComboId::BridgeburnersConvergence;
                else if (ctx.state.squad.combo_gauge >= 50) combo = SquadComboId::WarrenGasDetonation;
                if (SquadTacticsSystem::execute_squad_combo(combo, target, ctx.reg, map, ctx.state, sq_logs)) {
                    action_took_turn = true;
                }
                for (const auto& sl : sq_logs) ctx.add_log(sl);
                break;
            }

            case GameAction::Overwatch: {
                std::vector<std::string> ow_logs;
                SquadTacticsSystem::ensure_bridgeburners_squad(ctx.reg, ctx.state, ctx.kalam, ctx.quick_ben, &ow_logs);
                if (TacticalCombatSystem::enter_overwatch(ctrl, ctx.state.squad.active_slot, ctx.reg, ctx.state, ow_logs)) {
                    action_took_turn = true;
                }
                for (const auto& ol : ow_logs) ctx.add_log(ol);
                break;
            }

            case GameAction::CycleFormation: {
                std::vector<std::string> fm_logs;
                SquadTacticsSystem::ensure_bridgeburners_squad(ctx.reg, ctx.state, ctx.kalam, ctx.quick_ben, &fm_logs);
                SquadTacticsSystem::cycle_formation(ctx.reg, map, ctx.state, fm_logs);
                for (const auto& fl : fm_logs) ctx.add_log(fl);
                break;
            }

            case GameAction::HighGroundSnipe: {
                std::vector<std::string> sn_logs;
                SquadTacticsSystem::ensure_bridgeburners_squad(ctx.reg, ctx.state, ctx.kalam, ctx.quick_ben, &sn_logs);
                Entity target = find_hostile_target(ctx, cur_sec);
                if (TacticalCombatSystem::execute_high_ground_snipe(ctrl, target, ctx.reg, map, ctx.state, sn_logs) > 0) {
                    if (ctx.reg.has<StealthComponent>(ctrl) && ctx.reg.get<StealthComponent>(ctrl).in_stealth) {
                        ctx.reg.get<StealthComponent>(ctrl).in_stealth = false;
                        ctx.reg.get<StealthComponent>(ctrl).stealth_turns = 0;
                    }
                    action_took_turn = true;
                }
                for (const auto& sl : sn_logs) ctx.add_log(sl);
                break;
            }

            case GameAction::PickupLoot: {
                std::vector<std::string> l_logs;
                int32_t picked = LootSystem::pickup_loot_at(ctrl, ctx.reg, ctx.state, 2, &l_logs);
                int32_t equipped = LootSystem::auto_equip_best_gear(ctrl, ctx.reg, &l_logs);
                if (picked == 0 && equipped == 0) {
                    ctx.add_log("周围 2 格内暂无可拾取战利品，亦无可替换的更优装备。");
                } else {
                    for (const auto& ll : l_logs) ctx.add_log(ll);
                }
                break;
            }

            case GameAction::TriggerSkirmish: {
                if (ctx.reg.has<PositionComponent>(ctrl)) {
                    SectorId sec = ctx.reg.get<PositionComponent>(ctrl).sector;
                    auto* sk = SkirmishSystem::find_skirmish_for_sector(ctx.state, sec);
                    if (sk && !sk->started) {
                        std::vector<std::string> sk_logs;
                        SkirmishSystem::trigger_skirmish(sk->id, ctx.reg, ctx.state, sk_logs);
                        for (const auto& sl : sk_logs) ctx.add_log(sl);
                        action_took_turn = true;
                    } else {
                        ctx.add_log("【阵营遭遇战状态】" + SkirmishSystem::get_skirmish_summary(ctx.state));
                    }
                }
                break;
            }

            default:
                break;
        }

        if (action_took_turn) {
            consume_action_energy_and_maybe_advance(ctx, action_cost(action), action == GameAction::Wait);
        }
        return action_took_turn;
    }

    static void advance_turn(GameContext& ctx) {
        DarujhistanMap& active_m = ctx.active_map();
        Entity ctrl = ctx.controlled();

        std::vector<std::string> ai_logs;
        AISystem::advance_energy_scheduled_turns(ctx.reg, active_m, ctx.state, ctrl, ai_logs, 0);
        WarrenSystem::tick_stress_decay(ctx.reg, ctx.state, 14.0f);
        TacticalCombatSystem::tick_all_status_effects(ctx.reg, active_m, ctx.state, ai_logs);
        SkirmishSystem::advance_skirmishes(ctx.reg, ctx.state, ai_logs);
        SquadTacticsSystem::sync_squad_formation(ctx.reg, active_m, ctx.state);
        SquadTacticsSystem::tick_squad_cooldowns(ctx.state);
        for (const auto& l : ai_logs) ctx.add_log(l);

        std::vector<std::string> story_logs;
        StorylineSystem::check_progression(ctx.reg, active_m, ctx.state, story_logs);
        for (const auto& l : story_logs) ctx.add_log(l);

        std::vector<std::string> quest_logs;
        SideQuestSystem::update_quests(ctx.reg, ctx.state, ctrl, quest_logs);
        for (const auto& ql : quest_logs) ctx.add_log(ql);

        std::vector<std::string> env_logs;
        HazardSystem::update_environment(ctx.reg, active_m, ctx.state, env_logs, ctx.active_sector());
        for (const auto& el : env_logs) ctx.add_log(el);

        std::vector<std::string> morale_logs;
        MoraleSystem::tick_turn_morale(ctx.reg, ctx.state, ctx.active_sector(), morale_logs);
        for (const auto& ml : morale_logs) ctx.add_log(ml);

        std::vector<std::string> rift_logs;
        WarrenRiftSystem::update_rifts(ctx.reg, active_m, ctx.state, rift_logs);
        for (const auto& rl : rift_logs) ctx.add_log(rl);

        std::vector<std::string> mine_logs;
        SquadTacticsSystem::check_mine_triggers(ctx.reg, active_m, ctx.state, mine_logs);
        for (const auto& ml : mine_logs) ctx.add_log(ml);

        std::vector<std::string> skirm_logs;
        SquadTacticsSystem::update_cross_faction_skirmishes(ctx.reg, active_m, skirm_logs);
        for (const auto& skl : skirm_logs) ctx.add_log(skl);

        // 清理过期普通敌军尸体并回收 ECS 实体槽位
        CombatSystem::cleanup_expired_corpses(
            ctx.reg, ctx.state, static_cast<int32_t>(ctx.state.turn.global_tick_count), &ctx.selected_target
        );

        // 若当前主控因屋顶坍塌坠落至街面，同步视口层级
        if (ctrl != NULL_ENTITY && ctx.reg.has<PositionComponent>(ctrl)) {
            const auto& cpos = ctx.reg.get<PositionComponent>(ctrl);
            if (ctx.view_elevation == ElevationLevel::Rooftop && cpos.elevation == ElevationLevel::Street &&
                active_m.in_bounds(cpos.coord) && active_m.get_cell(cpos.coord, ElevationLevel::Rooftop).roof_collapsed) {
                ctx.view_elevation = ElevationLevel::Street;
            }
        }

        // 玩家阵亡判定
        if (ctx.kalam != NULL_ENTITY && ctx.reg.has<ActorComponent>(ctx.kalam) &&
            !ctx.reg.get<ActorComponent>(ctx.kalam).is_alive) {
            if (!ctx.show_game_over_modal) {
                ctx.show_game_over_modal = true;
                ctx.state.audio.emit_sfx(SfxEvent::BossRoar);
                ctx.add_log("【任务失败】卡拉姆已阵亡！请按 [F9] 读档或 [R] 读取自动存档重开。");
            }
        }
    }

private:
    static bool try_move_actor(GameContext& ctx, Entity ent, DarujhistanMap& map, Vec2i delta) {
        if (ent == NULL_ENTITY || !ctx.reg.has<PositionComponent>(ent)) return false;
        auto& pos = ctx.reg.get<PositionComponent>(ent);
        Vec2i target = pos.coord + delta;
        if (!map.in_bounds(target)) return false;

        Vec2i old_coord = pos.coord;
        if (pos.elevation == ElevationLevel::Rooftop) {
            std::vector<std::string> leap_logs;
            RooftopTacticsSystem::attempt_rooftop_leap(ent, ctx.reg, map, target, &leap_logs);
            for (const auto& l : leap_logs) ctx.add_log(l);
            return pos.coord != old_coord;
        } else if (pos.elevation == ElevationLevel::Underground) {
            if (!map.get_cell(target, ElevationLevel::Underground).blocks_movement) {
                pos.coord = target;
                return true;
            }
            ctx.add_log("前方是地下墓穴古老石壁，无法通行。");
            return false;
        } else {
            if (!map.get_cell(target, ElevationLevel::Street).blocks_movement) {
                pos.coord = target;
                return true;
            }
            ctx.add_log("前方是坚实建筑外墙或阿扎斯封印石屋，无法穿透。");
            return false;
        }
    }

    static Entity find_hostile_target(const GameContext& ctx, SectorId cur_sec) {
        if (ctx.selected_target != NULL_ENTITY && ctx.reg.has<ActorComponent>(ctx.selected_target) &&
            ctx.reg.get<ActorComponent>(ctx.selected_target).is_alive &&
            ctx.reg.has<PositionComponent>(ctx.selected_target) &&
            ctx.reg.get<PositionComponent>(ctx.selected_target).sector == cur_sec) {
            return ctx.selected_target;
        }
        if (ctx.claw != NULL_ENTITY && ctx.reg.has<ActorComponent>(ctx.claw) &&
            ctx.reg.get<ActorComponent>(ctx.claw).is_alive &&
            ctx.reg.has<PositionComponent>(ctx.claw) &&
            ctx.reg.get<PositionComponent>(ctx.claw).sector == cur_sec) {
            return ctx.claw;
        }
        Faction p_fac = (ctx.kalam != NULL_ENTITY && ctx.reg.has<ActorComponent>(ctx.kalam))
            ? ctx.reg.get<ActorComponent>(ctx.kalam).faction : Faction::Bridgeburners;
        for (auto [e, pos, act] : ctx.reg.view<PositionComponent, ActorComponent>()) {
            if (act.is_alive && pos.sector == cur_sec && FactionSystem::are_factions_hostile(p_fac, act.faction)) {
                return e;
            }
        }
        return NULL_ENTITY;
    }

    static Vec2i resolve_bomb_target(const GameContext& ctx, SectorId cur_sec, Entity ctrl, const DarujhistanMap& map) {
        Entity t = find_hostile_target(ctx, cur_sec);
        if (t != NULL_ENTITY && ctx.reg.has<PositionComponent>(t)) {
            return ctx.reg.get<PositionComponent>(t).coord;
        }
        if (ctrl != NULL_ENTITY && ctx.reg.has<PositionComponent>(ctrl)) {
            Vec2i kp = ctx.reg.get<PositionComponent>(ctrl).coord;
            return {std::clamp(kp.x + 2, 1, map.width() - 2), kp.y};
        }
        return {10, 6};
    }
};

} // namespace Malazan
