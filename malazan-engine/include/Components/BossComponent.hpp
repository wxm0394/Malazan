#pragma once
#include "Core/Types.hpp"
#include <string>
#include <cstdint>

namespace Malazan {

// 贾格特暴君多阶段战斗状态
enum class BossPhase : uint8_t {
    Phase1_FrostBastion = 1,      // 一阶段：坚冰壁垒（高冰甲、寒霜长矛、周期修复冰甲）
    Phase2_OmtoseTempest = 2,     // 二阶段：太古暴风雪（范围极寒AOE + 能量迟缓）
    Phase3_DesperateUnleashing = 3 // 三阶段：绝境释放（撕裂沃伦裂隙 + 灵魂震慑加速阿扎斯觉醒）
};

// 贾格特上古暴君 (Jaghut Tyrant) 专属首领组件
struct JaghutTyrantComponent {
    bool is_empowered{true};           // 是否持有“精力果 (Finnest)”全力状态
    float omtose_blizzard_timer{0.0f}; // 上古坚冰 (Omtose Phellack) 暴风雪光环冷却
    int32_t frost_armor{80};           // 坚冰护甲值（吸收物理与普通魔法）
    int32_t aura_radius{4};            // 极度严寒光环波及半径
    bool is_sealed_in_azath{false};    // 是否已被阿扎斯之屋（Azath House）缠绕封印
    BossPhase phase{BossPhase::Phase1_FrostBastion}; // 当前 Boss 阶段
    int32_t bulwark_cooldown{0};       // 坚冰壁垒技能冷却
    bool phase3_rift_opened{false};    // 三阶段是否已撕裂过空间裂隙
};

// 沉睡的精力果 (The Finnest) 遗物组件
struct FinnestRelicComponent {
    Vec2i current_coord{10, 6};
    bool is_unsealed{false};
    float chaotic_attraction{100.0f}; // 对阿扎斯地脉与妖魔的引力值
};

} // namespace Malazan
