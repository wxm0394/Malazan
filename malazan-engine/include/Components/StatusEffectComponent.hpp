#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace Malazan {

enum class StatusEffectType : uint8_t {
    Burning = 0,          // 特拉斯/蓝火灼烧：每回合持续火焰伤害，可引爆周边煤气
    Poisoned = 1,         // 暗影淬毒：每回合持续穿刺伤害并降低速度
    Chilled = 2,          // 贾格特严寒：大幅降低速度与输出伤害
    Bleeding = 3,         // 重创流血：每回合无视护甲持续流血
    OtataralSilenced = 4, // 奥塔拉尔禁魔：封锁沃伦法术与魔法技能
    Stunned = 5           // 莫兰斯震荡眩晕：跳过下一行动回合
};

inline std::string status_effect_to_string(StatusEffectType t) {
    switch (t) {
        case StatusEffectType::Burning:          return "灼烧";
        case StatusEffectType::Poisoned:         return "淬毒";
        case StatusEffectType::Chilled:          return "严寒";
        case StatusEffectType::Bleeding:         return "流血";
        case StatusEffectType::OtataralSilenced: return "奥塔拉尔禁魔";
        case StatusEffectType::Stunned:          return "眩晕";
        default:                                 return "未知异常";
    }
}

struct StatusEffectInstance {
    StatusEffectType type{StatusEffectType::Burning};
    int32_t remaining_turns{2};
    int32_t potency{10};
};

struct StatusEffectComponent {
    std::vector<StatusEffectInstance> effects;

    void apply(StatusEffectType type, int32_t turns, int32_t potency) {
        for (auto& e : effects) {
            if (e.type == type) {
                e.remaining_turns = std::max(e.remaining_turns, turns);
                e.potency = std::max(e.potency, potency);
                return;
            }
        }
        effects.push_back(StatusEffectInstance{
            .type = type,
            .remaining_turns = turns,
            .potency = potency
        });
    }

    [[nodiscard]] bool has(StatusEffectType type) const {
        for (const auto& e : effects) {
            if (e.type == type && e.remaining_turns > 0) return true;
        }
        return false;
    }

    void remove(StatusEffectType type) {
        effects.erase(
            std::remove_if(effects.begin(), effects.end(),
                           [type](const StatusEffectInstance& e) { return e.type == type; }),
            effects.end()
        );
    }

    [[nodiscard]] int32_t get_speed_penalty() const {
        int32_t pen = 0;
        if (has(StatusEffectType::Poisoned)) pen += 20;
        if (has(StatusEffectType::Chilled))  pen += 35;
        return pen;
    }

    [[nodiscard]] float get_outgoing_damage_mult() const {
        float mult = 1.0f;
        if (has(StatusEffectType::Chilled)) mult *= 0.75f;
        return mult;
    }

    [[nodiscard]] std::string summary_string() const {
        if (effects.empty()) return "正常";
        std::string s;
        for (size_t i = 0; i < effects.size(); ++i) {
            if (i > 0) s += " / ";
            s += status_effect_to_string(effects[i].type) + "(" + std::to_string(effects[i].remaining_turns) + ")";
        }
        return s;
    }
};

} // namespace Malazan
