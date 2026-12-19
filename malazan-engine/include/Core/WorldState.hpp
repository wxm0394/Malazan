#pragma once
#include "Core/Types.hpp"
#include "Core/ECS.hpp"
#include "Items/Item.hpp"
#include <cstdint>
#include <random>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Malazan {

// ============================================================================
// 1. 主线剧情状态 (StorylineState)
// ============================================================================
enum class StoryAct : uint8_t {
    Act1_Infiltration,     // 第一幕：暗影潜伏·凤凰客栈保卫战
    Act2_TyrantAwakening,  // 第二幕：太古严霜·贾格特暴君降临
    Act3_AzathConvergence, // 第三幕：万神汇聚·阿扎斯破土永恒封印
    Victory                // 主线通关：达鲁基斯坦和平与焚桥者的新纪元
};

struct StorylineState {
    StoryAct current_act{StoryAct::Act1_Infiltration};
    int32_t claws_eliminated{0};
    int32_t claws_required{1};
    Entity boss_raest_entity{NULL_ENTITY};
    std::vector<Vec2i> azath_sealed_tiles;
    uint32_t destroyed_claw_demon_corpses{0}; // 已清理的爪牙/虚空恶魔尸体累计计数
};

// ============================================================================
// 2. 跨区块支线任务与动态事件状态 (SideQuestState)
// ============================================================================
enum class QuestStatus : uint8_t {
    Locked,
    Active,
    Completed
};

enum class SideQuestId : uint8_t {
    CatacombGasSabotage, // 古墓蓝火暗管排查（达鲁基斯坦古墓）
    BarrowFinnestEcho,   // 加德罗比丘陵·精魄共鸣（削弱暴君雷斯特冰甲）
    MoonSpawnWhisper,    // 漂浮城暗影契约（凤凰客栈雷克支线）
    SimtalMasqueradePlot,// 西蒙迪化装舞会暗流（庄园巴鲁克/副官洛恩支线）
    LakeAzurConvergence  // 蓝湖暗影·猎犬与漂浮城（蓝湖帕兰/暗影猎犬支线）
};

struct SideQuestRecord {
    SideQuestId id{SideQuestId::CatacombGasSabotage};
    std::string title;
    std::string objective;
    SectorId target_sector{SectorId::PhoenixInnQuarter};
    QuestStatus status{QuestStatus::Locked};
    int32_t progress{0};
    int32_t required{1};
    int32_t baseline_count{0}; // 接取任务时的历史击杀基线，避免接取瞬间误完成
};

struct SideQuestState {
    std::vector<SideQuestRecord> quests = default_quests();
    bool catacombs_entered{false};
    bool barrow_entered{false};
    bool barrow_ambush_spawned{false};
    bool raest_finnest_weakened{false};
    bool estate_entered{false};
    bool lake_entered{false};
    bool estate_cast_spawned{false};
    bool lake_cast_spawned{false};

    static std::vector<SideQuestRecord> default_quests() {
        return {
            {
                .id = SideQuestId::CatacombGasSabotage,
                .title = "古墓蓝火暗管排查",
                .objective = "深入达鲁基斯坦古墓 (10, 10) 排查高压蓝火煤气暗管泄漏",
                .target_sector = SectorId::DarujhistanCatacombs,
                .status = QuestStatus::Locked,
                .progress = 0,
                .required = 1
            },
            {
                .id = SideQuestId::BarrowFinnestEcho,
                .title = "加德罗比丘陵·精魄共鸣",
                .objective = "探索加德罗比丘陵墓冢祭坛 (10, 10) 干扰雷斯特精魄地脉共鸣",
                .target_sector = SectorId::GadrobiHillsBarrow,
                .status = QuestStatus::Locked,
                .progress = 0,
                .required = 1
            },
            {
                .id = SideQuestId::MoonSpawnWhisper,
                .title = "漂浮城暗影契约",
                .objective = "在凤凰客栈屋顶面见阿诺曼德·雷克并清剿至少 1 名帝国爪牙或虚空恶魔",
                .target_sector = SectorId::PhoenixInnQuarter,
                .status = QuestStatus::Locked,
                .progress = 0,
                .required = 1
            },
            {
                .id = SideQuestId::SimtalMasqueradePlot,
                .title = "西蒙迪化装舞会暗流",
                .objective = "潜入西蒙迪贵族庄园面见高阶炼金师巴鲁克，或击败帝国副官洛恩",
                .target_sector = SectorId::MajestyHallEstate,
                .status = QuestStatus::Locked,
                .progress = 0,
                .required = 1
            },
            {
                .id = SideQuestId::LakeAzurConvergence,
                .title = "蓝湖暗影·猎犬与漂浮城",
                .objective = "前往蓝湖畔会合加诺斯·帕兰，或清剿游弋在古园的暗影猎犬",
                .target_sector = SectorId::LakeAzurShore,
                .status = QuestStatus::Locked,
                .progress = 0,
                .required = 1
            }
        };
    }
};

// ============================================================================
// 3. 龙之塔罗牌状态 (DeckState)
// ============================================================================
enum class DeckHouse : uint8_t {
    HighHouseDark,
    HighHouseShadow,
    HighHouseDeath,
    HighHouseLife,
    HouseOfChains,
    UnalignedOponn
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
// 4. 回合与时间片状态 (TurnState)
// ============================================================================
struct TurnState {
    uint64_t global_tick_count{0};
};

// ============================================================================
// 5. 沃伦与地脉状态 (WarrenState)
// ============================================================================
struct WarrenState {
    float azath_house_alertness{0.0f};
    std::mt19937 rng{42};
    std::unordered_map<std::string, int32_t> spell_cooldowns;
    std::string just_cast_spell_id;

    void tick_cooldowns() {
        for (auto it = spell_cooldowns.begin(); it != spell_cooldowns.end(); ) {
            if (!just_cast_spell_id.empty() && it->first == just_cast_spell_id) {
                ++it;
                continue;
            }
            if (--(it->second) <= 0) {
                it = spell_cooldowns.erase(it);
            } else {
                ++it;
            }
        }
        just_cast_spell_id.clear();
    }
};

// ============================================================================
// 6. 沃伦维度裂隙状态 (WarrenRiftState)
// ============================================================================
enum class RiftType : uint8_t {
    ChaosDistortion,
    KuraldGalainDark,
    TellannElderFire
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
    SectorId sector{SectorId::PhoenixInnQuarter};
};

struct WarrenRiftState {
    std::vector<WarrenRift> active_rifts;
    float local_planar_stress{0.0f};
};

// ============================================================================
// 7. 小队工兵地雷状态 (SquadTacticsState)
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
    SectorId sector{SectorId::PhoenixInnQuarter};
};

enum class SquadMemberSlot : uint8_t {
    Kalam = 0,     // 卡拉姆·梅哈尔（暗影潜行与奥塔拉尔刺杀）
    QuickBen = 1,  // 快本（七重沃伦法术编织与幻象掩护）
    Fiddler = 2    // 费德勒（莫兰斯爆破、定向地雷与工兵突击）
};

enum class SquadComboId : uint8_t {
    ShadowVeilAssassination = 0,  // 卡拉姆 + 快本：暗影帷幕·双绝背刺
    WarrenGasDetonation = 1,      // 快本 + 费德勒：特拉斯引燃·莫兰斯连环爆
    BridgeburnersConvergence = 2  // 卡拉姆 + 快本 + 费德勒：焚桥者三人绝杀
};

enum class SquadFormation : uint8_t {
    WedgeAssault = 0,     // 楔形突击阵：紧凑夹击站位，近战/夹击伤害 +15%
    PhalanxShield = 1,    // 盾墙防御阵：背靠背护卫站位，全队受到伤害 -20%
    RooftopOverwatch = 2  // 高空散兵狙击阵：散开警戒站位，警戒射程 +2 格且高地狙击 +15%
};

struct SquadTacticsState {
    std::vector<SapperMine> deployed_mines;

    // Phase 11: 焚桥者三人小队实时切换与合击协同状态
    SquadMemberSlot active_slot{SquadMemberSlot::Kalam};
    Entity kalam_entity{NULL_ENTITY};
    Entity quick_ben_entity{NULL_ENTITY};
    Entity fiddler_entity{NULL_ENTITY};
    int32_t combo_gauge{60};
    int32_t combo_cooldown{0};
    int32_t covering_fire_cooldown{0};
    uint32_t total_combos_executed{0};
    bool follow_leader{true};
    SquadFormation formation{SquadFormation::WedgeAssault};
};

// ============================================================================
// 8. 环境灾害状态 (HazardState)
// ============================================================================
struct GasCloud {
    Vec2i pos{0, 0};
    ElevationLevel elev{ElevationLevel::Underground};
    float concentration{80.0f};
    bool is_combustible{true};
    SectorId sector{SectorId::PhoenixInnQuarter};
};

struct BurningTile {
    Vec2i pos{0, 0};
    ElevationLevel elev{ElevationLevel::Street};
    int32_t turns_remaining{3};
    int32_t burn_damage{18};
    SectorId sector{SectorId::PhoenixInnQuarter};
    int32_t spread_generation{0}; // 蔓延代数（0=起火点，最多向外扩散 2 代避免烧穿整张地图）
};

struct HazardState {
    std::vector<GasCloud> active_gas_clouds;
    std::vector<BurningTile> active_fires;
};

// ============================================================================
// 9. 视口屏幕特效状态 (ScreenEffectsState)
// ============================================================================
struct ScreenEffectsState {
    float trauma{0.0f};
    float blood_flash{0.0f};
    float distortion_wave{0.0f};
};

// ============================================================================
// 10. 音效与 BGM 状态 (AudioState)
// ============================================================================
enum class BgmTrack : uint8_t {
    None,
    DarujhistanNight,
    CatacombDepths,
    BarrowOmen,
    TyrantBossTheme,
    SimtalMasquerade,
    LakeAzurNocturne
};

enum class SfxEvent : uint8_t {
    Footstep,
    SwordSlash,
    WarrenCast,
    Explosion,
    PortalShift,
    QuestComplete,
    BossRoar,
    MineArm,
    UiClick
};

struct AudioState {
    BgmTrack current_bgm{BgmTrack::DarujhistanNight};
    bool muted{false};
    float master_volume{0.65f};
    std::vector<SfxEvent> pending_sfx;
    uint64_t total_sfx_triggered{0};

    void emit_sfx(SfxEvent ev) {
        pending_sfx.push_back(ev);
        total_sfx_triggered++;
    }
};

// ============================================================================
// 11. 多视角群像叙事、原著事件链与分支结局状态 (NarrativeState)
// ============================================================================
enum class NarrativePov : uint8_t {
    Kalam_Bridgeburners = 0, // 卡拉姆·梅哈尔：焚桥者潜行暗战视角
    Paran_AdjunctTrail = 1,  // 加诺斯·帕兰：副官洛恩与精魄追踪视角
    Crokus_PhoenixInn = 2,   // 克罗库斯·幼手：凤凰客栈与奥彭硬币视角
    Rake_MoonsSpawn = 3      // 阿诺曼德·雷克：漂浮城与黑夜之子视角
};

enum class EndingId : uint8_t {
    None = 0,
    Canon_AzathHouseDawn = 1,        // 正史结局：阿扎斯破土与蓝火之城破晓
    Dragnipur_DragonConvergence = 2, // 分歧结局：黑剑龙影吞噬暴君
    Shadow_GuildAscendancy = 3,      // 分歧结局：暗影契约与刺客公会掌权
    Chaos_PyrrhicWinter = 4          // 分歧结局：混沌裂隙与严霜焦土
};

struct ChronicleEntry {
    uint64_t tick{0};
    NarrativePov pov{NarrativePov::Kalam_Bridgeburners};
    std::string title;
    std::string text;
};

struct NarrativeState {
    NarrativePov active_pov{NarrativePov::Kalam_Bridgeburners};
    EndingId unlocked_ending{EndingId::None};

    // 《月之花园》原著关键群像事件链标记
    bool lorn_finnest_planted{false};  // 副官洛恩在加德罗比丘陵唤醒暴君并埋下精魄
    bool rake_pact_sealed{false};      // 与雷克达成漂浮城暗夜守护默契
    bool kruppe_dream_council{false};  // 克鲁普大梦议会揭露神祇布局与副官阴谋
    bool vorcan_guild_truce{false};    // 与刺客公会沃尔坎达成屋顶停火与情报同盟
    bool crokus_coin_flipped{false};   // 克罗库斯掷出奥彭硬币，双子运神干涉命运
    bool baruk_council_intel{false};   // 巴鲁克揭示西蒙迪庄园议会阴谋
    bool paran_finnest_alliance{false};// 蓝湖畔与加诺斯·帕兰完成焚桥者合流
    bool epilogue_modal_pending{false};

    std::vector<ChronicleEntry> chronicle;
    std::unordered_set<std::string> claimed_dialogue_rewards;
};


// ============================================================================
// 12. 战利品掉落与地面拾取状态 (LootState)
// ============================================================================
struct GroundLoot {
    uint64_t drop_id{0};
    SectorId sector{SectorId::PhoenixInnQuarter};
    Vec2i coord{0, 0};
    ElevationLevel elevation{ElevationLevel::Street};
    Item item;
    std::string source_name;
};

struct LootState {
    uint64_t next_drop_id{1};
    uint32_t total_drops_generated{0};
    uint32_t total_items_looted{0};
    std::vector<GroundLoot> ground_drops;
};

// ============================================================================
// 13. 达鲁基斯坦多回合阵营遭遇战状态 (SkirmishState)
// ============================================================================
enum class SkirmishId : uint8_t {
    RooftopGuildAmbush = 0, // 凤凰屋顶：刺客公会伏击帝国爪牙
    EstateClawPurge = 1,    // 西蒙迪庄园：帝国清剿与议会卫队交锋
    LakeAzurThreeWay = 2    // 蓝湖畔：焚桥者、帝国爪牙与暗影王座三方混战
};

struct SkirmishRecord {
    SkirmishId id{SkirmishId::RooftopGuildAmbush};
    std::string title;
    SectorId sector{SectorId::PhoenixInnQuarter};
    bool started{false};
    bool resolved{false};
    int32_t current_wave{0};
    int32_t max_waves{3};
    int32_t turns_elapsed{0};
    int32_t faction_a_kills{0};
    int32_t faction_b_kills{0};
    std::string victor_summary;
};

struct SkirmishState {
    std::vector<SkirmishRecord> skirmishes = default_skirmishes();

    static std::vector<SkirmishRecord> default_skirmishes() {
        return {
            {
                .id = SkirmishId::RooftopGuildAmbush,
                .title = "凤凰屋顶·刺客公会伏击战",
                .sector = SectorId::PhoenixInnQuarter,
                .started = false,
                .resolved = false,
                .current_wave = 0,
                .max_waves = 3,
                .turns_elapsed = 0,
                .faction_a_kills = 0,
                .faction_b_kills = 0,
                .victor_summary = ""
            },
            {
                .id = SkirmishId::EstateClawPurge,
                .title = "西蒙迪庄园·帝国爪牙清剿战",
                .sector = SectorId::MajestyHallEstate,
                .started = false,
                .resolved = false,
                .current_wave = 0,
                .max_waves = 3,
                .turns_elapsed = 0,
                .faction_a_kills = 0,
                .faction_b_kills = 0,
                .victor_summary = ""
            },
            {
                .id = SkirmishId::LakeAzurThreeWay,
                .title = "蓝湖畔·三方夜战（焚桥者/爪牙/暗影）",
                .sector = SectorId::LakeAzurShore,
                .started = false,
                .resolved = false,
                .current_wave = 0,
                .max_waves = 3,
                .turns_elapsed = 0,
                .faction_a_kills = 0,
                .faction_b_kills = 0,
                .victor_summary = ""
            }
        };
    }
};


// ============================================================================
// 14. 战场粒子特效与交锋浮字状态 (VfxState - Phase 12)
// ============================================================================
enum class ParticleKind : uint8_t {
    BlueFireExplosion,
    WarrenSparks,
    ShadowSlash,
    ComboShockwave,
    BloodSpatter,
    LootSparkle
};

struct VfxParticle {
    SectorId sector{SectorId::PhoenixInnQuarter};
    float x{0.0f};
    float y{0.0f};
    float z{0.0f};
    float vx{0.0f};
    float vy{0.0f};
    float vz{0.0f};
    float life{1.0f};
    float max_life{1.0f};
    float size{4.0f};
    uint8_t r{255};
    uint8_t g{255};
    uint8_t b{255};
    uint8_t a{255};
    ParticleKind kind{ParticleKind::WarrenSparks};
};

struct FloatingText {
    SectorId sector{SectorId::PhoenixInnQuarter};
    float x{0.0f};
    float y{0.0f};
    float z{0.5f};
    std::string text;
    uint8_t r{255};
    uint8_t g{255};
    uint8_t b{255};
    float life{1.4f};
    float max_life{1.4f};
    float rise_speed{0.9f};
};

struct VfxState {
    static constexpr size_t MAX_PARTICLES = 512;
    static constexpr size_t MAX_FLOATING_TEXTS = 64;
    std::vector<VfxParticle> particles;
    std::vector<FloatingText> floating_texts;
    uint64_t total_particles_spawned{0};
    uint64_t total_floating_texts_spawned{0};
};


// ============================================================================
// 15. 战术深度状态：警戒哨戒、高地压制与夹击统计 (TacticsState - Phase 13)
// ============================================================================
struct OverwatchOrder {
    Entity watcher{NULL_ENTITY};
    SquadMemberSlot slot{SquadMemberSlot::Kalam};
    SectorId sector{SectorId::PhoenixInnQuarter};
    int32_t range{4};
    int32_t shots_remaining{1};
};

struct TacticsState {
    std::vector<OverwatchOrder> active_overwatches;
    uint32_t total_overwatch_triggers{0};
    uint32_t total_flanks_executed{0};
    uint32_t total_high_ground_strikes{0};
    uint32_t total_status_ticks{0};
    uint32_t total_covers_destroyed{0};
    uint32_t total_sniper_shots{0};
};

// ============================================================================
// 16. 聚合世界状态容器 (WorldState) - 消除所有系统 static inline 全局状态
// ============================================================================
struct WorldState {
    TurnState turn;
    StorylineState storyline;
    SideQuestState quests;
    DeckState deck;
    WarrenState warren;
    WarrenRiftState rifts;
    SquadTacticsState squad;
    HazardState hazards;
    ScreenEffectsState screen_fx;
    AudioState audio;
    NarrativeState narrative;
    LootState loot;
    SkirmishState skirmishes;
    VfxState vfx;
    TacticsState tactics;
    std::mt19937 ai_rng{999};

    void reset() {
        *this = WorldState{};
    }
};

} // namespace Malazan
