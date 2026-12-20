#pragma once
#include "Core/Types.hpp"
#include "Core/ECS.hpp"
#include "Core/WorldState.hpp"
#include "Core/DataLoader.hpp"
#include "Components/Components.hpp"
#include "Components/BossComponent.hpp"
#include "World/DarujhistanMap.hpp"
#include "World/WorldSector.hpp"
#include "Story/NarrativeSystem.hpp"

#include <string>
#include <vector>
#include <iostream>

namespace Malazan {

class StorylineSystem {
public:
    // 获取当前主线任务标题与目标
    static std::string get_act_title(const WorldState& state) {
        switch (state.storyline.current_act) {
            case StoryAct::Act1_Infiltration:
                return "第一幕：暗巷围猎·凤凰客栈的阴影";
            case StoryAct::Act2_TyrantAwakening:
                return "第二幕：太古坚冰·贾格特暴君降临";
            case StoryAct::Act3_AzathConvergence:
                return "第三幕：万神汇聚·阿扎斯破土封印";
            case StoryAct::Victory:
                return "终局：蓝火之城的破晓 (VICTORY)";
        }
        return "";
    }

    static std::string get_current_objective(const WorldState& state) {
        switch (state.storyline.current_act) {
            case StoryAct::Act1_Infiltration:
                return "消灭潜伏在圆形大区小巷的帝国爪牙特工 ("
                       + std::to_string(state.storyline.claws_eliminated) + "/"
                       + std::to_string(state.storyline.claws_required) + ")";
            case StoryAct::Act2_TyrantAwakening:
                return "击碎贾格特暴君雷斯特的坚冰护甲，或将其重创至半血以下";
            case StoryAct::Act3_AzathConvergence:
                return "唤醒阿扎斯地脉根须，将失去护甲的暴君永世拖入囚笼！";
            case StoryAct::Victory:
                return state.narrative.unlocked_ending != EndingId::None
                    ? NarrativeSystem::get_ending_title(state.narrative.unlocked_ending)
                    : "暴君已被封入阿扎斯之屋。达鲁基斯坦守住了自由。";
        }
        return "";
    }

    // 检查并推进主线进度
    static void check_progression(
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        auto& st = state.storyline;
        if (st.current_act == StoryAct::Act1_Infiltration) {
            bool claw_alive = false;
            for (auto [ent, pos, actor] : reg.view<PositionComponent, ActorComponent>()) {
                (void)ent;
                if (pos.sector == SectorId::PhoenixInnQuarter &&
                    actor.faction == Faction::ImperialClaw && actor.is_alive) {
                    claw_alive = true;
                    break;
                }
            }

            if (!claw_alive) {
                st.claws_eliminated = st.claws_required;
                st.current_act = StoryAct::Act2_TyrantAwakening;
                out_logs.push_back("=================================================");
                out_logs.push_back("【主线推进】帝国爪牙肃清！凤凰客栈暂时脱险。");
                out_logs.push_back("突然，北面加德罗比丘陵传来崩裂巨响！");
                out_logs.push_back("贾格特上古暴君雷斯特 (Raest) 破封出世！");
                out_logs.push_back("极度严寒的 Omtose Phellack 坚冰风暴正向达鲁基斯坦压来！");
                out_logs.push_back("=================================================");

                state.audio.current_bgm = BgmTrack::TyrantBossTheme;
                state.audio.emit_sfx(SfxEvent::BossRoar);
                spawn_jaghut_tyrant(reg, map, state);
                NarrativeSystem::on_act_transition(StoryAct::Act2_TyrantAwakening, state, out_logs);
            }
        }
        else if (st.current_act == StoryAct::Act2_TyrantAwakening) {
            if (st.boss_raest_entity != NULL_ENTITY && reg.has<ActorComponent>(st.boss_raest_entity) &&
                reg.has<JaghutTyrantComponent>(st.boss_raest_entity)) {
                auto& boss_actor = reg.get<ActorComponent>(st.boss_raest_entity);
                auto& boss_comp = reg.get<JaghutTyrantComponent>(st.boss_raest_entity);

                // B1: 不再依赖暴君必须停在特定坐标；击破冰甲、血量低于半血或击倒均可推进至第三幕
                if (boss_comp.frost_armor <= 0 || boss_actor.hp <= boss_actor.max_hp / 2 || !boss_actor.is_alive) {
                    st.current_act = StoryAct::Act3_AzathConvergence;
                    out_logs.push_back("=================================================");
                    out_logs.push_back("【主线推进】暴君的远古坚冰护甲全面崩碎！");
                    out_logs.push_back("地底深处的阿扎斯古木感知到了毁灭性混沌引力！");
                    out_logs.push_back("石板路剧烈隆起！万神汇聚的终局时刻已至！");
                    out_logs.push_back("按 [5] 触发阿扎斯封印，或若已与雷克立约可按 [8] 召唤黑剑德拉格尼普尔斩杀暴君！");
                    NarrativeSystem::on_act_transition(StoryAct::Act3_AzathConvergence, state, out_logs);
                    out_logs.push_back("=================================================");
                }
            }
        }
    }

    // 触发第三幕阿扎斯破土封印大结局（B6: 始终写入凤凰城区地图并记录至存档状态）
    static void trigger_azath_sealing(
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        std::vector<std::string>& out_logs,
        Entity player = NULL_ENTITY,
        WorldManager* world = nullptr
    ) {
        auto& st = state.storyline;
        if (st.current_act != StoryAct::Act3_AzathConvergence) return;

        if (st.boss_raest_entity != NULL_ENTITY && reg.has<ActorComponent>(st.boss_raest_entity)) {
            // 要求玩家与暴君位于同区块且距离 <= 3 格方可引导阿扎斯封印
            if (player != NULL_ENTITY && reg.has<PositionComponent>(player) && reg.has<PositionComponent>(st.boss_raest_entity)) {
                const auto& p_pos = reg.get<PositionComponent>(player);
                const auto& b_pos = reg.get<PositionComponent>(st.boss_raest_entity);
                if (p_pos.sector != b_pos.sector || p_pos.coord.manhattan_dist(b_pos.coord) > 3) {
                    out_logs.push_back("[阿扎斯封印] 距离过远或不在同一区块！需接近暴君雷斯特 3 格以内方可引导封印。");
                    return;
                }
            }

            auto& boss_actor = reg.get<ActorComponent>(st.boss_raest_entity);
            auto& boss_comp = reg.get<JaghutTyrantComponent>(st.boss_raest_entity);

            boss_comp.is_sealed_in_azath = true;
            boss_actor.is_alive = false;

            DarujhistanMap& target_map = (world && world->has_sector(SectorId::PhoenixInnQuarter))
                ? world->get_sector(SectorId::PhoenixInnQuarter).map()
                : map;

            // 先将位于 3x3 封印区 (9..11, 5..7) 内的存活角色安全挪出至附近可通行街面，避免封进墙里
            auto is_in_azath_box = [](Vec2i c) {
                return c.x >= 9 && c.x <= 11 && c.y >= 5 && c.y <= 7;
            };
            const Vec2i safe_spots[] = {{10, 4}, {10, 8}, {11, 4}, {11, 8}, {10, 3}, {11, 3}, {10, 9}, {11, 9}};
            for (auto [ent, pos, act] : reg.view<PositionComponent, ActorComponent>()) {
                if (!act.is_alive || ent == st.boss_raest_entity) continue;
                if (pos.sector == SectorId::PhoenixInnQuarter && pos.elevation == ElevationLevel::Street && is_in_azath_box(pos.coord)) {
                    for (const auto& sp : safe_spots) {
                        if (target_map.in_bounds(sp) && !target_map.get_cell(sp, ElevationLevel::Street).blocks_movement) {
                            pos.coord = sp;
                            out_logs.push_back("    * 阿扎斯古木破土的冲击波将 [" + act.name + "] 震退至安全街面 ("
                                               + std::to_string(sp.x) + ", " + std::to_string(sp.y) + ")!");
                            break;
                        }
                    }
                }
            }

            st.azath_sealed_tiles.clear();
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    Vec2i p{10 + dx, 6 + dy};
                    if (target_map.in_bounds(p)) {
                        auto& street = target_map.get_cell(p, ElevationLevel::Street);
                        street.terrain = TileTerrain::AzathRootNode;
                        street.blocks_movement = true;
                        street.blocks_sight = true;
                        st.azath_sealed_tiles.push_back(p);
                    }
                }
            }

            st.current_act = StoryAct::Victory;
            state.narrative.unlocked_ending = NarrativeSystem::evaluate_ending(reg, state, player, false);
            state.narrative.epilogue_modal_pending = true;
            state.audio.current_bgm = BgmTrack::DarujhistanNight;
            state.audio.emit_sfx(SfxEvent::QuestComplete);
            NarrativeSystem::record_event(
                state,
                state.narrative.active_pov,
                NarrativeSystem::get_ending_title(state.narrative.unlocked_ending),
                "阿扎斯之屋破土吞噬了贾格特暴君雷斯特，达鲁基斯坦迎来了属于本次抉择的终局。",
                out_logs
            );
            out_logs.push_back("*************************************************");
            out_logs.push_back("【神迹封印】苍白的树木与古老石屋自石板下悍然破土！");
            out_logs.push_back("漆黑的树根如巨蟒般死死绞住了贾格特暴君的身躯！");
            out_logs.push_back("雷斯特咆哮着被拖入阿扎斯之屋幽暗的虚空回廊！");
            out_logs.push_back("天空中漂浮城 (Moon's Spawn) 的巨影悄然掠过，黑剑归鞘。");
            out_logs.push_back("达鲁基斯坦仲夏夜狂欢节的蓝火重新绽放。焚桥者赢得了黎明！");
            out_logs.push_back("*************************************************");
        }
    }

private:
    static void spawn_jaghut_tyrant(Registry& reg, DarujhistanMap& map, WorldState& state) {
        (void)map;
        Entity boss = DataLoader::spawn_actor_from_json(
            reg, "assets/data/actors.json", "raest_tyrant", {11, 7}, ElevationLevel::Street
        );
        if (boss == NULL_ENTITY) {
            boss = reg.create_entity();
            reg.emplace<ActorComponent>(boss, ActorComponent{
                .name = "贾格特暴君·雷斯特 (Raest)",
                .faction = Faction::JaghutTyrantRaest,
                .hp = 350,
                .max_hp = 350,
                .is_alive = true,
                .actor_id = "raest_tyrant"
            });
            reg.emplace<PositionComponent>(boss, PositionComponent{
                .coord = {11, 7},
                .elevation = ElevationLevel::Street,
                .can_climb_roofs = false,
                .sector = SectorId::PhoenixInnQuarter
            });
            reg.emplace<TurnEnergyComponent>(boss, TurnEnergyComponent{.energy = 500, .speed = 900});
            reg.emplace<ReactionComponent>(boss, ReactionComponent{.reactions = 30});
            reg.emplace<MoraleComponent>(boss, MoraleComponent{.morale = 100, .bravery = 95});
            reg.emplace<AIComponent>(boss, AIComponent{
                .state = AIBehaviorState::Combat,
                .target_interest_pos = {10, 6},
                .sight_range = 10,
                .hearing_range = 12,
                .attack_range = 3,
                .attack_power = 48,
                .alert_meter = 100.0f,
                .patrol_waypoints = {{10, 6}}
            });
        } else {
            reg.get<PositionComponent>(boss).sector = SectorId::PhoenixInnQuarter;
            reg.get<TurnEnergyComponent>(boss).energy = 500;
            if (reg.has<AIComponent>(boss)) {
                auto& ai = reg.get<AIComponent>(boss);
                ai.state = AIBehaviorState::Combat;
                ai.target_interest_pos = {10, 6};
                ai.alert_meter = 100.0f;
            }
        }
        state.storyline.boss_raest_entity = boss;

        bool weakened = state.quests.raest_finnest_weakened;
        reg.emplace<JaghutTyrantComponent>(boss, JaghutTyrantComponent{
            .is_empowered = !weakened,
            .omtose_blizzard_timer = 0.0f,
            .frost_armor = weakened ? 60 : 100,
            .aura_radius = 4,
            .is_sealed_in_azath = false,
            .phase = BossPhase::Phase1_FrostBastion,
            .bulwark_cooldown = 0,
            .phase3_rift_opened = false
        });
    }
};

} // namespace Malazan
