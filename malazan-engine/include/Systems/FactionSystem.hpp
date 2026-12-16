#pragma once
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Components/Components.hpp"
#include "Components/FactionReputationComponent.hpp"
#include <vector>
#include <string>

namespace Malazan {

class FactionSystem {
public:
    // Phase 10: 多阵营敌对矩阵（支持达鲁吉斯坦多方遭遇战 AI 互殴）
    [[nodiscard]] static bool are_factions_hostile(Faction a, Faction b) {
        if (a == b) return false;
        if (a == Faction::NeutralCivilians || b == Faction::NeutralCivilians) return false;

        // 贾格特暴君与混沌虚空恶魔与所有其他阵营敌对
        if (a == Faction::JaghutTyrantRaest || b == Faction::JaghutTyrantRaest) return true;
        if (a == Faction::ChaosVoidDemons || b == Faction::ChaosVoidDemons) return true;

        // 帝国爪牙与焚桥者、凤凰客栈、刺客公会、暗影王座、提斯·安迪尔均敌对
        if (a == Faction::ImperialClaw || b == Faction::ImperialClaw) {
            Faction other = (a == Faction::ImperialClaw) ? b : a;
            return other == Faction::Bridgeburners ||
                   other == Faction::PhoenixInnCircle ||
                   other == Faction::CityAssassinsGuild ||
                   other == Faction::ShadowThrone ||
                   other == Faction::TisteAndii;
        }

        // 暗影王座（猎犬/暗影刺客）与刺客公会、焚桥者、凤凰客栈敌对
        if (a == Faction::ShadowThrone || b == Faction::ShadowThrone) {
            Faction other = (a == Faction::ShadowThrone) ? b : a;
            return other == Faction::CityAssassinsGuild ||
                   other == Faction::Bridgeburners ||
                   other == Faction::PhoenixInnCircle;
        }

        // 泰兰·伊玛斯主要针对贾格特暴君与暗影/帝国渗透者
        if (a == Faction::TlanImass || b == Faction::TlanImass) {
            Faction other = (a == Faction::TlanImass) ? b : a;
            return other == Faction::JaghutTyrantRaest || other == Faction::ImperialClaw || other == Faction::Bridgeburners;
        }

        return false;
    }

    static void on_kill(
        Entity killer,
        Entity victim,
        Registry& reg,
        std::vector<std::string>& out_logs
    ) {
        if (!reg.has<ActorComponent>(victim)) return;
        auto& vic_actor = reg.get<ActorComponent>(victim);

        if (!reg.has<FactionReputationComponent>(killer)) return;
        auto& rep = reg.get<FactionReputationComponent>(killer);

        if (vic_actor.faction == Faction::ImperialClaw) {
            rep.modify(Faction::PhoenixInnCircle, 15);
            rep.modify(Faction::CityAssassinsGuild, 25);
            rep.modify(Faction::Bridgeburners, 5);

            out_logs.push_back("【阵营声望变动】剿灭帝国爪牙！刺客公会声望 +25 ("
                               + std::to_string(rep.get(Faction::CityAssassinsGuild)) + ") | 凤凰客栈 +15 ("
                               + std::to_string(rep.get(Faction::PhoenixInnCircle)) + ")");
        } else if (vic_actor.faction == Faction::ShadowThrone) {
            rep.modify(Faction::PhoenixInnCircle, 10);
            rep.modify(Faction::Bridgeburners, 10);
            out_logs.push_back("【阵营声望变动】击退暗影王座爪牙！焚桥者声望 +10 | 凤凰客栈 +10");
        } else if (vic_actor.faction == Faction::NeutralCivilians) {
            rep.modify(Faction::NeutralCivilians, -50);
            rep.modify(Faction::CityAssassinsGuild, -15);
            out_logs.push_back("【通缉警戒!】达鲁基斯坦平民遇害！城防军与市民声望骤降 -50！");
        } else if (vic_actor.faction == Faction::CityAssassinsGuild) {
            rep.modify(Faction::CityAssassinsGuild, -60);
            out_logs.push_back("【血仇缔结!】沃尔坎公会成员遇害！公会声望暴跌 -60，已成死仇！");
        }
    }
};

} // namespace Malazan
