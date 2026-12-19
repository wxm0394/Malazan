#pragma once
#include "Core/Types.hpp"
#include <string>
#include <unordered_map>
#include <vector>

namespace Malazan {

// 角色基础属性组件
struct ActorComponent {
    std::string name{"Unnamed"};
    Faction faction{Faction::NeutralCivilians};
    int32_t hp{100};
    int32_t max_hp{100};
    bool is_alive{true};
    std::string actor_id{}; // 规范化角色/模板 ID，供剧情、对话、掉落与渲染解耦译名
    int32_t death_turn{-1}; // 阵亡时的全局回合数（用于延迟尸体清理）

    // 仅用于兼容旧存档缺少 actor_id 字段时的回退推断
    static std::string infer_actor_id(const std::string& display_name) {
        if (display_name.find("Kalam") != std::string::npos || display_name.find("卡拉姆") != std::string::npos) return "kalam_mekhar";
        if (display_name.find("Quick") != std::string::npos || display_name.find("快班") != std::string::npos || display_name.find("快本") != std::string::npos) return "quick_ben";
        if (display_name.find("Fiddler") != std::string::npos || display_name.find("费德勒") != std::string::npos) return "fiddler";
        if (display_name.find("Kruppe") != std::string::npos || display_name.find("克鲁普") != std::string::npos) return "kruppe";
        if (display_name.find("Crokus") != std::string::npos || display_name.find("克罗库斯") != std::string::npos) return "crokus";
        if (display_name.find("Rake") != std::string::npos || display_name.find("雷克") != std::string::npos) return "anomander_rake";
        if (display_name.find("Vorcan") != std::string::npos || display_name.find("沃尔坎") != std::string::npos) return "vorcan";
        if (display_name.find("Baruk") != std::string::npos || display_name.find("巴鲁克") != std::string::npos) return "baruk";
        if (display_name.find("Lorn") != std::string::npos || display_name.find("洛恩") != std::string::npos) return "adjunct_lorn";
        if (display_name.find("Paran") != std::string::npos || display_name.find("帕兰") != std::string::npos) return "ganos_paran";
        if (display_name.find("Rallick") != std::string::npos || display_name.find("拉利克") != std::string::npos) return "rallick_nom";
        if (display_name.find("Apsalar") != std::string::npos || display_name.find("阿普萨拉") != std::string::npos) return "apsalar";
        if (display_name.find("Hound") != std::string::npos || display_name.find("暗影猎犬") != std::string::npos) return "shadow_hound";
        if (display_name.find("Raest") != std::string::npos || display_name.find("雷斯特") != std::string::npos) return "raest_tyrant";
        if (display_name.find("丘陵暗影斥候") != std::string::npos) return "hill_shadow_scout";
        return "";
    }

    void take_damage(int32_t amount, DamageType type) {
        (void)type;
        hp -= amount;
        if (hp <= 0) {
            hp = 0;
            is_alive = false;
        }
    }
};

// 位置与立体层级组件
struct PositionComponent {
    Vec2i coord{0, 0};
    ElevationLevel elevation{ElevationLevel::Street};
    bool can_climb_roofs{false}; // 能否攀爬屋檐并进行屋顶飞跃
    int32_t rooftop_jump_range{2}; // 屋顶间隙跳跃距离
    SectorId sector{SectorId::PhoenixInnQuarter}; // 实体所在大世界区块
};

// ToME 风格能量回合调度组件 (1000 Energy = 1 Turn)
struct TurnEnergyComponent {
    int32_t energy{0};
    int32_t speed{1000}; // 标准速度 1000，敏捷刺客可达 1300+，重甲士兵约 800

    [[nodiscard]] bool can_act() const { return energy >= 1000; }
    void consume(int32_t cost = 1000) { energy -= cost; }
};

// 沃伦引导组件（法门体系）
struct WarrenChannelerComponent {
    std::unordered_map<WarrenType, float> affinities; // 沃伦亲和力 (0~100)
    float current_stress{0.0f};                       // 当前法门压力
    float max_safe_stress{100.0f};                    // 安全负荷阈值
    float chaos_corruption{0.0f};                     // 混沌污染度

    [[nodiscard]] float get_affinity(WarrenType type) const {
        auto it = affinities.find(type);
        return it != affinities.end() ? it->second : 0.0f;
    }
};

// 潜行与刺客感知组件
struct StealthComponent {
    bool in_stealth{false};
    float stealth_power{60.0f}; // 隐匿值，对抗敌方侦测
    float noise_radius{0.0f};   // 产生的声波扩散范围（格数）
    int32_t stealth_turns{0};   // 剩余隐匿回合数（>0 时每回合递减，归零解除）
};

// 达鲁基斯坦环境：蓝火煤气管网节点
struct BlueFireNodeComponent {
    Vec2i coord{0, 0};
    float gas_pressure{100.0f}; // 管道气压
    bool is_lit{true};          // 是否处于点亮燃烧状态
    bool is_leaking{false};     // 是否已遭击穿泄漏
    int32_t blast_yield{65};    // 殉爆造成的范围杀伤力
    int32_t blast_radius{3};    // 爆炸波及半径
    SectorId sector{SectorId::PhoenixInnQuarter}; // 所属大世界区块（防止跨区殉爆）
    ElevationLevel elevation{ElevationLevel::Street}; // 所属高度层
};

// 莫兰斯炼金弹药组件（焚桥者特权装备）
struct MoranthMunitionComponent {
    std::unordered_map<MoranthMunitionType, uint32_t> ammo{
        {MoranthMunitionType::Sharper, 0},
        {MoranthMunitionType::Burner, 0},
        {MoranthMunitionType::Smoker, 0},
        {MoranthMunitionType::Quencher, 0}
    };

    [[nodiscard]] bool use(MoranthMunitionType type) {
        if (ammo[type] > 0) {
            ammo[type]--;
            return true;
        }
        return false;
    }
};

// OpenXcom 风格反应力组件（用于警戒伏击反应分数 = reactions * (energy / 1000)）
struct ReactionComponent {
    int32_t reactions{50};
};

// OpenXcom 风格士气与恐慌组件（独立于沃伦压力，驱动战斗心理、恐慌状态与勇气成长）
struct MoraleComponent {
    int32_t morale{100};         // 当前士气 (0 ~ 100)
    int32_t bravery{55};         // 勇气属性 (10 ~ 100)
    int32_t bravery_exp{0};      // 成功抵抗恐慌累积的勇气经验
    int32_t panicked_turns{0};   // 剩余恐慌回合数
};

// 高度优势战术修正
struct TacticalElevationComponent {
    float high_ground_dmg_bonus{0.35f}; // 屋顶攻击街面目标的伤害加成 (+35%)
    float low_ground_hit_penalty{0.25f}; // 街面反击屋顶时的命中惩罚 (-25%)
};

} // namespace Malazan
