#pragma once
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include "Components/AIComponent.hpp"
#include "Components/BossComponent.hpp"
#include "Components/InventoryComponent.hpp"
#include "Components/FactionReputationComponent.hpp"
#include "Items/Item.hpp"
#include "World/WorldSector.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace Malazan {

class SideQuestSystem {
public:
    static SideQuestRecord* find_quest(WorldState& state, SideQuestId id) {
        for (auto& q : state.quests.quests) {
            if (q.id == id) return &q;
        }
        return nullptr;
    }

    static const SideQuestRecord* find_quest(const WorldState& state, SideQuestId id) {
        for (const auto& q : state.quests.quests) {
            if (q.id == id) return &q;
        }
        return nullptr;
    }

    static std::string get_active_quest_summary(const WorldState& state) {
        size_t active_cnt = 0;
        size_t done_cnt = 0;
        std::string first_active;
        for (const auto& q : state.quests.quests) {
            if (q.status == QuestStatus::Completed) {
                done_cnt++;
            } else if (q.status == QuestStatus::Active) {
                active_cnt++;
                if (first_active.empty()) {
                    first_active = q.title + " (" + std::to_string(q.progress) + "/" + std::to_string(q.required) + ")";
                }
            }
        }
        if (!first_active.empty()) {
            return "[支线 " + std::to_string(done_cnt) + "/" + std::to_string(state.quests.quests.size()) + "] " + first_active;
        }
        if (done_cnt == state.quests.quests.size()) {
            return "[支线全清] 达鲁基斯坦全部跨区支线已完成 (" + std::to_string(done_cnt) + "/" + std::to_string(state.quests.quests.size()) + ")";
        }
        return "[支线 " + std::to_string(done_cnt) + "/" + std::to_string(state.quests.quests.size()) + "] 探索三大区块或与雷克交谈触发";
    }

    // 跨区块动态事件触发器：玩家进入新区块时调用
    static void on_sector_entered(
        SectorId sector,
        Registry& reg,
        WorldState& state,
        Entity player,
        std::vector<std::string>& out_logs
    ) {
        (void)player;
        // 同步切换对应区块 BGM（非 Boss 战状态）
        if (state.storyline.current_act == StoryAct::Act1_Infiltration || state.storyline.current_act == StoryAct::Victory) {
            if (sector == SectorId::PhoenixInnQuarter) {
                state.audio.current_bgm = BgmTrack::DarujhistanNight;
            } else if (sector == SectorId::DarujhistanCatacombs) {
                state.audio.current_bgm = BgmTrack::CatacombDepths;
            } else if (sector == SectorId::GadrobiHillsBarrow) {
                state.audio.current_bgm = BgmTrack::BarrowOmen;
            }
        }
        state.audio.emit_sfx(SfxEvent::PortalShift);

        // 事件 1：首次踏入达鲁基斯坦古墓 -> 激活《古墓蓝火暗管排查》
        if (sector == SectorId::DarujhistanCatacombs && !state.quests.catacombs_entered) {
            state.quests.catacombs_entered = true;
            if (auto* q = find_quest(state, SideQuestId::CatacombGasSabotage); q && q->status == QuestStatus::Locked) {
                q->status = QuestStatus::Active;
                out_logs.push_back("=================================================================");
                out_logs.push_back("【跨区事件触发】古墓深处传来高压蓝火煤气的尖锐嘶鸣！");
                out_logs.push_back("【支线接取】《" + q->title + "》: " + q->objective);
                out_logs.push_back("=================================================================");
            }
        }

        // 事件 2：首次踏入加德罗比丘陵墓冢 -> 激活《加德罗比丘陵·精力果共鸣》并动态生成精力果祭坛与伏兵
        if (sector == SectorId::GadrobiHillsBarrow && !state.quests.barrow_entered) {
            state.quests.barrow_entered = true;
            if (auto* q = find_quest(state, SideQuestId::BarrowFinnestEcho); q && q->status == QuestStatus::Locked) {
                q->status = QuestStatus::Active;
                out_logs.push_back("=================================================================");
                out_logs.push_back("【跨区事件触发】加德罗比丘陵的古墓冢寒风呼啸，地底传来精力果 (Finnest) 的脉动！");
                out_logs.push_back("【支线接取】《" + q->title + "》: " + q->objective);
                out_logs.push_back("=================================================================");
            }

            if (!state.quests.barrow_ambush_spawned) {
                state.quests.barrow_ambush_spawned = true;

                // 动态生成精力果祭坛遗物实体
                Entity relic = reg.create_entity();
                reg.emplace<PositionComponent>(relic, PositionComponent{
                    .coord = {10, 10},
                    .elevation = ElevationLevel::Underground,
                    .can_climb_roofs = false,
                    .rooftop_jump_range = 0,
                    .sector = SectorId::GadrobiHillsBarrow
                });
                reg.emplace<FinnestRelicComponent>(relic, FinnestRelicComponent{
                    .current_coord = {10, 10},
                    .is_unsealed = false,
                    .chaotic_attraction = 100.0f
                });

                // 动态生成加德罗比丘陵墓冢守卫伏兵
                Entity scout = reg.create_entity();
                reg.emplace<ActorComponent>(scout, ActorComponent{
                    .name = "丘陵暗影斥候 (Barrow Claw Scout)",
                    .faction = Faction::ImperialClaw,
                    .hp = 95,
                    .max_hp = 95,
                    .is_alive = true
                });
                reg.emplace<PositionComponent>(scout, PositionComponent{
                    .coord = {10, 12},
                    .elevation = ElevationLevel::Underground,
                    .can_climb_roofs = false,
                    .rooftop_jump_range = 1,
                    .sector = SectorId::GadrobiHillsBarrow
                });
                reg.emplace<TurnEnergyComponent>(scout, TurnEnergyComponent{
                    .energy = 0,
                    .speed = 1150
                });
                reg.emplace<AIComponent>(scout, AIComponent{
                    .state = AIBehaviorState::Combat,
                    .target_interest_pos = {10, 14},
                    .sight_range = 7,
                    .hearing_range = 9,
                    .attack_range = 2,
                    .attack_power = 26,
                    .alert_meter = 100.0f,
                    .patrol_waypoints = {{10, 10}, {10, 12}},
                    .current_waypoint_idx = 0,
                    .skill_cooldown = 0
                });
                out_logs.push_back(">>> 【丘陵伏击】一名潜伏在墓冢暗道的【丘陵暗影斥候】现身拦截！");
            }
        }
    }

    // 每回合检查并结算跨区块支线进度与奖励
    static void update_quests(
        Registry& reg,
        WorldState& state,
        Entity player,
        std::vector<std::string>& out_logs
    ) {
        if (player == NULL_ENTITY || !reg.has<PositionComponent>(player) || !reg.has<ActorComponent>(player)) {
            return;
        }
        const auto& p_pos = reg.get<PositionComponent>(player);

        // 1. 支线一：《古墓蓝火暗管排查》
        if (auto* q1 = find_quest(state, SideQuestId::CatacombGasSabotage); q1 && q1->status == QuestStatus::Active) {
            if (p_pos.sector == SectorId::DarujhistanCatacombs && p_pos.coord.manhattan_dist({10, 10}) <= 2) {
                q1->progress = q1->required;
                q1->status = QuestStatus::Completed;
                state.warren.azath_house_alertness = std::max(0.0f, state.warren.azath_house_alertness - 10.0f);
                if (reg.has<FactionReputationComponent>(player)) {
                    reg.get<FactionReputationComponent>(player).modify(Faction::PhoenixInnCircle, 25);
                }
                if (reg.has<InventoryComponent>(player)) {
                    reg.get<InventoryComponent>(player).add_item(ItemFactory::create_moranth_burner());
                    reg.get<InventoryComponent>(player).add_item(ItemFactory::create_denul_draught());
                }
                state.audio.emit_sfx(SfxEvent::QuestComplete);
                out_logs.push_back("=================================================================");
                out_logs.push_back("【支线完成】《" + q1->title + "》！");
                out_logs.push_back("卡拉姆封堵了古墓破损的蓝火煤气主阀！阿扎斯警觉度 -10%，凤凰客栈声望 +25！");
                out_logs.push_back("获得奖励：【莫兰斯燃烧弹】与【德努尔愈合合剂】已放入行囊。");
                out_logs.push_back("=================================================================");
            }
        }

        // 2. 支线二：《加德罗比丘陵·精力果共鸣》
        if (auto* q2 = find_quest(state, SideQuestId::BarrowFinnestEcho); q2 && q2->status == QuestStatus::Active) {
            if (p_pos.sector == SectorId::GadrobiHillsBarrow && p_pos.coord.manhattan_dist({10, 10}) <= 2) {
                q2->progress = q2->required;
                q2->status = QuestStatus::Completed;
                state.quests.raest_finnest_weakened = true;

                // 若暴君雷斯特已出场，立即削弱其 40 点坚冰护甲
                Entity boss = state.storyline.boss_raest_entity;
                if (boss != NULL_ENTITY && reg.has<JaghutTyrantComponent>(boss)) {
                    auto& jt = reg.get<JaghutTyrantComponent>(boss);
                    jt.is_empowered = false;
                    jt.frost_armor = std::max(0, jt.frost_armor - 40);
                }
                for (auto [ent, relic] : reg.view<FinnestRelicComponent>()) {
                    (void)ent;
                    relic.is_unsealed = true;
                    relic.chaotic_attraction = 20.0f;
                }
                if (reg.has<InventoryComponent>(player)) {
                    reg.get<InventoryComponent>(player).add_item(ItemFactory::create_blue_fire_residue(2));
                    reg.get<InventoryComponent>(player).add_item(ItemFactory::create_sulfur_crystal(2));
                }
                state.audio.emit_sfx(SfxEvent::QuestComplete);
                out_logs.push_back("=================================================================");
                out_logs.push_back("【支线完成】《" + q2->title + "》！");
                out_logs.push_back("卡拉姆以奥塔拉尔碎屑扰乱了精力果地脉共鸣！雷斯特坚冰护甲被永久削弱 40 点！");
                out_logs.push_back("获得奖励：蓝火残渣 x2、高纯度硫磺晶体 x2。");
                out_logs.push_back("=================================================================");
            }
        }

        // 3. 支线三：《漂浮城暗影契约》（靠近雷克接取，击杀任意帝国爪牙或虚空恶魔完成）
        if (auto* q3 = find_quest(state, SideQuestId::MoonSpawnWhisper); q3 && q3->status != QuestStatus::Completed) {
            if (q3->status == QuestStatus::Locked && p_pos.sector == SectorId::PhoenixInnQuarter) {
                for (auto [ent, pos, actor] : reg.view<PositionComponent, ActorComponent>()) {
                    (void)ent;
                    if (actor.faction == Faction::TisteAndii && pos.sector == p_pos.sector &&
                        pos.coord.manhattan_dist(p_pos.coord) <= 2) {
                        q3->status = QuestStatus::Active;
                        out_logs.push_back("=================================================================");
                        out_logs.push_back("【跨区支线接取】阿诺曼德·雷克垂目望向暗巷：“清除渗透此城的爪牙或虚空渣滓。”");
                        out_logs.push_back("【支线】《" + q3->title + "》: " + q3->objective);
                        out_logs.push_back("=================================================================");
                        break;
                    }
                }
            }
            if (q3->status == QuestStatus::Active) {
                bool enemy_slain = false;
                for (auto [ent, actor] : reg.view<ActorComponent>()) {
                    (void)ent;
                    if (!actor.is_alive &&
                        (actor.faction == Faction::ImperialClaw || actor.faction == Faction::ChaosVoidDemons)) {
                        enemy_slain = true;
                        break;
                    }
                }
                if (enemy_slain) {
                    q3->progress = q3->required;
                    q3->status = QuestStatus::Completed;
                    if (reg.has<FactionReputationComponent>(player)) {
                        reg.get<FactionReputationComponent>(player).modify(Faction::TisteAndii, 30);
                    }
                    auto& p_act = reg.get<ActorComponent>(player);
                    p_act.max_hp += 20;
                    p_act.hp = std::min(p_act.max_hp, p_act.hp + 30);
                    state.rifts.local_planar_stress = std::max(0.0f, state.rifts.local_planar_stress - 30.0f);
                    state.audio.emit_sfx(SfxEvent::QuestComplete);
                    out_logs.push_back("=================================================================");
                    out_logs.push_back("【支线完成】《" + q3->title + "》！");
                    out_logs.push_back("提斯·安迪尔之主认可了破桥军的决意！TisteAndii 声望 +30，生命上限 +20，空间应力 -30！");
                    out_logs.push_back("=================================================================");
                }
            }
        }
    }
};

} // namespace Malazan
