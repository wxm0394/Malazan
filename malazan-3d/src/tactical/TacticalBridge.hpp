#pragma once

#include "core/Types.hpp"
#include "scene/ProceduralMesh.hpp"

#include "Core/GameBootstrap.hpp"
#include "Core/GameCommands.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace malazan3d {

struct TacticalVfxEvent {
    glm::vec3 world_pos{0.0f};
    WarrenSpellPreset preset = WarrenSpellPreset::BlueFireGas;
    float power = 1.0f;
};

struct TacticalActorVisual {
    Malazan::Entity entity = Malazan::NULL_ENTITY;
    uint32_t actor_joint = 0;
    uint32_t hp_joint = 0;
    glm::vec3 current_pos{0.0f};
    glm::vec3 target_pos{0.0f};
    float facing_yaw = 0.0f;
    float target_yaw = 0.0f;
    float hp_ratio = 1.0f;
    bool alive = true;
    bool initialized = false;
};

// Bridges the real header-only malazan-engine Sparse-Set ECS into the 3D Vulkan PBR + GPU particle renderer.
// Uses SkinningUBO joint slots [64..127] so --model / --demo-rig glTF skeletons [0..63] coexist with zero conflicts.
class TacticalBridge {
public:
    static constexpr float kTileSize = 1.45f;
    static constexpr float kUndergroundY = 0.04f;
    static constexpr float kStreetY = 0.06f;
    static constexpr float kRooftopY = 2.35f;

    static constexpr uint32_t kJointBase = 192;
    static constexpr uint32_t kMaxActorSlots = 24;
    static constexpr uint32_t kHpBarJointBase = kJointBase + kMaxActorSlots;      // 216..239
    static constexpr uint32_t kSelectionRingJoint = kHpBarJointBase + kMaxActorSlots; // 112
    static constexpr uint32_t kTargetRingJoint = kSelectionRingJoint + 1;         // 113
    static constexpr uint32_t kHoverTileJoint = kSelectionRingJoint + 2;          // 114

    TacticalBridge();

    // Bootstraps a new malazan-engine ECS tactical session (Kalam, Quick Ben, Claw, Rake, Darujhistan 20x20 map).
    void initialize();

    // Appends 3D Darujhistan rooftops, subtle tactical grid lines, stylized actor miniatures,
    // diegetic HP bars, and selection/target/hover rings into `scene` (once at startup).
    void append_tactical_geometry(CourtyardScene& scene);

    // Executes a real malazan-engine GameAction (movement, Warren spell, Moranth bomb, squad cycle, AI turns).
    // Returns true if the ECS state changed or logs were emitted.
    bool dispatch_action(Malazan::GameAction action);

    // Handles a 3D mouse click on a grid tile: targets enemy on tile, or steps controlled unit toward tile.
    bool handle_tile_click(Malazan::Vec2i tile);

    // Updates mouse hover tile (world_pos from Camera::screen_to_plane).
    void set_hover_world_pos(const std::optional<glm::vec3>& world_pos);

    // Advances visual interpolation and writes SkinningUBO joint slots [64..114].
    void update(float dt, float elapsed, SkinningUBO& skin_ubo);

    // Pops pending 3D GPU particle VFX bursts triggered by ECS spells/bombs.
    std::vector<TacticalVfxEvent> consume_vfx_events();

    // Coordinate conversion between 2D malazan-engine grid and 3D Vulkan world space.
    [[nodiscard]] glm::vec3 grid_to_world(Malazan::Vec2i coord, Malazan::ElevationLevel elev) const;
    [[nodiscard]] std::optional<Malazan::Vec2i> world_to_grid(const glm::vec3& world_pos) const;
    [[nodiscard]] static float elevation_to_y(Malazan::ElevationLevel elev);

    // Read-only state queries for HUD / camera focus / unit tests.
    [[nodiscard]] glm::vec3 controlled_world_pos() const;
    [[nodiscard]] std::string controlled_name() const;
    [[nodiscard]] int32_t controlled_hp() const;
    [[nodiscard]] int32_t controlled_max_hp() const;
    [[nodiscard]] Malazan::Vec2i controlled_coord() const;
    [[nodiscard]] Malazan::ElevationLevel controlled_elevation() const;
    [[nodiscard]] std::string selected_target_name() const;
    [[nodiscard]] int32_t selected_target_hp() const;
    [[nodiscard]] uint64_t turn_number() const { return state_.turn.global_tick_count; }
    [[nodiscard]] size_t alive_actor_count() const;
    [[nodiscard]] std::string latest_log() const;
    [[nodiscard]] std::string hud_status_line() const;

    [[nodiscard]] const Malazan::DarujhistanMap& active_map() const;

private:
    Malazan::GameContext make_context();
    void sync_actor_slots();
    uint32_t assign_slot_for_entity(Malazan::Entity e);

    [[nodiscard]] Malazan::Entity controlled_entity() const;

    mutable Malazan::Registry reg_;
    Malazan::WorldManager world_;
    Malazan::WorldState state_;
    Malazan::BootstrapEntities boot_{};

    Malazan::Entity selected_target_ = Malazan::NULL_ENTITY;
    Malazan::ElevationLevel view_elevation_ = Malazan::ElevationLevel::Rooftop;
    bool show_game_over_modal_ = false;
    bool show_epilogue_modal_ = false;
    std::vector<std::string> logs_;

    std::vector<TacticalActorVisual> actor_slots_;
    std::unordered_map<Malazan::Entity, uint32_t> entity_to_slot_;
    std::optional<Malazan::Vec2i> hover_tile_;
    std::vector<TacticalVfxEvent> pending_vfx_;
};

} // namespace malazan3d
