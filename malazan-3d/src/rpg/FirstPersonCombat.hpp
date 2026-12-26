#pragma once

#include "assets/GltfLoader.hpp"
#include "audio/CombatAudio.hpp"
#include "core/Types.hpp"
#include <filesystem>
#include "scene/Camera.hpp"
#include "scene/ProceduralMesh.hpp"

#include "Core/GameBootstrap.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace malazan3d {

enum class BattlePhase : uint8_t {
    Briefing       = 0, // 开战前就绪（等待 [Enter]/[左键] 正式开战）
    Wave1_Skirmish = 1, // 第 1 波：庭院伏击（2 名爪牙刀客）
    WaveTransition = 2, // 波次喘息过场（回血/回蓝/回耐 + 粒子爆发）
    Wave2_Ambush   = 3, // 第 2 波：多面夹击（3 名爪牙刺客/爆破手）
    Wave3_Boss     = 4, // 第 3 波：首领战（爪牙指挥官 + 护卫）
    Victory        = 5, // 胜利结算
    Defeat         = 6  // 阵亡结算
};

struct BattleStats {
    float elapsed_seconds = 0.0f;
    int kills = 0;
    int parries = 0;
    int ripostes = 0;
    int guard_breaks = 0;
    int dodges = 0;
    int gas_chains = 0;
    int spellblade_combos = 0;
    bool boss_phase2_triggered = false;
    float damage_taken = 0.0f;
    char grade = 'C';
};

enum class WeaponSlot : uint8_t {
    Blade       = 0, // 达鲁基斯坦弯刀：3段近战连击 + 格挡/弹反
    MeanasBolt  = 1, // 暗影沃伦法球：直线远程法术（耗魔）
    MoranthBomb = 2, // 莫兰斯爆裂弹：抛物线范围爆炸（可引爆蓝火煤气灯）
    BlueFire    = 3  // 蓝火冲击波：高速穿刺煤气火球
};

enum class EnemyAIState : uint8_t {
    Idle      = 0,
    Chase     = 1,
    Strafe    = 2, // Tactical ring circling while waiting for an Attack Token
    Windup    = 3,
    Recover   = 4,
    Staggered = 5,
    Exposed   = 6, // Posture broken — vulnerable to 2.2x Riposte finisher
    Dead      = 7,
    ActiveSwing = 8 // Active 3D swept weapon blade swing frame window
};

enum class EnemyArchetype : uint8_t {
    Assassin      = 0, // Agile flanker, strafes & occasionally guards
    Duelist       = 1, // Disciplined guard stance — blocks light attacks until guard-broken
    Sapper        = 2, // Mid-range Moranth bomber / skirmisher
    BossCommander = 3, // High posture, alternates parriable combos & crimson unblockable cleaves
    AllyMage      = 4, // Quick Ben ranged Warren caster
    AllyVanguard  = 5  // Melee ally fighter
};

enum class MeleePhase : uint8_t {
    Ready    = 0,
    Windup   = 1,
    Active   = 2,
    Recovery = 3
};

enum class MeleeAttackKind : uint8_t {
    Light1  = 0,
    Light2  = 1,
    Light3  = 2,
    Heavy   = 3, // Charged heavy cleave (breaks guard, high posture damage)
    Kick    = 4, // E-key shove/kick (fast guard break, huge knockback + wall/lamp slam)
    Riposte = 5  // High-damage finisher on Exposed enemy
};

enum class BufferedInput : uint8_t {
    None        = 0,
    LightAttack = 1,
    HeavyAttack = 2,
    Kick        = 3,
    Dodge       = 4
};

struct CombatActionDef {
    float windup = 0.10f;
    float active = 0.15f;
    float recovery = 0.18f;
    float stamina_cost = 12.0f;
    float damage = 26.0f;
    float posture_damage = 22.0f;
    float reach = 3.45f;
    float knock_speed = 4.8f;
    float lunge_speed = 0.0f;
    bool breaks_guard = false;
};

enum class ZoneId : uint8_t {
    BlueFireAlley    = 0, // 蓝火街巷（南侧狭窄石巷，高密度可引爆煤气灯）
    PhoenixCourtyard = 1, // 凤凰客栈中庭（主战斗广场 + 两侧屋顶坡道）
    BellTowerCitadel = 2  // 钟楼高台（北侧高台石阶坡道 + 蓝火火盆）
};

struct RampVolume {
    glm::vec2 min_xz{0.0f};
    glm::vec2 max_xz{0.0f};
    float y_start = 0.06f; // Height at min_xz edge
    float y_end = 1.65f;   // Height at max_xz edge
    bool along_z = true;   // true: interpolate along z; false: interpolate along x
};

// Phase 7C: 3-Slot Relic/Affix Progression, LootDrop & QuestDirector
enum class RelicSlot : uint8_t {
    Blade  = 0,
    Warren = 1,
    Charm  = 2
};

enum class RelicRarity : uint8_t {
    Common    = 0,
    Rare      = 1,
    Ascendant = 2
};

struct RelicItem {
    std::string name;
    RelicSlot slot = RelicSlot::Blade;
    RelicRarity rarity = RelicRarity::Common;
    float damage_mult_bonus = 0.0f;
    float posture_mult_bonus = 0.0f;
    float stress_decay_bonus = 0.0f;
    float mana_regen_bonus = 0.0f;
    float max_hp_bonus = 0.0f;
    float lifesteal_on_kill = 0.0f;

    [[nodiscard]] int power_score() const {
        return static_cast<int>(rarity) * 100
             + static_cast<int>((damage_mult_bonus + posture_mult_bonus) * 100.0f)
             + static_cast<int>(stress_decay_bonus * 4.0f + mana_regen_bonus * 5.0f)
             + static_cast<int>(max_hp_bonus * 0.8f + lifesteal_on_kill * 2.5f);
    }
};

struct LootDrop {
    bool active = false;
    glm::vec3 position{0.0f};
    float bob_phase = 0.0f;
    float life = 0.0f;
    RelicItem item{};
    uint32_t joint_idx = 0;
};

enum class RpgQuestId : uint8_t {
    GasChainAlley = 0, // Detonate 2 Blue-Fire gas lamps
    ReachCitadel  = 1, // Ascend the stone ramp to Bell-Tower Citadel
    SlayCommander = 2  // Defeat the Claw Commander boss
};

struct RpgQuestState {
    RpgQuestId id = RpgQuestId::GasChainAlley;
    std::string title;
    int progress = 0;
    int required = 1;
    bool completed = false;
    bool reward_claimed = false;
};

struct AABB3 {
    glm::vec3 min{0.0f};
    glm::vec3 max{0.0f};
};

struct CylinderCollider {
    glm::vec2 center{0.0f};
    float radius = 0.75f;
    float max_y = 6.0f;
};

struct RpgVfxEvent {
    glm::vec3 world_pos{0.0f};
    WarrenSpellPreset preset = WarrenSpellPreset::BlueFireGas;
    float power = 1.0f;
};

struct RpgGasLamp {
    glm::vec3 position{0.0f};
    bool intact = true;
    float blast_radius = 5.2f;
    float blast_damage = 68.0f;
};

struct RpgActor {
    Malazan::Entity entity = Malazan::NULL_ENTITY;
    std::string name;
    Malazan::Faction faction = Malazan::Faction::NeutralCivilians;
    bool hostile = false;
    bool is_boss = false;
    int wave_index = 1;

    uint32_t body_joint = 0;
    uint32_t hp_joint = 0;
    int skel_index = -1;
    uint32_t skel_bone_offset = 0;
    uint32_t skel_bone_count = 0;

    glm::vec3 position{0.0f};
    glm::vec3 velocity{0.0f};
    glm::vec3 home_pos{0.0f};
    float facing_yaw = 0.0f;

    float hp = 100.0f;
    float max_hp = 100.0f;
    float move_speed = 3.8f;
    float aggro_range = 16.0f;
    float attack_range = 2.05f;
    float attack_damage = 14.0f;

    bool is_ranged = false;
    EnemyArchetype archetype = EnemyArchetype::Assassin;
    EnemyAIState ai_state = EnemyAIState::Idle;
    float posture = 0.0f;
    float max_posture = 100.0f;
    float posture_decay_delay = 0.0f;
    bool blocking = false;
    float block_timer = 0.0f;
    bool attack_unblockable = false;
    bool has_attack_token = false;
    float strafe_dir = 1.0f;
    float strafe_timer = 0.0f;
    int attack_counter = 0;
    int boss_phase = 1;
    float boss_nova_cooldown = 0.0f;
    int boss_flurry_remaining = 0;
    bool boss_nova_attack = false;

    float state_timer = 0.0f;
    float state_duration = 0.65f;
    float hit_flash_timer = 0.0f;
    float attack_cooldown = 0.0f;
    float anim_phase = 0.0f;
    float attack_anim = 0.0f;
    float aggro_player_bias = 0.0f; // >0 increases pull toward player when player hits this enemy
    int target_actor_idx = -1;      // -1 = player, >=0 = index in actors_
    bool did_attack_hit = false;
    bool alive = true;
    Humanoid22BlendState anim_blend{};
};

struct RpgProjectile {
    bool active = false;
    bool from_player = true;
    bool hostile_projectile = false;
    bool is_bomb = false;
    WarrenSpellPreset preset = WarrenSpellPreset::MeanasShadow;
    glm::vec3 position{0.0f};
    glm::vec3 velocity{0.0f};
    float radius = 0.25f;
    float blast_radius = 3.6f;
    float damage = 32.0f;
    float life = 0.0f;
    uint32_t joint_idx = 0;
};

struct PlayerInputState {
    float move_forward = 0.0f; // [-1, 1]
    float move_right = 0.0f;   // [-1, 1]
    bool sprint = false;
    bool jump_pressed = false;
    bool dodge_pressed = false;
    bool primary_attack_pressed = false;
    bool primary_attack_held = false;
    bool kick_pressed = false;
    bool lock_toggle_pressed = false;
    bool block_held = false;
    bool quick_warren_pressed = false;
    bool quick_bomb_pressed = false;
    bool shadow_blink_pressed = false;
    bool blade_infuse_pressed = false;
};

struct PlayerState {
    glm::vec3 feet_pos{0.0f, 0.06f, 9.5f};
    glm::vec3 velocity{0.0f};
    float yaw = -1.5707963f; // Looking toward -Z
    float pitch = -0.04f;
    float eye_height = 1.62f;
    float radius = 0.38f;
    bool grounded = true;
    float coyote_timer = 0.0f;

    float hp = 140.0f;
    float max_hp = 140.0f;
    float stamina = 100.0f;
    float max_stamina = 100.0f;
    float mana = 100.0f;
    float max_mana = 100.0f;

    WeaponSlot active_slot = WeaponSlot::Blade;

    // Melee combo, heavy charge, kick/riposte & input buffer
    MeleePhase melee_phase = MeleePhase::Ready;
    MeleeAttackKind attack_kind = MeleeAttackKind::Light1;
    int combo_step = 0; // 0, 1, 2
    float melee_timer = 0.0f;
    float melee_prev_u = 0.0f;
    float combo_reset_timer = 0.0f;
    float heavy_charge = 0.0f;      // 0..1 while holding LMB on Blade
    bool charging_heavy = false;
    BufferedInput buffered_input = BufferedInput::None;
    float buffer_timer = 0.0f;
    uint32_t melee_hit_mask = 0;    // Bitmask of actors already hit during current active swing
    float hit_marker_timer = 0.0f;
    float hit_dir_angle = 0.0f;     // Relative angle to last incoming attacker
    float hit_dir_alpha = 0.0f;

    // Block / parry / dodge
    bool blocking = false;
    float block_elapsed = 0.0f;
    float dodge_timer = 0.0f;
    float dodge_cooldown = 0.0f;
    glm::vec3 dodge_dir{0.0f, 0.0f, -1.0f};

    // Cast / feedback
    float cast_cooldown = 0.0f;
    float cast_recoil = 0.0f;
    float cast_flash = 0.0f;
    float parry_flash = 0.0f;
    // Phase 6B: Warren Spellblade (Blue-Fire Infusion, Shadow Blink, Warren Stress)
    float warren_stress = 0.0f;
    float stress_decay_delay = 0.0f;
    bool warren_overheated = false;
    float blade_infusion_timer = 0.0f;
    float shadow_blink_cooldown = 0.0f;
    float blink_backstab_window = 0.0f;
    float block_alpha = 0.0f;
    float melee_duration = 0.14f;
    float damage_flash = 0.0f;
    float hitstop_timer = 0.0f;
    float camera_shake = 0.0f;
    float walk_bob_phase = 0.0f;

    int kills = 0;
    bool alive = true;
};

// Phase 5: First-Person Real-Time Action RPG Combat System.
// Reuses malazan-engine actor/faction/world/gas-lamp data while running a continuous 3D real-time combat loop
// with zero grid turns and zero extra Vulkan pipelines (all actors, viewmodels, HP bars, projectiles share SkinningUBO [64..122]).
struct RpgModelAssets {
    std::filesystem::path enemy_claw;
    std::filesystem::path boss_commander;
    std::filesystem::path ally_mage;
    std::filesystem::path ally_vanguard;
    std::filesystem::path weapon_blade;
};

class FirstPersonCombat {
public:
    static constexpr float kTileSize = 1.45f;
    static constexpr float kStreetY = 0.06f;
    static constexpr float kRooftopY = 2.35f;
    static constexpr float kCitadelY = 1.65f;
    static constexpr float kAlleyStartZ = 13.5f;
    static constexpr float kCitadelRampStartZ = -14.0f;
    static constexpr float kCitadelFloorStartZ = -18.5f;

    static constexpr uint32_t kSkelBonePoolStart = 0;
    static constexpr uint32_t kSkelBonePoolSize = 192;

    static constexpr uint32_t kJointBase = 192;
    static constexpr uint32_t kMaxActorSlots = 24;
    static constexpr uint32_t kHpBarJointBase = kJointBase + kMaxActorSlots;   // 216..239
    static constexpr uint32_t kWeaponViewmodelJoint = 240;
    static constexpr uint32_t kOffhandFocusJoint = 241;
    static constexpr uint32_t kProjectileJointBase = 242;
    static constexpr uint32_t kMaxProjectiles = 8;                              // 242..249
    static constexpr uint32_t kImpactRingJoint = 250;
    static constexpr uint32_t kLootJointBase = 251;
    static constexpr uint32_t kMaxLootDrops = 5; // 251..255

    FirstPersonCombat() = default;

    // Loads real malazan-engine world geometry, gas lamps, and actor stats/factions.
    void initialize();

    // Scans assets/models/ for drop-in realistic dark-fantasy .glb/.gltf files:
    // enemy_claw.glb, boss_commander.glb, weapon_blade.glb.
    static RpgModelAssets discover_model_assets(const char* argv0);

    // Appends 3D Darujhistan rooftops, gas lamps, enemy/ally models (external .glb if present, else sculpted fallback),
    // HP bars, first-person weapon/offhand viewmodels, and projectile meshes into `scene`.
    void append_scene_geometry(
        CourtyardScene& scene,
        const RpgModelAssets& assets = {},
        TextureImageData* out_primary_tex = nullptr,
        bool allow_skeletal_pool = true,
        TextureImageData* out_primary_normal = nullptr,
        TextureImageData* out_primary_mr = nullptr,
        std::array<GltfPbrTextureSlot, kMaxGltfTexSlots>* out_tex_slots = nullptr
    );

    // Advances real-time physics, player combat, projectiles, gas-lamp chain explosions,
    // and enemy AI state machines, writing SkinningUBO slots [64..122].
    void update(float dt, float elapsed, const PlayerInputState& input, SkinningUBO& skin_ubo);

    // Syncs a Camera object to the first-person eye pose with head-bob and impact shake.
    void apply_to_camera(Camera& camera) const;

    // Mouse-look rotation in first-person mode.
    void rotate_look(float delta_yaw_rad, float delta_pitch_rad);

    void select_weapon_slot(WeaponSlot slot);
    void cycle_weapon_slot(int dir);

    // Starts combat from Briefing phase into Wave 1.
    void start_battle();

    // Resets player, waves, and gas lamps (optionally jumping straight into Wave 1).
    void reset_encounter(bool auto_start = false);

    [[nodiscard]] BattlePhase battle_phase() const { return battle_phase_; }
    [[nodiscard]] int current_wave() const { return current_wave_; }
    [[nodiscard]] const BattleStats& battle_stats() const { return stats_; }
    [[nodiscard]] std::string phase_label() const;
    [[nodiscard]] std::string battle_summary_report() const;

    // Pops GPU particle VFX bursts emitted by spells, bombs, and gas-lamp chain explosions.
    std::vector<RpgVfxEvent> consume_vfx_events();
    std::vector<RpgSfxEvent> consume_sfx_events();
    [[nodiscard]] bool is_warren_overcharged() const { return !player_.warren_overheated && player_.warren_stress >= 65.0f; }
    [[nodiscard]] bool is_blade_infused() const { return player_.blade_infusion_timer > 0.0f; }

    // Adds dynamic point lights for flying Warren/Moranth projectiles.
    void append_dynamic_lights(DynamicLightGPU* lights, uint32_t& light_idx, uint32_t max_lights) const;

    [[nodiscard]] const PlayerState& player() const { return player_; }
    [[nodiscard]] const std::vector<RpgActor>& actors() const { return actors_; }
    [[nodiscard]] const std::vector<RpgProjectile>& projectiles() const { return projectiles_; }
    [[nodiscard]] const std::vector<RpgGasLamp>& gas_lamps() const { return gas_lamps_; }
    [[nodiscard]] size_t alive_hostile_count() const;
    [[nodiscard]] size_t alive_ally_count() const;
    [[nodiscard]] const std::vector<CylinderCollider>& pillars() const { return pillars_; }
    [[nodiscard]] bool enemy_windup_nearby() const;
    // 0=none, 1=parriable windup (amber), 2=unblockable heavy windup (crimson)
    [[nodiscard]] int enemy_windup_alert_level() const;
    [[nodiscard]] int locked_target_index() const { return locked_actor_idx_; }
    [[nodiscard]] int focused_target_index() const;
    void toggle_target_lock();
    static CombatActionDef action_def(MeleeAttackKind kind);
    [[nodiscard]] bool used_external_enemy_glb() const { return loaded_enemy_glb_; }
    [[nodiscard]] bool used_external_ally_glb() const { return loaded_ally_glb_; }
    [[nodiscard]] bool used_external_weapon_glb() const { return loaded_weapon_glb_; }
    [[nodiscard]] size_t skinned_actor_count() const;
    [[nodiscard]] size_t active_projectile_count() const;
    [[nodiscard]] glm::vec3 eye_position() const;
    [[nodiscard]] glm::vec3 look_forward() const;
    [[nodiscard]] std::string hud_status_line() const;
    [[nodiscard]] std::string weapon_name() const;
    [[nodiscard]] WarrenSpellPreset active_spell_preset() const;
    [[nodiscard]] glm::vec3 grid_to_world(Malazan::Vec2i coord, Malazan::ElevationLevel elev) const;

    [[nodiscard]] float map_half_extent() const { return 0.5f * 20.0f * kTileSize; }
    [[nodiscard]] float map_min_z() const { return -26.0f; }
    [[nodiscard]] float map_max_z() const { return 25.0f; }
    [[nodiscard]] ZoneId current_zone() const { return zone_at(player_.feet_pos); }
    [[nodiscard]] static ZoneId zone_at(const glm::vec3& pos);
    [[nodiscard]] static const char* zone_name(ZoneId z);
    [[nodiscard]] static glm::vec3 zone_fog_color(ZoneId z);
    [[nodiscard]] static float zone_fog_density(ZoneId z);
    [[nodiscard]] static glm::vec4 zone_sun_ambient(ZoneId z);
    [[nodiscard]] const std::vector<RampVolume>& ramps() const { return ramps_; }
    [[nodiscard]] const std::vector<LootDrop>& loot_drops() const { return loot_drops_; }
    [[nodiscard]] const std::array<RelicItem, 3>& equipped_relics() const { return equipped_relics_; }
    [[nodiscard]] const std::vector<RpgQuestState>& quests() const { return quests_; }
    [[nodiscard]] float relic_damage_mult() const;
    [[nodiscard]] float relic_posture_mult() const;
    [[nodiscard]] float relic_stress_decay_bonus() const;
    [[nodiscard]] float relic_mana_regen_bonus() const;
    [[nodiscard]] float relic_lifesteal_on_kill() const;
    [[nodiscard]] bool equip_relic_if_better(const RelicItem& item);
    [[nodiscard]] std::string active_quest_hud() const;
    [[nodiscard]] std::string side_quest_ecs_summary() const;

private:
    void resolve_player_movement(float dt, const PlayerInputState& input);
    void resolve_player_combat(float dt, const PlayerInputState& input);
    void start_melee_attack(MeleeAttackKind kind);
    void perform_melee_hit_check();
    void fire_projectile(WeaponSlot slot);
    void update_projectiles(float dt);
    void detonate_explosion(const glm::vec3& pos, float radius, float damage, WarrenSpellPreset preset, bool can_chain_gas, bool from_player = true, bool hostile_blast = false);
    void activate_wave(int wave_num);
    void advance_battle_phase(float dt);
    void finalize_battle(bool victory);
    void update_actors(float dt);
    void fire_actor_spell(const RpgActor& caster, const glm::vec3& target_pos, bool hostile_bomb = false);
    void update_skinning(float dt, float elapsed, SkinningUBO& skin_ubo);
    [[nodiscard]] bool segment_blocked_by_world(const glm::vec3& a, const glm::vec3& b) const;
    void damage_player(float raw_damage, const glm::vec3& attacker_pos, RpgActor* attacker, bool unblockable = false);
    void damage_actor(RpgActor& actor, float damage, const glm::vec3& knock_dir, float knock_speed, bool stagger, bool from_player = true, float posture_dmg = 0.0f, bool breaks_guard = false);
    void apply_posture_damage(RpgActor& actor, float posture_dmg);
    void emit_sfx(CombatSfxId id, float volume = 1.0f, const glm::vec3* world_pos = nullptr);
    void add_warren_stress(float amount);
    bool trigger_blade_infusion();
    bool trigger_shadow_blink();

    void init_quests_and_relics();
    void update_quests_and_loot(float dt);
    void spawn_loot_drop(const glm::vec3& world_pos, const RelicItem& item);
    void on_quest_completed(RpgQuestState& q);
    void apply_relic_max_hp();
    [[nodiscard]] float support_height_at(float x, float z, float current_y, float radius) const;
    [[nodiscard]] bool collides_building_wall(const glm::vec3& pos, float radius, float player_height) const;
    void resolve_circle_world_collision(glm::vec3& pos, glm::vec3* vel, float radius, float actor_height) const;

    Malazan::Registry reg_;
    Malazan::WorldManager world_;
    Malazan::WorldState state_;
    Malazan::BootstrapEntities boot_{};

    PlayerState player_{};
    std::vector<AABB3> buildings_;
    std::vector<RampVolume> ramps_;
    std::vector<AABB3> zone_floors_;
    std::vector<CylinderCollider> pillars_;
    std::vector<RpgGasLamp> gas_lamps_;
    std::vector<RpgActor> actors_;
    std::vector<RpgProjectile> projectiles_;
    std::vector<LootDrop> loot_drops_;
    std::array<RelicItem, 3> equipped_relics_{};
    std::vector<RpgQuestState> quests_;
    float base_max_hp_ = 140.0f;
    bool boss_defeated_ = false;
    std::vector<RpgVfxEvent> pending_vfx_;
    std::vector<RpgSfxEvent> pending_sfx_;

    glm::vec3 last_impact_pos_{0.0f, -40.0f, 0.0f};
    float impact_ring_timer_ = 0.0f;
    float impact_ring_radius_ = 1.0f;
    float regen_delay_ = 0.0f;
    BattlePhase battle_phase_ = BattlePhase::Briefing;
    int current_wave_ = 0;
    int next_wave_ = 1;
    float transition_timer_ = 0.0f;
    bool report_printed_ = false;
    BattleStats stats_{};

    struct SkinnedSlotTemplate {
        GltfSkeleton skeleton;
        size_t idle_clip = 0;
        size_t move_clip = 0;
        size_t attack_clip = 0;
    };
    std::vector<SkinnedSlotTemplate> actor_skeletons_;

    bool loaded_enemy_glb_ = false;
    bool loaded_boss_glb_ = false;
    bool loaded_ally_glb_ = false;
    bool loaded_weapon_glb_ = false;

    int locked_actor_idx_ = -1;
    int last_hit_actor_idx_ = -1;
    float last_hit_focus_timer_ = 0.0f;
    static constexpr int kMaxAttackTokens = 2;

    std::string last_event_msg_ = "Press [Enter] or LMB to Start";
};

} // namespace malazan3d
