#pragma once
#include "Core/ECS.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include "Components/AIComponent.hpp"
#include "Components/InventoryComponent.hpp"
#include "Systems/FactionSystem.hpp"
#include "Systems/LootSystem.hpp"
#include "Systems/VfxSystem.hpp"
#include <string>
#include <vector>

namespace Malazan {

class SkirmishSystem {
public:
    static SkirmishRecord* find_skirmish(WorldState& state, SkirmishId id) {
        for (auto& sk : state.skirmishes.skirmishes) {
            if (sk.id == id) return &sk;
        }
        return nullptr;
    }

    static SkirmishRecord* find_skirmish_for_sector(WorldState& state, SectorId sector) {
        for (auto& sk : state.skirmishes.skirmishes) {
            if (sk.sector == sector) return &sk;
        }
        return nullptr;
    }

    // 启动指定达鲁基斯坦多回合阵营遭遇战（生成第 1 波交战双方）
    static bool trigger_skirmish(
        SkirmishId id,
        Registry& reg,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        auto* sk = find_skirmish(state, id);
        if (!sk || sk->started) return false;

        sk->started = true;
        sk->resolved = false;
        sk->current_wave = 1;
        sk->turns_elapsed = 0;

        out_logs.push_back("========================================================================");
        out_logs.push_back("  【达鲁基斯坦多回合阵营遭遇战爆发】" + sk->title + " (第 1/" + std::to_string(sk->max_waves) + " 波)");
        out_logs.push_back("========================================================================");

        spawn_wave(*sk, 1, reg, out_logs);
        VfxSystem::spawn_floating_text(state, sk->sector, {10, 10}, ElevationLevel::Street,
                                       "遭遇战爆发! 第 1/3 波", 255, 110, 80, 1.8f);
        state.audio.emit_sfx(SfxEvent::BossRoar);
        return true;
    }

    // 每回合推进所有活跃遭遇战：按回合刷出增援波次并判定胜负结算
    static void advance_skirmishes(
        Registry& reg,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        for (auto& sk : state.skirmishes.skirmishes) {
            if (!sk.started || sk.resolved) continue;

            sk.turns_elapsed++;

            // 第 2 回合刷出第 2 波增援，第 4 回合刷出第 3 波精锐增援
            if (sk.current_wave == 1 && sk.turns_elapsed >= 2) {
                sk.current_wave = 2;
                out_logs.push_back("【遭遇战增援】" + sk.title + " 第 2/3 波援军抵达战场！");
                spawn_wave(sk, 2, reg, out_logs);
                VfxSystem::spawn_floating_text(state, sk.sector, {10, 10}, ElevationLevel::Street,
                                               "第 2/3 波援军抵达!", 255, 190, 70, 1.6f);
            } else if (sk.current_wave == 2 && sk.turns_elapsed >= 4) {
                sk.current_wave = 3;
                out_logs.push_back("【遭遇战决战波】" + sk.title + " 第 3/3 波精锐小队投入激战！");
                spawn_wave(sk, 3, reg, out_logs);
                VfxSystem::spawn_floating_text(state, sk.sector, {10, 10}, ElevationLevel::Street,
                                               "第 3/3 波决战精锐!", 255, 75, 75, 1.8f);
            }

            // 统计该区块两大主要敌对阵营存活数
            auto [fac_a, fac_b] = primary_factions(sk.id);
            int32_t alive_a = 0;
            int32_t alive_b = 0;

            for (auto [ent, actor, pos] : reg.view<ActorComponent, PositionComponent>()) {
                (void)ent;
                if (!actor.is_alive || pos.sector != sk.sector) continue;
                if (!reg.has<AIComponent>(ent)) continue;
                if (actor.faction == fac_a) alive_a++;
                else if (actor.faction == fac_b) alive_b++;
            }

            // 全部波次出完且一方全灭，或达到最大持续回合上限时结算
            if (sk.current_wave >= sk.max_waves && (alive_a == 0 || alive_b == 0 || sk.turns_elapsed >= 10)) {
                sk.resolved = true;
                if (alive_a > alive_b) {
                    sk.victor_summary = faction_label(fac_a) + " 夺得战区控制权";
                } else if (alive_b > alive_a) {
                    sk.victor_summary = faction_label(fac_b) + " 击溃对手";
                } else {
                    sk.victor_summary = "双方两败俱伤，各自撤回暗影";
                }

                out_logs.push_back("【遭遇战落幕】" + sk.title + " 结束：" + sk.victor_summary +
                                   " (历时 " + std::to_string(sk.turns_elapsed) + " 回合)");

                // 战场额外掉落一份战利品宝箱在中心交火区
                Item reward = (sk.id == SkirmishId::RooftopGuildAmbush)
                    ? ItemFactory::create_guild_night_cloak()
                    : ((sk.id == SkirmishId::EstateClawPurge)
                        ? ItemFactory::create_moranth_carapace_vest()
                        : ItemFactory::create_hound_shadow_fang());
                LootSystem::apply_affix(reward, ItemAffix::TisteNightforged);

                GroundLoot chest{
                    .drop_id = state.loot.next_drop_id++,
                    .sector = sk.sector,
                    .coord = {10, 10},
                    .elevation = ElevationLevel::Street,
                    .item = std::move(reward),
                    .source_name = sk.title + " 战场遗落军械"
                };
                state.loot.total_drops_generated++;
                state.loot.ground_drops.push_back(std::move(chest));
                state.audio.emit_sfx(SfxEvent::QuestComplete);
            }
        }
    }

    static std::string get_skirmish_summary(const WorldState& state) {
        int32_t active = 0, resolved = 0;
        for (const auto& sk : state.skirmishes.skirmishes) {
            if (sk.resolved) resolved++;
            else if (sk.started) active++;
        }
        return "遭遇战: 进行中 " + std::to_string(active) + " | 已结算 " +
               std::to_string(resolved) + "/" + std::to_string(state.skirmishes.skirmishes.size());
    }

private:
    static std::pair<Faction, Faction> primary_factions(SkirmishId id) {
        switch (id) {
            case SkirmishId::RooftopGuildAmbush:
                return {Faction::CityAssassinsGuild, Faction::ImperialClaw};
            case SkirmishId::EstateClawPurge:
                return {Faction::PhoenixInnCircle, Faction::ImperialClaw};
            case SkirmishId::LakeAzurThreeWay:
            default:
                return {Faction::ImperialClaw, Faction::ShadowThrone};
        }
    }

    static std::string faction_label(Faction f) {
        switch (f) {
            case Faction::CityAssassinsGuild: return "达鲁基斯坦刺客公会";
            case Faction::ImperialClaw:       return "帝国爪牙";
            case Faction::PhoenixInnCircle:   return "凤凰客栈守卫圈";
            case Faction::ShadowThrone:       return "暗影王座";
            case Faction::Bridgeburners:      return "焚桥者";
            default:                          return "未知阵营";
        }
    }

    static Entity spawn_combatant(
        Registry& reg,
        const std::string& name,
        Faction faction,
        SectorId sector,
        Vec2i coord,
        ElevationLevel elev,
        int32_t hp,
        int32_t speed,
        int32_t attack_range = 2
    ) {
        Entity e = reg.create_entity();
        PositionComponent pc;
        pc.coord = coord;
        pc.elevation = elev;
        pc.can_climb_roofs = true;
        pc.sector = sector;
        reg.emplace<PositionComponent>(e, pc);

        ActorComponent ac;
        ac.name = name;
        ac.faction = faction;
        ac.hp = hp;
        ac.max_hp = hp;
        ac.is_alive = true;
        reg.emplace<ActorComponent>(e, std::move(ac));

        reg.emplace<TurnEnergyComponent>(e, TurnEnergyComponent{1000, speed});
        reg.emplace<ReactionComponent>(e, ReactionComponent{.reactions = 55});
        reg.emplace<MoraleComponent>(e, MoraleComponent{.morale = 100, .bravery = 60});

        AIComponent ai;
        ai.state = AIBehaviorState::Combat;
        ai.sight_range = 10;
        ai.hearing_range = 8;
        ai.attack_range = attack_range;
        ai.skill_cooldown = 0;
        reg.emplace<AIComponent>(e, std::move(ai));
        return e;
    }

    static void spawn_wave(
        const SkirmishRecord& sk,
        int32_t wave,
        Registry& reg,
        std::vector<std::string>& out_logs
    ) {
        if (sk.id == SkirmishId::RooftopGuildAmbush) {
            spawn_combatant(reg, "沃尔坎公会暗刃·第" + std::to_string(wave) + "队",
                            Faction::CityAssassinsGuild, sk.sector,
                            {8, static_cast<int32_t>(8 + wave)}, ElevationLevel::Street,
                            65 + wave * 10, 1200, 2);
            spawn_combatant(reg, "帝国爪牙夜袭手·第" + std::to_string(wave) + "队",
                            Faction::ImperialClaw, sk.sector,
                            {10, static_cast<int32_t>(8 + wave)}, ElevationLevel::Street,
                            60 + wave * 10, 1150, 2);
            out_logs.push_back("  -> 凤凰街区涌入刺客公会暗刃与帝国爪牙夜袭手，双方展开近距离巷战！");
        } else if (sk.id == SkirmishId::EstateClawPurge) {
            spawn_combatant(reg, "巴鲁克炼金卫士·第" + std::to_string(wave) + "队",
                            Faction::PhoenixInnCircle, sk.sector,
                            {7, static_cast<int32_t>(9 + wave)}, ElevationLevel::Street,
                            70 + wave * 10, 1050, 2);
            spawn_combatant(reg, "帝国爪牙清剿手·第" + std::to_string(wave) + "队",
                            Faction::ImperialClaw, sk.sector,
                            {9, static_cast<int32_t>(9 + wave)}, ElevationLevel::Street,
                            65 + wave * 10, 1150, 2);
            out_logs.push_back("  -> 西蒙迪庄园庭院爆发冲突：炼金卫士与帝国爪牙迎面死斗！");
        } else {
            spawn_combatant(reg, "帝国爪牙先遣队·第" + std::to_string(wave) + "波",
                            Faction::ImperialClaw, sk.sector,
                            {9, static_cast<int32_t>(9 + wave)}, ElevationLevel::Street,
                            65 + wave * 10, 1150, 2);
            spawn_combatant(reg, "暗影王座猎手·第" + std::to_string(wave) + "波",
                            Faction::ShadowThrone, sk.sector,
                            {11, static_cast<int32_t>(9 + wave)}, ElevationLevel::Street,
                            70 + wave * 12, 1250, 2);
            out_logs.push_back("  -> 蓝湖畔夜雾翻涌：帝国爪牙与暗影王座猎手爆发三方混战！");
        }
    }
};

} // namespace Malazan
