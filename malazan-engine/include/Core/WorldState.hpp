#pragma once
#include "Core/Types.hpp"
#include "Core/ECS.hpp"
#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace Malazan {

// ============================================================================
// 1. 主线剧情状态 (StorylineState)
// ============================================================================
enum class StoryAct : uint8_t {
    Act1_Infiltration,     // 第一幕：暗影潜伏·凤凰客栈保卫战
    Act2_TyrantAwakening,  // 第二幕：太古严霜·贾格特暴君降临
    Act3_AzathConvergence, // 第三幕：万神汇聚·阿扎斯破土永恒封印
    Victory                // 主线通关：达鲁基斯坦和平与破桥军的新纪元
};

struct StorylineState {
    StoryAct current_act{StoryAct::Act1_Infiltration};
    int32_t claws_eliminated{0};
    int32_t claws_required{1};
    Entity boss_raest_entity{NULL_ENTITY};
};

// ============================================================================
// 2. 龙之塔罗牌状态 (DeckState)
// ============================================================================
enum class DeckHouse : uint8_t {
    HighHouseDark,   // 高阶暗之殿 (Rake, Mother Dark)
    HighHouseShadow, // 高阶暗影之殿 (Shadowthrone, Cotillion)
    HighHouseDeath,  // 高阶死亡之殿 (Hood)
    HighHouseLife,   // 高阶生命之殿 (Burn, Queen of Life)
    HouseOfChains,   // 锁链之殿 (Crippled God)
    UnalignedOponn   // 无派系·双子运神奥彭 (The Spinner & The Push)
};

struct TarotCard {
    std::string title;
    DeckHouse house{DeckHouse::HighHouseLife};
    std::string patron_name;
    std::string omen_description;

    float warren_power_mult{1.0f};
    float stealth_mult{1.0f};
    float oponn_gamble_chance{0.0f};
    float backfire_mult{1.0f};
    float moranth_blast_mult{1.0f};
};

struct DeckState {
    TarotCard active_card{
        .title = "沉睡地母 (The Sleeping Mother)",
        .house = DeckHouse::HighHouseLife,
        .patron_name = "伯恩 (Burn)",
        .omen_description = "大地尚在沉眠，万物法门维系在平衡之中。",
        .warren_power_mult = 1.0f,
        .stealth_mult = 1.0f,
        .oponn_gamble_chance = 0.0f,
        .backfire_mult = 1.0f,
        .moranth_blast_mult = 1.0f
    };

    std::vector<TarotCard> deck = default_deck();
    std::mt19937 rng{1337};

    static std::vector<TarotCard> default_deck() {
        return {
            {
                .title = "暗之骑士 (Knight of Dark)",
                .house = DeckHouse::HighHouseDark,
                .patron_name = "安诺曼德·拉克 (Anomander Rake)",
                .omen_description = "黑剑龙影笼罩达鲁基斯坦上空。暗界与死界法术威能大幅跃升！",
                .warren_power_mult = 1.6f,
                .stealth_mult = 1.2f,
                .oponn_gamble_chance = 0.0f,
                .backfire_mult = 0.8f,
                .moranth_blast_mult = 1.0f
            },
            {
                .title = "暗影绳索 (The Rope - Assassin)",
                .house = DeckHouse::HighHouseShadow,
                .patron_name = "考狄利安 (Cotillion)",
                .omen_description = "影之刺客漫步于斜瓦之上。屋顶潜行与近战背刺伤害提升 100%！",
                .warren_power_mult = 1.0f,
                .stealth_mult = 2.0f,
                .oponn_gamble_chance = 0.0f,
                .backfire_mult = 1.0f,
                .moranth_blast_mult = 1.3f
            },
            {
                .title = "双子运神·纺车 (The Spinner)",
                .house = DeckHouse::UnalignedOponn,
                .patron_name = "奥彭 (Oponn)",
                .omen_description = "命运硬币正在旋转。任何攻击均有 50% 造成毁灭性暴击，或反弹自身！",
                .warren_power_mult = 1.2f,
                .stealth_mult = 1.0f,
                .oponn_gamble_chance = 0.5f,
                .backfire_mult = 2.0f,
                .moranth_blast_mult = 1.5f
            },
            {
                .title = "死之主神 (Lord of Death)",
                .house = DeckHouse::HighHouseDeath,
                .patron_name = "胡德 (Hood)",
                .omen_description = "死神之冠降临达鲁基斯坦。生机被抽离，治愈法门被完全压制。",
                .warren_power_mult = 1.3f,
                .stealth_mult = 0.8f,
                .oponn_gamble_chance = 0.0f,
                .backfire_mult = 1.5f,
                .moranth_blast_mult = 1.0f
            },
            {
                .title = "跛脚神之残渣 (The Crippled God)",
                .house = DeckHouse::HouseOfChains,
                .patron_name = "锁链之主",
                .omen_description = "异界毒素渗透地脉！施法极易产生混沌撕裂与剧毒异化。",
                .warren_power_mult = 0.9f,
                .stealth_mult = 0.7f,
                .oponn_gamble_chance = 0.25f,
                .backfire_mult = 3.0f,
                .moranth_blast_mult = 0.8f
            }
        };
    }
};

// ============================================================================
// 3. 回合与时间片状态 (TurnState)
// ============================================================================
struct TurnState {
    uint64_t global_tick_count{0};
};

// ============================================================================
// 4. 沃伦与地脉状态 (WarrenState)
// ============================================================================
struct WarrenState {
    float azath_house_alertness{0.0f}; // 达鲁基斯坦地底阿扎斯之屋沉睡/苏醒指数 (0~100)
    std::mt19937 rng{42};
};

// ============================================================================
// 5. 沃伦维度裂隙状态 (WarrenRiftState)
// ============================================================================
enum class RiftType : uint8_t {
    ChaosDistortion,   // 混沌裂隙：空间引力撕裂，扭曲现实，释放深渊恶魔
    KuraldGalainDark,  // 库拉尔德·加兰太古纯暗：漆黑如夜，压制非暗夜阵营视野与心智
    TellannElderFire   // 提兰太古荒火：金色烈焰翻涌，引燃地脉蓝火煤气，重塑不朽白骨
};

using WarrenRiftType = RiftType;

struct WarrenRift {
    Vec2i pos{0, 0};
    ElevationLevel elev{ElevationLevel::Street};
    Vec2i coord{0, 0};
    ElevationLevel elevation{ElevationLevel::Street};
    RiftType type{RiftType::ChaosDistortion};
    float instability{100.0f};
    int32_t danger_radius{2};
    bool demon_spawned{false};
    bool is_open{true};
};

struct WarrenRiftState {
    std::vector<WarrenRift> active_rifts;
    float local_planar_stress{0.0f};
};

// ============================================================================
// 6. 小队工兵地雷状态 (SquadTacticsState)
// ============================================================================
struct SapperMine {
    Vec2i pos{0, 0};
    ElevationLevel elev{ElevationLevel::Street};
    Vec2i coord{0, 0};
    ElevationLevel elevation{ElevationLevel::Street};
    int32_t damage{125};
    int32_t trigger_dist{1};
    Faction placed_by{Faction::Bridgeburners};
    bool is_armed{true};
};

struct SquadTacticsState {
    std::vector<SapperMine> deployed_mines;
};

// ============================================================================
// 7. 环境灾害状态 (HazardState)
// ============================================================================
struct GasCloud {
    Vec2i pos{0, 0};
    ElevationLevel elev{ElevationLevel::Underground};
    float concentration{80.0f};
    bool is_combustible{true};
};

struct HazardState {
    std::vector<GasCloud> active_gas_clouds;
};

// ============================================================================
// 8. 视口屏幕特效状态 (ScreenEffectsState)
// ============================================================================
struct ScreenEffectsState {
    float trauma{0.0f};
    float blood_flash{0.0f};
    float distortion_wave{0.0f};
};

// ============================================================================
// 9. 聚合世界状态容器 (WorldState) - 消除所有系统 static inline 全局状态
// ============================================================================
struct WorldState {
    TurnState turn;
    StorylineState storyline;
    DeckState deck;
    WarrenState warren;
    WarrenRiftState rifts;
    SquadTacticsState squad;
    HazardState hazards;
    ScreenEffectsState screen_fx;
    std::mt19937 ai_rng{999};

    void reset() {
        *this = WorldState{};
    }
};

} // namespace Malazan
