#pragma once
#include <SDL3/SDL.h>
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Core/SaveLoadSystem.hpp"
#include "Core/GameCommands.hpp"
#include "Components/Components.hpp"
#include "Components/InventoryComponent.hpp"
#include "World/DarujhistanMap.hpp"
#include "World/HazardSystem.hpp"
#include "Systems/TurnSystem.hpp"
#include "Systems/WarrenSystem.hpp"
#include "Systems/RooftopTacticsSystem.hpp"
#include "Systems/BlueFireGasSystem.hpp"
#include "Systems/DeckOfDragonsSystem.hpp"
#include "Systems/AISystem.hpp"
#include "Systems/FactionSystem.hpp"
#include "Systems/LootSystem.hpp"
#include "Systems/SkirmishSystem.hpp"
#include "Systems/InteractionSystem.hpp"
#include "Systems/WarrenRiftSystem.hpp"
#include "Systems/MoranthCraftingSystem.hpp"
#include "Systems/SquadTacticsSystem.hpp"
#include "Systems/TacticalCombatSystem.hpp"
#include "Story/StorylineSystem.hpp"
#include "Story/SideQuestSystem.hpp"
#include "Story/NarrativeSystem.hpp"
#include "Story/DialogueSystem.hpp"
#include "Render/ViewportState.hpp"
#include "Render/IsoPicking.hpp"
#include "Systems/PathfindingSystem.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace Malazan {

class ViewportInputHandler {
public:
    static GameAction map_key_to_action(SDL_Keycode key) {
        switch (key) {
            case SDLK_W: case SDLK_UP:    return GameAction::MoveNorth;
            case SDLK_S: case SDLK_DOWN:  return GameAction::MoveSouth;
            case SDLK_A: case SDLK_LEFT:  return GameAction::MoveWest;
            case SDLK_D: case SDLK_RIGHT: return GameAction::MoveEast;
            case SDLK_SPACE:              return GameAction::Wait;
            case SDLK_1:                  return GameAction::CastWarren;
            case SDLK_2:                  return GameAction::ThrowMoranth;
            case SDLK_3:                  return GameAction::PlungingAmbush;
            case SDLK_4:                  return GameAction::DrawTarot;
            case SDLK_5:                  return GameAction::AzathSeal;
            case SDLK_6:                  return GameAction::DrinkPotion;
            case SDLK_7:                  return GameAction::ThrowCusser;
            case SDLK_Y:                  return GameAction::CycleSquad;
            case SDLK_K:                  return GameAction::SquadCombo;
            case SDLK_H:                  return GameAction::Overwatch;
            case SDLK_T:                  return GameAction::CycleFormation;
            case SDLK_L:                  return GameAction::HighGroundSnipe;
            case SDLK_U:                  return GameAction::PickupLoot;
            case SDLK_B:                  return GameAction::TriggerSkirmish;
            case SDLK_P:                  return GameAction::PortalTravel;
            case SDLK_G:                  return GameAction::ClimbGrate;
            case SDLK_M:                  return GameAction::DeployMine;
            case SDLK_R:                  return GameAction::CoveringFire;
            case SDLK_F5:                 return GameAction::QuickSave;
            case SDLK_F9:                 return GameAction::QuickLoad;
            case SDLK_TAB:                return GameAction::ToggleElevation;
            default:                      return GameAction::None;
        }
    }

    static void handle_key(
        SDL_Keycode key,
        ViewportState& vp,
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        Entity& kalam,
        Entity& quick_ben,
        Entity& claw
    ) {
        bool action_took_turn = false;

        // 0. 若玩家已阵亡，禁止 ESC 关闭与 F5 覆盖存档，仅允许 [F9] 读快速档或 [R] 读自动存档重开
        if (vp.show_game_over_modal) {
            if (key == SDLK_F9 || key == SDLK_R) {
                std::string target_save = (key == SDLK_F9) ? "assets/saves/quick_save.json" : "assets/saves/autosave.json";
                std::vector<std::string> l_logs;
                bool loaded = SaveLoadSystem::load_game(target_save, reg, map, state, kalam, l_logs, vp.world);
                if (!loaded && key == SDLK_F9) {
                    loaded = SaveLoadSystem::load_game("assets/saves/autosave.json", reg, map, state, kalam, l_logs, vp.world);
                }
                if (loaded) {
                    SaveLoadSystem::resolve_key_entities(reg, quick_ben, claw);
                    Entity controlled = active_controlled_actor(state, reg, kalam);
                    if (kalam != NULL_ENTITY && reg.has<ActorComponent>(kalam) && reg.get<ActorComponent>(kalam).is_alive) {
                        vp.show_game_over_modal = false;
                    }
                    if (controlled != NULL_ENTITY && reg.has<PositionComponent>(controlled)) {
                        vp.view_elevation = reg.get<PositionComponent>(controlled).elevation;
                        vp.update_fov(reg, vp.world ? vp.world->active_map() : map, controlled);
                    }
                }
                for (const auto& l : l_logs) vp.add_log(l);
            }
            return;
        }

        // 0b. 若处于终章结局弹窗或群像编年史弹窗中
        if (vp.show_epilogue_modal) {
            if (key == SDLK_ESCAPE || key == SDLK_SPACE || key == SDLK_J) {
                vp.show_epilogue_modal = false;
                if (key == SDLK_J) vp.show_chronicle_modal = true;
            }
            return;
        }
        if (vp.show_chronicle_modal) {
            if (key == SDLK_ESCAPE || key == SDLK_J) {
                vp.show_chronicle_modal = false;
            } else if (key == SDLK_1 || key == SDLK_2 || key == SDLK_3 || key == SDLK_4) {
                uint8_t idx = (key == SDLK_1) ? 0 : ((key == SDLK_2) ? 1 : ((key == SDLK_3) ? 2 : 3));
                state.narrative.active_pov = static_cast<NarrativePov>(idx);
                vp.add_log("【群像视角切换】-> " + NarrativeSystem::pov_name(state.narrative.active_pov));
            }
            return;
        }

        // 1. 对话模态按键拦截
        if (vp.active_dialogue_npc != NULL_ENTITY) {
            if (key == SDLK_ESCAPE || key == SDLK_E) {
                vp.active_dialogue_npc = NULL_ENTITY;
                vp.add_log("[对话] 结束了与 NPC 的交谈。");
                return;
            } else if (key == SDLK_1 || key == SDLK_KP_1 ||
                       key == SDLK_2 || key == SDLK_KP_2 ||
                       key == SDLK_3 || key == SDLK_KP_3) {
                int choice = (key == SDLK_1 || key == SDLK_KP_1) ? 0
                           : (key == SDLK_2 || key == SDLK_KP_2) ? 1 : 2;
                std::vector<std::string> choice_logs;
                DialogueSystem::apply_dialogue_choice(vp.active_dialogue_npc, kalam, choice, reg, state, choice_logs);
                for (const auto& l : choice_logs) vp.add_log(l);
                vp.active_dialogue_npc = NULL_ENTITY;
                action_took_turn = true;
            }
            if (action_took_turn) {
                std::vector<std::string> ai_logs;
                AISystem::update_ai_turns(reg, map, state, kalam, ai_logs);
                for (const auto& l : ai_logs) vp.add_log(l);
            }
            return;
        }

        // 2. 莫兰斯炼金锻造模态按键拦截
        if (vp.show_crafting_modal) {
            if (key == SDLK_ESCAPE || key == SDLK_C) {
                vp.show_crafting_modal = false;
                vp.add_log("[炼金工坊] 关闭了锻造台。");
                return;
            }
            std::vector<std::string> c_logs;
            if (key == SDLK_1 || key == SDLK_KP_1) {
                MoranthCraftingSystem::craft(kalam, MoranthRecipeType::Sharper, reg, c_logs);
            } else if (key == SDLK_2 || key == SDLK_KP_2) {
                MoranthCraftingSystem::craft(kalam, MoranthRecipeType::Burner, reg, c_logs);
            } else if (key == SDLK_3 || key == SDLK_KP_3) {
                MoranthCraftingSystem::craft(kalam, MoranthRecipeType::Cusser, reg, c_logs);
            } else if (key == SDLK_4 || key == SDLK_KP_4) {
                MoranthCraftingSystem::craft(kalam, MoranthRecipeType::DirectionalMine, reg, c_logs);
            }
            for (const auto& l : c_logs) vp.add_log(l);
            return;
        }

        // 将核心玩法按键统一路由至无 SDL 依赖的 GameCommands::execute(action, ctx)
        GameAction mapped = map_key_to_action(key);
        if (mapped != GameAction::None) {
            GameContext ctx{
                .reg = reg,
                .world = vp.world,
                .fallback_map = &map,
                .state = state,
                .kalam = kalam,
                .quick_ben = quick_ben,
                .claw = claw,
                .selected_target = vp.selected_target,
                .view_elevation = vp.view_elevation,
                .show_game_over_modal = vp.show_game_over_modal,
                .show_epilogue_modal = vp.show_epilogue_modal,
                .logs = {}
            };
            GameCommands::execute(mapped, ctx);
            vp.selected_target = ctx.selected_target;
            vp.view_elevation = ctx.view_elevation;
            vp.show_game_over_modal = ctx.show_game_over_modal;
            vp.show_epilogue_modal = ctx.show_epilogue_modal;
            for (const auto& l : ctx.logs) vp.add_log(l);
            Entity ctrl = ctx.controlled();
            if (ctrl != NULL_ENTITY && reg.has<PositionComponent>(ctrl)) {
                vp.update_fov(reg, ctx.active_map(), ctrl);
            }
            return;
        }

        switch (key) {
            case SDLK_ESCAPE: {
                if (vp.show_inventory) {
                    vp.show_inventory = false;
                } else if (vp.show_crafting_modal) {
                    vp.show_crafting_modal = false;
                } else if (vp.show_dragnipur_wagon) {
                    vp.show_dragnipur_wagon = false;
                } else {
                    SDL_Event quit_ev;
                    quit_ev.type = SDL_EVENT_QUIT;
                    SDL_PushEvent(&quit_ev);
                }
                break;
            }

            case SDLK_E: {
                Entity controlled = active_controlled_actor(state, reg, kalam);
                Entity nearby = InteractionSystem::find_nearby_interactable(controlled, reg, 2, &state);
                if (nearby != NULL_ENTITY) {
                    vp.active_dialogue_npc = nearby;
                    vp.current_dialogue = DialogueSystem::get_dialogue_for(nearby, controlled, reg);
                    vp.add_log(">>> 与 [" + vp.current_dialogue.speaker_name + "] 开启对话互动...");
                } else {
                    vp.add_log("周边 2 格内没有可交互的同盟或市民 NPC。");
                }
                break;
            }

            case SDLK_8: case SDLK_X: {
                std::vector<std::string> drag_logs;
                if (NarrativeSystem::trigger_dragnipur_execution(reg, state, kalam, drag_logs)) {
                    for (const auto& dl : drag_logs) vp.add_log(dl);
                    vp.show_epilogue_modal = true;
                    state.narrative.epilogue_modal_pending = false;
                    break;
                }
                for (const auto& dl : drag_logs) vp.add_log(dl);
                vp.show_dragnipur_wagon = !vp.show_dragnipur_wagon;
                vp.add_log(vp.show_dragnipur_wagon
                    ? "[太古神剑] 凝视德拉格尼普尔 (Dragnipur) 内部的纯暗大车与亡魂锁链"
                    : "[太古神剑] 收敛心神，目光返回达鲁基斯坦街市");
                break;
            }

            case SDLK_TAB:
                if (vp.view_elevation == ElevationLevel::Street) {
                    vp.view_elevation = ElevationLevel::Rooftop;
                    vp.add_log("[视口] 切换至【屋顶层 (Rooftop)】- 飞贼与刺客高空通道");
                } else if (vp.view_elevation == ElevationLevel::Rooftop) {
                    vp.view_elevation = ElevationLevel::Underground;
                    vp.add_log("[视口] 切换至【地下层 (Underground)】- 远古墓穴与高压瓦斯管网");
                } else {
                    vp.view_elevation = ElevationLevel::Street;
                    vp.add_log("[视口] 切换至【街面层 (Street)】- 鹅卵石路与巡逻");
                }
                vp.update_fov(reg, map, active_controlled_actor(state, reg, kalam));
                break;

            case SDLK_F5: {
                if (vp.show_game_over_modal || (kalam != NULL_ENTITY && reg.has<ActorComponent>(kalam) && !reg.get<ActorComponent>(kalam).is_alive)) {
                    vp.add_log("[存档禁止] 玩家已阵亡，禁止覆盖快速存档！");
                    break;
                }
                std::vector<std::string> s_logs;
                SaveLoadSystem::save_game("assets/saves/quick_save.json", reg, map, state, kalam, s_logs, vp.world);
                for (const auto& l : s_logs) vp.add_log(l);
                break;
            }

            case SDLK_F9: {
                std::vector<std::string> l_logs;
                if (SaveLoadSystem::load_game("assets/saves/quick_save.json", reg, map, state, kalam, l_logs, vp.world)) {
                    SaveLoadSystem::resolve_key_entities(reg, quick_ben, claw);
                    Entity controlled = active_controlled_actor(state, reg, kalam);
                    if (controlled != NULL_ENTITY && reg.has<PositionComponent>(controlled)) {
                        vp.view_elevation = reg.get<PositionComponent>(controlled).elevation;
                    }
                    DarujhistanMap& active_m = vp.world ? vp.world->active_map() : map;
                    vp.update_fov(reg, active_m, controlled);
                }
                for (const auto& l : l_logs) vp.add_log(l);
                break;
            }

            case SDLK_P: {
                if (vp.world) {
                    Entity controlled = active_controlled_actor(state, reg, kalam);
                    std::vector<std::string> p_logs;
                    std::vector<Entity> squad_companions;
                    for (Entity mem : {kalam, quick_ben, state.squad.fiddler_entity}) {
                        if (mem != NULL_ENTITY && mem != controlled) squad_companions.push_back(mem);
                    }
                    if (vp.world->try_transition(controlled, reg, p_logs, squad_companions, &state.screen_fx)) {
                        vp.view_elevation = reg.get<PositionComponent>(controlled).elevation;
                        vp.update_fov(reg, vp.world->active_map(), controlled);
                        SideQuestSystem::on_sector_entered(vp.world->active_sector_id(), reg, state, kalam, p_logs);
                        std::vector<std::string> auto_logs;
                        SaveLoadSystem::save_game("assets/saves/autosave.json", reg, vp.world->active_map(), state, kalam, auto_logs, vp.world);
                        action_took_turn = true;
                    }
                    for (const auto& l : p_logs) vp.add_log(l);
                } else {
                    vp.add_log("[区块传送] 当前运行于单区块模式。");
                }
                break;
            }

            case SDLK_G: {
                Entity controlled = active_controlled_actor(state, reg, kalam);
                if (!reg.has<PositionComponent>(controlled)) break;
                auto& p_pos = reg.get<PositionComponent>(controlled);
                if (p_pos.elevation == ElevationLevel::Street) {
                    const auto& cell = map.get_cell(p_pos.coord, ElevationLevel::Street);
                    if (cell.terrain == TileTerrain::SewerGrateStairs) {
                        p_pos.elevation = ElevationLevel::Underground;
                        vp.view_elevation = ElevationLevel::Underground;
                        vp.add_log(">>> 掀开铁栅栏，顺着生锈铁梯滑入【地下深处阴暗墓穴】！");
                        vp.update_fov(reg, map, controlled);
                        action_took_turn = true;
                    } else {
                        vp.add_log("当前街面位置没有通往地下的下水道铁格栅 (Sewer Grate)。");
                    }
                } else if (p_pos.elevation == ElevationLevel::Underground) {
                    const auto& cell = map.get_cell(p_pos.coord, ElevationLevel::Underground);
                    if (cell.terrain == TileTerrain::SewerGrateStairs) {
                        p_pos.elevation = ElevationLevel::Street;
                        vp.view_elevation = ElevationLevel::Street;
                        vp.add_log(">>> 攀爬铁梯，推开街面铁栅栏返回【达鲁基斯坦街市】！");
                        vp.update_fov(reg, map, controlled);
                        action_took_turn = true;
                    } else {
                        vp.add_log("当前地下墓穴位置没有向上攀爬的排水铁梯。");
                    }
                } else {
                    vp.add_log("屋顶层无法直接使用下水道铁梯。");
                }
                break;
            }

            case SDLK_V:
                state.audio.muted = !state.audio.muted;
                vp.add_log(state.audio.muted ? "[音频] 已静音 (Audio: MUTED)" : "[音频] 音效与 BGM 已开启 (Audio: ON)");
                break;

            case SDLK_F:
                vp.fog_enabled = !vp.fog_enabled;
                vp.add_log(vp.fog_enabled
                    ? "[战术系统] 战争迷雾已启用 (Fog of War: ON)"
                    : "[战术系统] 战术透视全开 (Fog of War: OFF)");
                break;

            case SDLK_C:
                vp.show_crafting_modal = !vp.show_crafting_modal;
                vp.add_log(vp.show_crafting_modal
                    ? "[炼金工坊] 已打开莫兰斯炼金锻造台 [按 1~4 合成军火]"
                    : "[炼金工坊] 已关闭锻造台");
                break;

            case SDLK_M: {
                Entity controlled = active_controlled_actor(state, reg, kalam);
                if (!reg.has<PositionComponent>(controlled)) break;
                auto& p_pos = reg.get<PositionComponent>(controlled);
                std::vector<std::string> m_logs;
                if (SquadTacticsSystem::deploy_mine(controlled, p_pos.coord, p_pos.elevation, reg, state, m_logs)) {
                    state.audio.emit_sfx(SfxEvent::MineArm);
                }
                for (const auto& l : m_logs) vp.add_log(l);
                action_took_turn = true;
                break;
            }

            case SDLK_R: {
                if (!reg.has<ActorComponent>(kalam)) break;
                std::vector<std::string> sq_logs;
                auto& kalam_act = reg.get<ActorComponent>(kalam);
                if (kalam_act.hp < kalam_act.max_hp * 0.5f) {
                    SquadTacticsSystem::trigger_meanas_veil(quick_ben, kalam, reg, state, sq_logs);
                } else {
                    SectorId cur_sec = vp.world ? vp.world->active_sector_id() : SectorId::PhoenixInnQuarter;
                    Entity target_enemy = NULL_ENTITY;
                    for (auto [e, pos, a] : reg.view<PositionComponent, ActorComponent>()) {
                        if (a.is_alive && pos.sector == cur_sec &&
                            (a.faction == Faction::ImperialClaw ||
                             a.faction == Faction::ChaosVoidDemons ||
                             a.faction == Faction::JaghutTyrantRaest)) {
                            target_enemy = e;
                            break;
                        }
                    }
                    if (target_enemy != NULL_ENTITY) {
                        auto enemy_pos = reg.get<PositionComponent>(target_enemy);
                        SquadTacticsSystem::trigger_covering_fire(quick_ben, kalam, enemy_pos.coord, reg, state, sq_logs);
                        std::vector<std::string> haz_logs;
                        HazardSystem::check_and_detonate_gas(enemy_pos.coord, enemy_pos.elevation, reg, map, state, haz_logs, enemy_pos.sector);
                        for (const auto& hl : haz_logs) vp.add_log(hl);
                    } else {
                        SquadTacticsSystem::trigger_meanas_veil(quick_ben, kalam, reg, state, sq_logs);
                    }
                }
                for (const auto& l : sq_logs) vp.add_log(l);
                action_took_turn = true;
                break;
            }

            case SDLK_I:
                vp.show_inventory = !vp.show_inventory;
                vp.add_log(vp.show_inventory
                    ? "[装备行囊] 已打开破桥军行囊与装备插槽"
                    : "[装备行囊] 已关闭装备界面");
                break;

            case SDLK_W: case SDLK_UP: {
                Entity controlled = active_controlled_actor(state, reg, kalam);
                if (try_move_player(vp, controlled, reg, map, {0, -1})) {
                    vp.update_fov(reg, map, controlled);
                    action_took_turn = true;
                }
                break;
            }
            case SDLK_S: case SDLK_DOWN: {
                Entity controlled = active_controlled_actor(state, reg, kalam);
                if (try_move_player(vp, controlled, reg, map, {0, 1})) {
                    vp.update_fov(reg, map, controlled);
                    action_took_turn = true;
                }
                break;
            }
            case SDLK_A: case SDLK_LEFT: {
                Entity controlled = active_controlled_actor(state, reg, kalam);
                if (try_move_player(vp, controlled, reg, map, {-1, 0})) {
                    vp.update_fov(reg, map, controlled);
                    action_took_turn = true;
                }
                break;
            }
            case SDLK_D: case SDLK_RIGHT: {
                Entity controlled = active_controlled_actor(state, reg, kalam);
                if (try_move_player(vp, controlled, reg, map, {1, 0})) {
                    vp.update_fov(reg, map, controlled);
                    action_took_turn = true;
                }
                break;
            }

            case SDLK_1: {
                if (claw == NULL_ENTITY || !reg.has<PositionComponent>(claw)) break;
                std::vector<SpellWeaveNode> weave = {
                    {WarrenType::Telas, 35.0f},
                    {WarrenType::Rashan, 25.0f}
                };
                auto& claw_pos = reg.get<PositionComponent>(claw);
                std::vector<std::string> spell_logs;
                state.audio.emit_sfx(SfxEvent::WarrenCast);
                WarrenSystem::cast_multi_warren_spell(quick_ben, reg, state, "暗影灼热风暴", weave, claw_pos.coord, &spell_logs);
                for (const auto& l : spell_logs) vp.add_log(l);

                std::vector<std::string> haz_logs;
                HazardSystem::check_and_detonate_gas(claw_pos.coord, claw_pos.elevation, reg, map, state, haz_logs, claw_pos.sector);
                for (const auto& hl : haz_logs) vp.add_log(hl);

                action_took_turn = true;
                break;
            }

            case SDLK_2: {
                Entity controlled = active_controlled_actor(state, reg, kalam);
                SectorId cur_sec = vp.world ? vp.world->active_sector_id() : SectorId::PhoenixInnQuarter;
                ElevationLevel cur_elev = reg.has<PositionComponent>(controlled) ? reg.get<PositionComponent>(controlled).elevation : ElevationLevel::Street;
                Vec2i bomb_target{10, 6};
                if (vp.selected_target != NULL_ENTITY && reg.has<PositionComponent>(vp.selected_target) &&
                    reg.get<PositionComponent>(vp.selected_target).sector == cur_sec) {
                    bomb_target = reg.get<PositionComponent>(vp.selected_target).coord;
                } else if (claw != NULL_ENTITY && reg.has<PositionComponent>(claw) &&
                           reg.has<ActorComponent>(claw) && reg.get<ActorComponent>(claw).is_alive &&
                           reg.get<PositionComponent>(claw).sector == cur_sec) {
                    bomb_target = reg.get<PositionComponent>(claw).coord;
                } else if (reg.has<PositionComponent>(controlled)) {
                    Vec2i kp = reg.get<PositionComponent>(controlled).coord;
                    bomb_target = {std::clamp(kp.x + 2, 1, map.width() - 2), kp.y};
                }
                std::vector<std::string> b_logs;
                state.audio.emit_sfx(SfxEvent::Explosion);
                BlueFireGasSystem::throw_moranth_munition(controlled, MoranthMunitionType::Burner, bomb_target, reg, map, false, &b_logs, state.deck.active_card.moranth_blast_mult);
                for (const auto& l : b_logs) vp.add_log(l);

                std::vector<std::string> haz_logs;
                ElevationLevel blast_elev = (cur_elev == ElevationLevel::Underground) ? ElevationLevel::Underground : ElevationLevel::Street;
                HazardSystem::check_and_detonate_gas(bomb_target, blast_elev, reg, map, state, haz_logs, cur_sec);
                if (blast_elev == ElevationLevel::Street) {
                    TacticalCombatSystem::breach_cover_in_radius(bomb_target, ElevationLevel::Street, 1, 70, map, state, cur_sec, haz_logs);
                }
                for (const auto& hl : haz_logs) vp.add_log(hl);

                action_took_turn = true;
                break;
            }

            case SDLK_3: {
                if (claw != NULL_ENTITY && reg.has<ActorComponent>(claw) && reg.get<ActorComponent>(claw).is_alive) {
                    std::vector<std::string> amb_logs;
                    state.audio.emit_sfx(SfxEvent::SwordSlash);
                    RooftopTacticsSystem::execute_plunging_ambush(kalam, claw, reg, map, &amb_logs);
                    for (const auto& l : amb_logs) vp.add_log(l);

                    if (!reg.get<ActorComponent>(claw).is_alive) {
                        std::vector<std::string> f_logs;
                        FactionSystem::on_kill(kalam, claw, reg, f_logs);
                        LootSystem::roll_enemy_loot(claw, reg, state, f_logs);
                        for (const auto& fl : f_logs) vp.add_log(fl);
                    }

                    vp.update_fov(reg, map, kalam);
                    action_took_turn = true;
                } else {
                    vp.add_log("目标已阵亡，无需再次刺杀。");
                }
                break;
            }

            case SDLK_4: {
                const auto& card = DeckOfDragonsSystem::draw_next_card(state);
                vp.add_log(">>> 翻开龙之塔罗牌: 【" + card.title + "】(" + card.patron_name + ")");
                vp.add_log("神谕: " + card.omen_description);
                action_took_turn = true;
                break;
            }

            case SDLK_5: {
                std::vector<std::string> story_logs;
                StorylineSystem::trigger_azath_sealing(reg, map, state, story_logs, active_controlled_actor(state, reg, kalam), vp.world);
                for (const auto& l : story_logs) vp.add_log(l);
                action_took_turn = true;
                break;
            }

            case SDLK_6: {
                if (reg.has<ActorComponent>(kalam) && reg.has<InventoryComponent>(kalam)) {
                    auto& actor = reg.get<ActorComponent>(kalam);
                    auto& inv = reg.get<InventoryComponent>(kalam);
                    bool used = false;
                    for (size_t i = 0; i < inv.backpack.size(); ++i) {
                        if (inv.backpack[i].id == "denul_draught") {
                            actor.hp = std::min(actor.max_hp, actor.hp + inv.backpack[i].heal_amount);
                            inv.backpack[i].charges--;
                            if (inv.backpack[i].charges <= 0) {
                                inv.remove_item(i);
                            }
                            used = true;
                            break;
                        }
                    }
                    if (used) {
                        vp.add_log(">>> 卡拉姆饮下【德努尔愈合合剂】! 沃伦生机注入，生命恢复至 "
                                   + std::to_string(actor.hp) + "/" + std::to_string(actor.max_hp));
                        action_took_turn = true;
                    } else {
                        vp.add_log("行囊中已无德努尔合剂。");
                    }
                }
                break;
            }

            case SDLK_7: {
                Entity controlled = active_controlled_actor(state, reg, kalam);
                SectorId cur_sec = vp.world ? vp.world->active_sector_id() : SectorId::PhoenixInnQuarter;
                ElevationLevel cur_elev = reg.has<PositionComponent>(controlled) ? reg.get<PositionComponent>(controlled).elevation : ElevationLevel::Street;
                Vec2i blast_target = {10, 6};
                Entity boss = state.storyline.boss_raest_entity;
                if (boss != NULL_ENTITY && reg.has<PositionComponent>(boss) &&
                    reg.get<PositionComponent>(boss).sector == cur_sec) {
                    blast_target = reg.get<PositionComponent>(boss).coord;
                } else if (vp.selected_target != NULL_ENTITY && reg.has<PositionComponent>(vp.selected_target) &&
                           reg.get<PositionComponent>(vp.selected_target).sector == cur_sec) {
                    blast_target = reg.get<PositionComponent>(vp.selected_target).coord;
                }
                std::vector<std::string> cusser_logs;
                BlueFireGasSystem::throw_moranth_munition(controlled, MoranthMunitionType::Sharper, blast_target, reg, map, true, &cusser_logs, state.deck.active_card.moranth_blast_mult);
                for (const auto& l : cusser_logs) vp.add_log(l);

                std::vector<std::string> haz_logs;
                ElevationLevel blast_elev = (cur_elev == ElevationLevel::Underground) ? ElevationLevel::Underground : ElevationLevel::Street;
                HazardSystem::check_and_detonate_gas(blast_target, blast_elev, reg, map, state, haz_logs, cur_sec);
                if (blast_elev == ElevationLevel::Street) {
                    TacticalCombatSystem::breach_cover_in_radius(blast_target, ElevationLevel::Street, 1, 80, map, state, cur_sec, haz_logs);
                }
                for (const auto& hl : haz_logs) vp.add_log(hl);

                action_took_turn = true;
                break;
            }

            case SDLK_J:
                vp.show_chronicle_modal = !vp.show_chronicle_modal;
                vp.show_inventory = false;
                vp.show_crafting_modal = false;
                vp.show_dragnipur_wagon = false;
                state.audio.emit_sfx(SfxEvent::UiClick);
                break;

            case SDLK_O: {
                std::vector<std::string> pov_logs;
                NarrativeSystem::cycle_pov(state, pov_logs);
                for (const auto& pl : pov_logs) vp.add_log(pl);
                state.audio.emit_sfx(SfxEvent::UiClick);
                break;
            }

            case SDLK_Y: {
                std::vector<std::string> sq_logs;
                SquadTacticsSystem::ensure_bridgeburners_squad(reg, state, kalam, quick_ben, &sq_logs);
                SquadTacticsSystem::cycle_active_member(reg, state, sq_logs);
                Entity controlled = active_controlled_actor(state, reg, kalam);
                if (controlled != NULL_ENTITY && reg.has<PositionComponent>(controlled)) {
                    vp.view_elevation = reg.get<PositionComponent>(controlled).elevation;
                    vp.update_fov(reg, map, controlled);
                }
                for (const auto& sl : sq_logs) vp.add_log(sl);
                break;
            }

            case SDLK_K: {
                std::vector<std::string> sq_logs;
                SquadTacticsSystem::ensure_bridgeburners_squad(reg, state, kalam, quick_ben, &sq_logs);
                Entity combo_target = (vp.selected_target != NULL_ENTITY && reg.has<ActorComponent>(vp.selected_target) &&
                                       reg.get<ActorComponent>(vp.selected_target).is_alive)
                                      ? vp.selected_target : claw;
                SquadComboId combo = SquadComboId::ShadowVeilAssassination;
                if (state.squad.combo_gauge >= 80) combo = SquadComboId::BridgeburnersConvergence;
                else if (state.squad.combo_gauge >= 50) combo = SquadComboId::WarrenGasDetonation;
                if (SquadTacticsSystem::execute_squad_combo(combo, combo_target, reg, map, state, sq_logs)) {
                    action_took_turn = true;
                }
                for (const auto& sl : sq_logs) vp.add_log(sl);
                break;
            }

            case SDLK_H: {
                std::vector<std::string> ow_logs;
                SquadTacticsSystem::ensure_bridgeburners_squad(reg, state, kalam, quick_ben, &ow_logs);
                Entity active_mem = SquadTacticsSystem::get_active_member(state, reg);
                if (active_mem == NULL_ENTITY) active_mem = kalam;
                if (TacticalCombatSystem::enter_overwatch(active_mem, state.squad.active_slot, reg, state, ow_logs)) {
                    action_took_turn = true;
                }
                for (const auto& ol : ow_logs) vp.add_log(ol);
                break;
            }

            case SDLK_T: {
                std::vector<std::string> fm_logs;
                SquadTacticsSystem::ensure_bridgeburners_squad(reg, state, kalam, quick_ben, &fm_logs);
                SquadTacticsSystem::cycle_formation(reg, map, state, fm_logs);
                for (const auto& fl : fm_logs) vp.add_log(fl);
                break;
            }

            case SDLK_L: {
                std::vector<std::string> sn_logs;
                SquadTacticsSystem::ensure_bridgeburners_squad(reg, state, kalam, quick_ben, &sn_logs);
                Entity active_mem = SquadTacticsSystem::get_active_member(state, reg);
                if (active_mem == NULL_ENTITY) active_mem = kalam;
                Entity target = (vp.selected_target != NULL_ENTITY && reg.has<ActorComponent>(vp.selected_target) &&
                                 reg.get<ActorComponent>(vp.selected_target).is_alive)
                                ? vp.selected_target : claw;
                if (TacticalCombatSystem::execute_high_ground_snipe(active_mem, target, reg, map, state, sn_logs) > 0) {
                    action_took_turn = true;
                }
                for (const auto& sl : sn_logs) vp.add_log(sl);
                break;
            }

            case SDLK_U: {
                Entity controlled = active_controlled_actor(state, reg, kalam);
                std::vector<std::string> l_logs;
                int32_t picked = LootSystem::pickup_loot_at(controlled, reg, state, 2, &l_logs);
                int32_t equipped = LootSystem::auto_equip_best_gear(controlled, reg, &l_logs);
                if (picked == 0 && equipped == 0) {
                    vp.add_log("周围 2 格内暂无可拾取战利品，亦无可替换的更优装备。");
                } else {
                    for (const auto& ll : l_logs) vp.add_log(ll);
                }
                break;
            }

            case SDLK_B: {
                Entity controlled = active_controlled_actor(state, reg, kalam);
                if (reg.has<PositionComponent>(controlled)) {
                    SectorId sec = reg.get<PositionComponent>(controlled).sector;
                    auto* sk = SkirmishSystem::find_skirmish_for_sector(state, sec);
                    if (sk && !sk->started) {
                        std::vector<std::string> sk_logs;
                        SkirmishSystem::trigger_skirmish(sk->id, reg, state, sk_logs);
                        for (const auto& sl : sk_logs) vp.add_log(sl);
                        action_took_turn = true;
                    } else {
                        vp.add_log("【阵营遭遇战状态】" + SkirmishSystem::get_skirmish_summary(state));
                    }
                }
                break;
            }

            case SDLK_N:
                vp.show_minimap = !vp.show_minimap;
                vp.minimap_sector_override.reset();
                state.audio.emit_sfx(SfxEvent::UiClick);
                vp.add_log(vp.show_minimap ? "【小地图】跨区块战术小地图已开启。" : "【小地图】跨区块战术小地图已隐藏。");
                break;

            case SDLK_SPACE:
                vp.add_log("时间片推移... (当前 Tick: " + std::to_string(state.turn.global_tick_count + 1) + ")");
                action_took_turn = true;
                break;

            default:
                break;
        }

        if (action_took_turn) {
            advance_turn_systems(vp, reg, map, state, kalam);
        }
    }

    static void handle_mouse_motion(float mx, float my, ViewportState& vp, const DarujhistanMap& map) {
        if (mx >= 875.0f || (vp.show_minimap && MinimapGeometry::in_panel(mx, my, vp.height))) {
            vp.hovered_tile.reset();
            return;
        }
        float z = IsoPicking::elevation_to_z(vp.view_elevation);
        Vec2i tile = IsoPicking::screen_to_world(mx, my, z);
        if (map.in_bounds(tile)) {
            vp.hovered_tile = tile;
        } else {
            vp.hovered_tile.reset();
        }
    }

    static void handle_mouse_click(
        float mx, float my, Uint8 button,
        ViewportState& vp,
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        Entity& kalam,
        Entity& quick_ben,
        Entity& claw
    ) {
        // 1. 优先命中 UI 按钮（逆序遍历，确保顶层弹窗按钮优先于 HUD）
        if (button == SDL_BUTTON_LEFT) {
            for (auto it = vp.ui_buttons.rbegin(); it != vp.ui_buttons.rend(); ++it) {
                if (it->contains(mx, my)) {
                    state.audio.emit_sfx(SfxEvent::UiClick);
                    handle_key(static_cast<SDL_Keycode>(it->action_key), vp, reg, map, state, kalam, quick_ben, claw);
                    return;
                }
            }
        }

        // 若当前存在模态弹窗，点击弹窗外区域不再穿透到世界地图
        if (vp.show_inventory || vp.show_dragnipur_wagon || vp.show_crafting_modal || vp.show_chronicle_modal || vp.show_epilogue_modal || vp.show_game_over_modal || vp.active_dialogue_npc != NULL_ENTITY) {
            return;
        }

        // 2. 跨区块小地图点击交互（切页预览或点击当前区块格子寻路）
        if (vp.show_minimap && MinimapGeometry::in_panel(mx, my, vp.height)) {
            if (button != SDL_BUTTON_LEFT) return;
            int tab = MinimapGeometry::sector_tab_at(mx, my, vp.height);
            if (tab >= 0 && tab < 5) {
                const SectorId tabs[5] = {
                    SectorId::PhoenixInnQuarter,
                    SectorId::DarujhistanCatacombs,
                    SectorId::GadrobiHillsBarrow,
                    SectorId::MajestyHallEstate,
                    SectorId::LakeAzurShore
                };
                vp.minimap_sector_override = tabs[tab];
                state.audio.emit_sfx(SfxEvent::UiClick);
                if (vp.world && vp.world->has_sector(tabs[tab])) {
                    vp.add_log("【小地图】正在预览区块: " + vp.world->get_sector(tabs[tab]).name());
                }
                return;
            }
            SectorId active_sec = vp.world ? vp.world->active_sector_id() : SectorId::PhoenixInnQuarter;
            SectorId viewed_sec = vp.minimap_sector_override.value_or(active_sec);
            if (viewed_sec == active_sec) {
                auto grid_opt = MinimapGeometry::grid_coord_at(mx, my, vp.height, map.width(), map.height());
                if (grid_opt.has_value()) {
                    handle_world_tile_click(*grid_opt, vp, reg, map, state, kalam, quick_ben, claw);
                }
            } else {
                vp.add_log("【小地图】请先穿过金色传送门抵达该区块，再点击寻路。");
            }
            return;
        }

        // 3. 右键：清空寻路与目标锁定
        if (button == SDL_BUTTON_RIGHT) {
            vp.active_mouse_path.clear();
            vp.selected_target = NULL_ENTITY;
            state.audio.emit_sfx(SfxEvent::UiClick);
            vp.add_log("已取消当前目标锁定与寻路路径。");
            return;
        }

        // 4. 左键点击 2.5D 等距地图：寻路 / 选目标 / 攻击 / 对话
        if (button == SDL_BUTTON_LEFT && mx < 875.0f) {
            float z = IsoPicking::elevation_to_z(vp.view_elevation);
            Vec2i tile = IsoPicking::screen_to_world(mx, my, z);
            if (map.in_bounds(tile)) {
                handle_world_tile_click(tile, vp, reg, map, state, kalam, quick_ben, claw);
            }
        }
    }

    static void handle_world_tile_click(
        Vec2i tile,
        ViewportState& vp,
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        Entity& kalam,
        Entity& quick_ben,
        Entity& claw
    ) {
        Entity controlled = active_controlled_actor(state, reg, kalam);
        if (controlled == NULL_ENTITY || !reg.has<PositionComponent>(controlled) || !reg.has<ActorComponent>(controlled)) {
            return;
        }
        auto& k_pos = reg.get<PositionComponent>(controlled);
        auto& k_act = reg.get<ActorComponent>(controlled);
        SectorId cur_sec = vp.world ? vp.world->active_sector_id() : k_pos.sector;

        // 检查点击格上是否存在存活角色
        Entity clicked_ent = NULL_ENTITY;
        for (auto [ent, pos, act] : reg.view<PositionComponent, ActorComponent>()) {
            if (!act.is_alive || ent == controlled || pos.sector != cur_sec) continue;
            if (pos.coord == tile) {
                clicked_ent = ent;
                break;
            }
        }

        if (clicked_ent != NULL_ENTITY) {
            vp.selected_target = clicked_ent;
            auto& target_act = reg.get<ActorComponent>(clicked_ent);
            auto& target_pos = reg.get<PositionComponent>(clicked_ent);
            int32_t dist = k_pos.coord.manhattan_dist(target_pos.coord);

            bool is_hostile = FactionSystem::are_factions_hostile(k_act.faction, target_act.faction);

            if (is_hostile) {
                if (dist <= 2) {
                    std::vector<std::string> atk_logs;
                    TacticalCombatSystem::execute_tactical_attack(
                        controlled, clicked_ent, 38, DamageType::PhysicalSlash,
                        reg, map, state, atk_logs, StatusEffectType::Bleeding, 2, 8);
                    if (reg.has<StealthComponent>(controlled) && reg.get<StealthComponent>(controlled).in_stealth) {
                        reg.get<StealthComponent>(controlled).in_stealth = false;
                    }
                    ScreenEffects::add_trauma(state.screen_fx, 0.35f);
                    state.audio.emit_sfx(SfxEvent::SwordSlash);
                    for (const auto& al : atk_logs) vp.add_log(al);
                    vp.active_mouse_path.clear();
                    advance_turn_systems(vp, reg, map, state, kalam);
                    return;
                }
                vp.add_log("【锁定目标】" + target_act.name + " (HP " + std::to_string(target_act.hp) +
                           "/" + std::to_string(target_act.max_hp) + ")，正在沿 A* 路径逼近...");
            } else if (dist <= 2) {
                handle_key(SDLK_E, vp, reg, map, state, kalam, quick_ben, claw);
                return;
            }
        }

        // 计算 3D A* 路径并沿路径推进 1 个战术步
        PathNode start{k_pos.coord, k_pos.elevation};
        PathNode goal{tile, vp.view_elevation};
        auto path = PathfindingSystem::find_path(start, goal, map, k_pos.can_climb_roofs);
        if (path.size() >= 2) {
            k_pos.coord = path[1].pos;
            k_pos.elevation = path[1].elev;
            vp.view_elevation = k_pos.elevation;
            vp.active_mouse_path.assign(path.begin() + 1, path.end());
            vp.update_fov(reg, map, controlled);
            state.audio.emit_sfx(SfxEvent::Footstep);
            vp.add_log("【鼠标寻路】卡拉姆移动至 (" + std::to_string(k_pos.coord.x) + "," +
                       std::to_string(k_pos.coord.y) + ")，剩余 " +
                       std::to_string(vp.active_mouse_path.size() - 1) + " 步。");
            advance_turn_systems(vp, reg, map, state, kalam);
        } else {
            vp.active_mouse_path.clear();
            vp.add_log("【鼠标寻路】目标坐标 (" + std::to_string(tile.x) + "," +
                       std::to_string(tile.y) + ") 不可达或已在当前位置。");
        }
        (void)k_act;
    }

    static void advance_turn_systems(
        ViewportState& vp,
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        Entity kalam
    ) {
        DarujhistanMap& active_m = vp.world ? vp.world->active_map() : map;

        Entity controlled = active_controlled_actor(state, reg, kalam);
        std::vector<std::string> ai_logs;
        AISystem::advance_energy_scheduled_turns(reg, active_m, state, controlled, ai_logs);
        WarrenSystem::tick_stress_decay(reg, state, 14.0f);
        TacticalCombatSystem::tick_all_status_effects(reg, active_m, state, ai_logs);
        SkirmishSystem::advance_skirmishes(reg, state, ai_logs);
        SquadTacticsSystem::sync_squad_formation(reg, active_m, state);
        SquadTacticsSystem::tick_squad_cooldowns(state);
        for (const auto& l : ai_logs) vp.add_log(l);

        std::vector<std::string> story_logs;
        StorylineSystem::check_progression(reg, active_m, state, story_logs);
        for (const auto& l : story_logs) vp.add_log(l);

        std::vector<std::string> quest_logs;
        SideQuestSystem::update_quests(reg, state, controlled, quest_logs);
        for (const auto& ql : quest_logs) vp.add_log(ql);

        std::vector<std::string> rift_logs;
        WarrenRiftSystem::update_rifts(reg, active_m, state, rift_logs);
        for (const auto& rl : rift_logs) vp.add_log(rl);

        std::vector<std::string> mine_trig_logs;
        SquadTacticsSystem::check_mine_triggers(reg, active_m, state, mine_trig_logs);
        for (const auto& mtl : mine_trig_logs) vp.add_log(mtl);

        std::vector<std::string> skirm_logs;
        SquadTacticsSystem::update_cross_faction_skirmishes(reg, active_m, skirm_logs);
        for (const auto& skl : skirm_logs) vp.add_log(skl);

        // B4: 玩家阵亡判定与结束弹窗触发
        if (kalam != NULL_ENTITY && reg.has<ActorComponent>(kalam) && !reg.get<ActorComponent>(kalam).is_alive) {
            if (!vp.show_game_over_modal) {
                vp.show_game_over_modal = true;
                state.audio.emit_sfx(SfxEvent::BossRoar);
                vp.add_log("=================================================");
                vp.add_log("【任务失败】卡拉姆已阵亡！按 [F9] 读取快速存档，或按 [ESC] 关闭弹窗。");
                vp.add_log("=================================================");
            }
        }
    }

private:
    static Entity active_controlled_actor(const WorldState& state, Registry& reg, Entity fallback_kalam) {
        Entity active = SquadTacticsSystem::get_active_member(state, reg);
        if (active != NULL_ENTITY && reg.has<ActorComponent>(active) && reg.get<ActorComponent>(active).is_alive &&
            reg.has<PositionComponent>(active)) {
            return active;
        }
        return fallback_kalam;
    }
    static bool try_move_player(ViewportState& vp, Entity ent, Registry& reg, DarujhistanMap& map, Vec2i delta) {
        if (!reg.has<PositionComponent>(ent)) return false;
        auto& pos = reg.get<PositionComponent>(ent);
        Vec2i target = pos.coord + delta;
        if (!map.in_bounds(target)) return false;

        Vec2i old_coord = pos.coord;
        if (pos.elevation == ElevationLevel::Rooftop) {
            std::vector<std::string> leap_logs;
            RooftopTacticsSystem::attempt_rooftop_leap(ent, reg, map, target, &leap_logs);
            for (const auto& l : leap_logs) vp.add_log(l);
            return pos.coord != old_coord;
        } else if (pos.elevation == ElevationLevel::Underground) {
            const auto& cell = map.get_cell(target, ElevationLevel::Underground);
            if (!cell.blocks_movement) {
                pos.coord = target;
                return true;
            }
            vp.add_log("前方是地下墓穴古老石壁，无法通行。");
            return false;
        } else {
            const auto& cell = map.get_cell(target, ElevationLevel::Street);
            if (!cell.blocks_movement) {
                pos.coord = target;
                return true;
            }
            vp.add_log("前方是坚实建筑外墙，无法穿透。");
            return false;
        }
    }
};

} // namespace Malazan
