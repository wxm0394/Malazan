#include "tactical/TacticalBridge.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <glm/gtc/matrix_transform.hpp>

namespace malazan3d {

namespace {

constexpr float kPi = 3.14159265359f;

void append_box(
    MeshData& mesh,
    const glm::vec3& center,
    const glm::vec3& half_ext,
    const glm::vec4& color,
    const glm::vec4& material,
    uint32_t joint_idx = 0,
    bool skinned = false
) {
    struct Face {
        glm::vec3 n;
        glm::vec3 v[4];
    };
    const float x = half_ext.x, y = half_ext.y, z = half_ext.z;
    const Face faces[6] = {
        {{ 0, 1, 0}, {{-x, y,-z}, {-x, y, z}, { x, y, z}, { x, y,-z}}},
        {{ 0,-1, 0}, {{-x,-y, z}, {-x,-y,-z}, { x,-y,-z}, { x,-y, z}}},
        {{ 1, 0, 0}, {{ x,-y, z}, { x,-y,-z}, { x, y,-z}, { x, y, z}}},
        {{-1, 0, 0}, {{-x,-y,-z}, {-x,-y, z}, {-x, y, z}, {-x, y,-z}}},
        {{ 0, 0, 1}, {{-x,-y, z}, { x,-y, z}, { x, y, z}, {-x, y, z}}},
        {{ 0, 0,-1}, {{ x,-y,-z}, {-x,-y,-z}, {-x, y,-z}, { x, y,-z}}}
    };
    const glm::vec2 uvs[4] = {{0,0}, {1,0}, {1,1}, {0,1}};

    for (const auto& f : faces) {
        const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
        for (int i = 0; i < 4; ++i) {
            Vertex v{};
            v.position = center + f.v[i];
            v.normal = f.n;
            v.uv = uvs[i];
            v.base_color = color;
            v.material_params = material;
            if (skinned) {
                v.joints = {joint_idx, 0u, 0u, 0u};
                v.weights = {1.0f, 0.0f, 0.0f, 0.0f};
            }
            mesh.vertices.push_back(v);
        }
        mesh.indices.push_back(base + 0);
        mesh.indices.push_back(base + 1);
        mesh.indices.push_back(base + 2);
        mesh.indices.push_back(base + 0);
        mesh.indices.push_back(base + 2);
        mesh.indices.push_back(base + 3);
    }
}

void append_cylinder(
    MeshData& mesh,
    const glm::vec3& base_center,
    float radius_bottom,
    float radius_top,
    float height,
    int segments,
    const glm::vec4& color,
    const glm::vec4& material,
    uint32_t joint_idx,
    bool skinned
) {
    const uint32_t base_v = static_cast<uint32_t>(mesh.vertices.size());
    for (int i = 0; i <= segments; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(segments);
        const float ang = u * 2.0f * kPi;
        const float ca = std::cos(ang);
        const float sa = std::sin(ang);
        const glm::vec3 n = glm::normalize(glm::vec3(ca, (radius_bottom - radius_top) / std::max(height, 0.01f), sa));

        Vertex vb{};
        vb.position = base_center + glm::vec3(ca * radius_bottom, 0.0f, sa * radius_bottom);
        vb.normal = n;
        vb.uv = {u, 0.0f};
        vb.base_color = color;
        vb.material_params = material;
        if (skinned) {
            vb.joints = {joint_idx, 0u, 0u, 0u};
            vb.weights = {1.0f, 0.0f, 0.0f, 0.0f};
        }

        Vertex vt = vb;
        vt.position = base_center + glm::vec3(ca * radius_top, height, sa * radius_top);
        vt.uv = {u, 1.0f};

        mesh.vertices.push_back(vb);
        mesh.vertices.push_back(vt);
    }
    for (int i = 0; i < segments; ++i) {
        const uint32_t a = base_v + static_cast<uint32_t>(i * 2);
        const uint32_t b = a + 1;
        const uint32_t c = a + 2;
        const uint32_t d = a + 3;
        mesh.indices.push_back(a);
        mesh.indices.push_back(c);
        mesh.indices.push_back(b);
        mesh.indices.push_back(b);
        mesh.indices.push_back(c);
        mesh.indices.push_back(d);
    }
}

void append_ring(
    MeshData& mesh,
    float inner_r,
    float outer_r,
    float height,
    int segments,
    const glm::vec4& color,
    const glm::vec4& material,
    uint32_t joint_idx
) {
    const uint32_t base_v = static_cast<uint32_t>(mesh.vertices.size());
    for (int i = 0; i <= segments; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(segments);
        const float ang = u * 2.0f * kPi;
        const float ca = std::cos(ang);
        const float sa = std::sin(ang);

        Vertex vi{};
        vi.position = {ca * inner_r, height, sa * inner_r};
        vi.normal = {0.0f, 1.0f, 0.0f};
        vi.uv = {u, 0.0f};
        vi.base_color = color;
        vi.material_params = material;
        vi.joints = {joint_idx, 0u, 0u, 0u};
        vi.weights = {1.0f, 0.0f, 0.0f, 0.0f};

        Vertex vo = vi;
        vo.position = {ca * outer_r, height, sa * outer_r};
        vo.uv = {u, 1.0f};

        mesh.vertices.push_back(vi);
        mesh.vertices.push_back(vo);
    }
    for (int i = 0; i < segments; ++i) {
        const uint32_t a = base_v + static_cast<uint32_t>(i * 2);
        const uint32_t b = a + 1;
        const uint32_t c = a + 2;
        const uint32_t d = a + 3;
        mesh.indices.push_back(a);
        mesh.indices.push_back(b);
        mesh.indices.push_back(c);
        mesh.indices.push_back(b);
        mesh.indices.push_back(d);
        mesh.indices.push_back(c);
    }
}

glm::vec4 faction_primary_color(Malazan::Faction faction) {
    switch (faction) {
        case Malazan::Faction::Bridgeburners:      return {0.16f, 0.56f, 0.78f, 1.0f}; // Bridgeburner steel-blue
        case Malazan::Faction::ImperialClaw:       return {0.72f, 0.14f, 0.18f, 1.0f}; // Claw crimson
        case Malazan::Faction::TisteAndii:         return {0.22f, 0.14f, 0.36f, 1.0f}; // Moon's Spawn elder dark
        case Malazan::Faction::PhoenixInnCircle:   return {0.74f, 0.56f, 0.24f, 1.0f}; // Darujhistan ochre/gold
        case Malazan::Faction::TlanImass:          return {0.66f, 0.58f, 0.46f, 1.0f}; // Ancient bone/flint
        case Malazan::Faction::JaghutTyrantRaest:  return {0.24f, 0.72f, 0.62f, 1.0f}; // Omtose Phellack ice-jade
        case Malazan::Faction::ShadowThrone:       return {0.42f, 0.16f, 0.68f, 1.0f}; // Meanas shadow
        case Malazan::Faction::ChaosVoidDemons:    return {0.90f, 0.28f, 0.08f, 1.0f}; // Chaos flame
        default:                                   return {0.36f, 0.44f, 0.52f, 1.0f}; // City guard slate
    }
}

glm::vec4 faction_accent_color(Malazan::Faction faction) {
    switch (faction) {
        case Malazan::Faction::Bridgeburners:      return {0.22f, 0.88f, 1.00f, 1.0f}; // Blue-fire sigil
        case Malazan::Faction::ImperialClaw:       return {1.00f, 0.22f, 0.28f, 1.0f}; // Blood-crimson glow
        case Malazan::Faction::TisteAndii:         return {0.64f, 0.38f, 1.00f, 1.0f}; // Dragnipur violet
        case Malazan::Faction::PhoenixInnCircle:   return {1.00f, 0.80f, 0.32f, 1.0f}; // Warm lantern gold
        default:                                   return {0.62f, 0.78f, 0.92f, 1.0f};
    }
}

bool is_hostile_faction(Malazan::Faction f) {
    return f == Malazan::Faction::ImperialClaw ||
           f == Malazan::Faction::JaghutTyrantRaest ||
           f == Malazan::Faction::ChaosVoidDemons ||
           f == Malazan::Faction::CityAssassinsGuild ||
           f == Malazan::Faction::ShadowThrone;
}

} // namespace

TacticalBridge::TacticalBridge() {
    actor_slots_.resize(kMaxActorSlots);
    for (uint32_t i = 0; i < kMaxActorSlots; ++i) {
        actor_slots_[i].actor_joint = kJointBase + i;
        actor_slots_[i].hp_joint = kHpBarJointBase + i;
    }
}

void TacticalBridge::initialize() {
    reg_ = Malazan::Registry{};
    world_ = Malazan::WorldManager::create_darujhistan_world();
    state_ = Malazan::WorldState{};
    logs_.clear();
    entity_to_slot_.clear();
    pending_vfx_.clear();
    show_game_over_modal_ = false;
    show_epilogue_modal_ = false;

    for (auto& slot : actor_slots_) {
        slot.entity = Malazan::NULL_ENTITY;
        slot.alive = false;
        slot.initialized = false;
    }

    boot_ = Malazan::GameBootstrap::new_game(reg_, world_, state_);
    selected_target_ = boot_.claw_agent;
    view_elevation_ = Malazan::ElevationLevel::Rooftop;

    sync_actor_slots();
    logs_.push_back("[Tactical3D] 达鲁基斯坦战棋 ECS 已上线 — 卡拉姆 & 快本小队就位，左键点击地格移动/锁定，[F]沃伦法术 [G]莫兰斯炸药 [Y]切小队");
}

Malazan::GameContext TacticalBridge::make_context() {
    return Malazan::GameContext{
        reg_,
        &world_,
        nullptr,
        state_,
        boot_.kalam,
        boot_.quick_ben,
        boot_.claw_agent,
        selected_target_,
        view_elevation_,
        show_game_over_modal_,
        show_epilogue_modal_,
        logs_
    };
}

float TacticalBridge::elevation_to_y(Malazan::ElevationLevel elev) {
    switch (elev) {
        case Malazan::ElevationLevel::Underground: return kUndergroundY;
        case Malazan::ElevationLevel::Rooftop:     return kRooftopY;
        case Malazan::ElevationLevel::Street:
        default:                                   return kStreetY;
    }
}

const Malazan::DarujhistanMap& TacticalBridge::active_map() const {
    return world_.active_map();
}

glm::vec3 TacticalBridge::grid_to_world(Malazan::Vec2i coord, Malazan::ElevationLevel elev) const {
    const auto& m = active_map();
    const float half_w = 0.5f * static_cast<float>(m.width() - 1);
    const float half_h = 0.5f * static_cast<float>(m.height() - 1);
    return {
        (static_cast<float>(coord.x) - half_w) * kTileSize,
        elevation_to_y(elev),
        (static_cast<float>(coord.y) - half_h) * kTileSize
    };
}

std::optional<Malazan::Vec2i> TacticalBridge::world_to_grid(const glm::vec3& world_pos) const {
    const auto& m = active_map();
    const float half_w = 0.5f * static_cast<float>(m.width() - 1);
    const float half_h = 0.5f * static_cast<float>(m.height() - 1);
    const int32_t gx = static_cast<int32_t>(std::lround((world_pos.x / kTileSize) + half_w));
    const int32_t gy = static_cast<int32_t>(std::lround((world_pos.z / kTileSize) + half_h));
    const Malazan::Vec2i c{gx, gy};
    if (!m.in_bounds(c)) {
        return std::nullopt;
    }
    return c;
}

uint32_t TacticalBridge::assign_slot_for_entity(Malazan::Entity e) {
    auto it = entity_to_slot_.find(e);
    if (it != entity_to_slot_.end()) {
        return it->second;
    }
    for (uint32_t i = 0; i < kMaxActorSlots; ++i) {
        if (actor_slots_[i].entity == Malazan::NULL_ENTITY) {
            actor_slots_[i].entity = e;
            actor_slots_[i].initialized = false;
            entity_to_slot_[e] = i;
            return i;
        }
    }
    return kMaxActorSlots;
}

void TacticalBridge::sync_actor_slots() {
    const auto active_sec = world_.active_sector_id();
    for (auto& slot : actor_slots_) {
        slot.alive = false;
    }

    for (auto [e, pos, act] : reg_.view<Malazan::PositionComponent, Malazan::ActorComponent>()) {
        if (pos.sector != active_sec) {
            continue;
        }
        const uint32_t idx = assign_slot_for_entity(e);
        if (idx >= kMaxActorSlots) {
            continue;
        }
        auto& slot = actor_slots_[idx];
        const glm::vec3 dst = grid_to_world(pos.coord, pos.elevation);
        if (!slot.initialized) {
            slot.current_pos = dst;
            slot.target_pos = dst;
            slot.initialized = true;
        } else {
            const glm::vec3 move_vec = dst - slot.target_pos;
            if (glm::length(glm::vec2(move_vec.x, move_vec.z)) > 0.05f) {
                slot.target_yaw = std::atan2(move_vec.x, move_vec.z);
            }
            slot.target_pos = dst;
        }
        slot.alive = act.is_alive && act.hp > 0;
        slot.hp_ratio = (act.max_hp > 0)
            ? std::clamp(static_cast<float>(act.hp) / static_cast<float>(act.max_hp), 0.0f, 1.0f)
            : 0.0f;
    }
}

void TacticalBridge::append_tactical_geometry(CourtyardScene& scene) {
    const auto& m = active_map();
    const int32_t w = m.width();
    const int32_t h = m.height();

    // 1. Subtle brass/slate tactical grid borders across the Darujhistan 20x20 plaza
    const float grid_w = static_cast<float>(w) * kTileSize;
    const float grid_h = static_cast<float>(h) * kTileSize;
    const float half_x = 0.5f * grid_w;
    const float half_z = 0.5f * grid_h;
    const glm::vec4 line_col{0.24f, 0.36f, 0.44f, 1.0f};
    const glm::vec4 line_mat{0.55f, 0.25f, 0.08f, 0.0f};

    for (int32_t x = 0; x <= w; ++x) {
        const float wx = -half_x + static_cast<float>(x) * kTileSize;
        append_box(scene.mesh, {wx, 0.035f, 0.0f}, {0.018f, 0.008f, half_z}, line_col, line_mat);
    }
    for (int32_t y = 0; y <= h; ++y) {
        const float wz = -half_z + static_cast<float>(y) * kTileSize;
        append_box(scene.mesh, {0.0f, 0.035f, wz}, {half_x, 0.008f, 0.018f}, line_col, line_mat);
    }

    // 2. Real DarujhistanMap 3D Rooftop buildings, stone parapets, and blue-fire gas lamps
    const glm::vec4 wall_col{0.34f, 0.37f, 0.42f, 1.0f};
    const glm::vec4 wall_mat{0.82f, 0.04f, 0.0f, 2.0f}; // Gothic limestone texture
    const glm::vec4 roof_col{0.22f, 0.28f, 0.36f, 1.0f};
    const glm::vec4 roof_mat{0.62f, 0.08f, 0.0f, 1.0f}; // Wet slate rooftop
    const glm::vec4 lamp_col{0.18f, 0.85f, 1.00f, 1.0f};
    const glm::vec4 lamp_mat{0.20f, 0.10f, 2.20f, 3.0f}; // Emissive blue-fire lantern

    for (int32_t y = 0; y < h; ++y) {
        for (int32_t x = 0; x < w; ++x) {
            const Malazan::Vec2i c{x, y};
            const auto& roof = m.get_cell(c, Malazan::ElevationLevel::Rooftop);
            const auto& street = m.get_cell(c, Malazan::ElevationLevel::Street);

            if (roof.terrain == Malazan::TileTerrain::SlateRooftop ||
                roof.terrain == Malazan::TileTerrain::FlatTerrace) {
                const glm::vec3 p = grid_to_world(c, Malazan::ElevationLevel::Street);
                // Building stone body
                append_box(
                    scene.mesh,
                    {p.x, kRooftopY * 0.5f, p.z},
                    {kTileSize * 0.48f, kRooftopY * 0.5f, kTileSize * 0.48f},
                    wall_col,
                    wall_mat
                );
                // Slightly overhanging slate roof cap
                append_box(
                    scene.mesh,
                    {p.x, kRooftopY - 0.06f, p.z},
                    {kTileSize * 0.50f, 0.07f, kTileSize * 0.50f},
                    roof_col,
                    roof_mat
                );
            } else if (street.has_gas_lamp) {
                const glm::vec3 p = grid_to_world(c, Malazan::ElevationLevel::Street);
                append_cylinder(scene.mesh, p, 0.08f, 0.05f, 1.65f, 8, {0.16f, 0.18f, 0.22f, 1.0f}, {0.35f, 0.75f, 0.0f, 0.0f}, 0, false);
                append_box(scene.mesh, p + glm::vec3(0.0f, 1.78f, 0.0f), {0.14f, 0.16f, 0.14f}, lamp_col, lamp_mat);
            }
        }
    }

    // 3. Stylized 3D Tactical Actor Miniatures + Diegetic HP Bars (driven by SkinningUBO slots 64..111)
    for (uint32_t i = 0; i < kMaxActorSlots; ++i) {
        const uint32_t j_actor = kJointBase + i;
        const uint32_t j_hp = kHpBarJointBase + i;

        Malazan::Faction faction = Malazan::Faction::NeutralCivilians;
        if (actor_slots_[i].entity != Malazan::NULL_ENTITY && reg_.has<Malazan::ActorComponent>(actor_slots_[i].entity)) {
            faction = reg_.get<Malazan::ActorComponent>(actor_slots_[i].entity).faction;
        }

        const glm::vec4 body_col = faction_primary_color(faction);
        const glm::vec4 accent_col = faction_accent_color(faction);
        const glm::vec4 armor_mat{0.38f, 0.35f, 0.02f, 0.0f};
        const glm::vec4 accent_mat{0.25f, 0.50f, 1.45f, 3.0f};
        const glm::vec4 plinth_col{0.18f, 0.20f, 0.24f, 1.0f};
        const glm::vec4 plinth_mat{0.45f, 0.55f, 0.0f, 0.0f};

        // Sculpted tactical miniature base plinth
        append_cylinder(scene.mesh, {0.0f, 0.0f, 0.0f}, 0.44f, 0.38f, 0.12f, 12, plinth_col, plinth_mat, j_actor, true);
        // Cloak / torso cone
        append_cylinder(scene.mesh, {0.0f, 0.12f, 0.0f}, 0.30f, 0.20f, 0.88f, 10, body_col, armor_mat, j_actor, true);
        // Shoulders / mantle
        append_box(scene.mesh, {0.0f, 0.96f, 0.0f}, {0.30f, 0.10f, 0.18f}, body_col, armor_mat, j_actor, true);
        // Hooded head / helm
        append_box(scene.mesh, {0.0f, 1.22f, 0.0f}, {0.15f, 0.16f, 0.15f}, {0.72f, 0.66f, 0.60f, 1.0f}, {0.65f, 0.05f, 0.0f, 0.0f}, j_actor, true);
        // Glowing faction shoulder/weapon sigil (forward facing +Z)
        append_box(scene.mesh, {0.26f, 0.88f, 0.20f}, {0.05f, 0.42f, 0.05f}, accent_col, accent_mat, j_actor, true);

        // Diegetic 3D HP bar above unit (unit-width 0.90m, scaled dynamically along X by hp_ratio)
        const glm::vec4 hp_col = is_hostile_faction(faction)
            ? glm::vec4(0.98f, 0.20f, 0.22f, 1.0f)
            : glm::vec4(0.18f, 0.92f, 0.62f, 1.0f);
        append_box(scene.mesh, {0.0f, 0.0f, 0.0f}, {0.45f, 0.045f, 0.045f}, hp_col, {0.20f, 0.0f, 1.80f, 3.0f}, j_hp, true);
    }

    // 4. Tactical selection ring (cyan), target reticle ring (crimson), hover frame (gold)
    append_ring(scene.mesh, 0.48f, 0.62f, 0.05f, 24, {0.15f, 0.92f, 1.00f, 1.0f}, {0.2f, 0.0f, 2.4f, 3.0f}, kSelectionRingJoint);
    append_ring(scene.mesh, 0.50f, 0.66f, 0.06f, 24, {1.00f, 0.20f, 0.24f, 1.0f}, {0.2f, 0.0f, 2.6f, 3.0f}, kTargetRingJoint);
    append_ring(scene.mesh, 0.52f, 0.60f, 0.04f, 4,  {1.00f, 0.82f, 0.24f, 1.0f}, {0.2f, 0.0f, 1.8f, 3.0f}, kHoverTileJoint);
}

bool TacticalBridge::dispatch_action(Malazan::GameAction action) {
    const size_t prev_log_count = logs_.size();
    const uint64_t prev_turn = state_.turn.global_tick_count;

    auto ctx = make_context();
    Malazan::GameCommands::execute(action, ctx);

    // Emit 3D GPU particle VFX bursts for Warren spells, Moranth explosives, and assassinations
    auto resolve_vfx_target = [&]() -> glm::vec3 {
        if (selected_target_ != Malazan::NULL_ENTITY &&
            reg_.has<Malazan::PositionComponent>(selected_target_)) {
            const auto& p = reg_.get<Malazan::PositionComponent>(selected_target_);
            return grid_to_world(p.coord, p.elevation) + glm::vec3(0.0f, 0.9f, 0.0f);
        }
        return controlled_world_pos() + glm::vec3(0.0f, 1.0f, 0.0f);
    };

    switch (action) {
        case Malazan::GameAction::CastWarren:
        case Malazan::GameAction::SquadCombo:
            pending_vfx_.push_back({resolve_vfx_target(), WarrenSpellPreset::MeanasShadow, 1.25f});
            break;
        case Malazan::GameAction::ThrowMoranth:
        case Malazan::GameAction::ThrowCusser:
        case Malazan::GameAction::DeployMine:
            pending_vfx_.push_back({resolve_vfx_target(), WarrenSpellPreset::TelasFirestorm, 1.45f});
            break;
        case Malazan::GameAction::PlungingAmbush:
        case Malazan::GameAction::DragnipurExecution:
        case Malazan::GameAction::AzathSeal:
            pending_vfx_.push_back({resolve_vfx_target(), WarrenSpellPreset::BlueFireGas, 1.15f});
            break;
        default:
            break;
    }

    sync_actor_slots();

    for (size_t i = prev_log_count; i < logs_.size(); ++i) {
        std::cout << "[ECS] " << logs_[i] << "\n";
    }

    return (logs_.size() > prev_log_count) || (state_.turn.global_tick_count != prev_turn);
}

bool TacticalBridge::handle_tile_click(Malazan::Vec2i tile) {
    if (!active_map().in_bounds(tile)) {
        return false;
    }

    // 1. If an alive actor (non-controlled) is standing on the clicked tile, select it as target
    const auto active_sec = world_.active_sector_id();
    const Malazan::Entity ctrl = make_context().controlled();
    for (auto [e, pos, act] : reg_.view<Malazan::PositionComponent, Malazan::ActorComponent>()) {
        if (pos.sector == active_sec && act.is_alive && pos.coord == tile && e != ctrl) {
            selected_target_ = e;
            logs_.push_back("[Tactical3D] 锁定目标: " + act.name + " (HP " + std::to_string(act.hp) + "/" + std::to_string(act.max_hp) + ")");
            std::cout << "[ECS] " << logs_.back() << "\n";
            return true;
        }
    }

    // 2. Otherwise step controlled unit one cardinal tile toward the clicked tile
    if (ctrl == Malazan::NULL_ENTITY || !reg_.has<Malazan::PositionComponent>(ctrl)) {
        return false;
    }
    const auto cur = reg_.get<Malazan::PositionComponent>(ctrl).coord;
    const int32_t dx = tile.x - cur.x;
    const int32_t dy = tile.y - cur.y;
    if (dx == 0 && dy == 0) {
        return dispatch_action(Malazan::GameAction::Wait);
    }

    Malazan::GameAction move_act = Malazan::GameAction::Wait;
    if (std::abs(dx) >= std::abs(dy)) {
        move_act = (dx > 0) ? Malazan::GameAction::MoveEast : Malazan::GameAction::MoveWest;
    } else {
        move_act = (dy > 0) ? Malazan::GameAction::MoveSouth : Malazan::GameAction::MoveNorth;
    }
    return dispatch_action(move_act);
}

void TacticalBridge::set_hover_world_pos(const std::optional<glm::vec3>& world_pos) {
    if (!world_pos.has_value()) {
        hover_tile_ = std::nullopt;
        return;
    }
    hover_tile_ = world_to_grid(*world_pos);
}

void TacticalBridge::update(float dt, float elapsed, SkinningUBO& skin_ubo) {
    const float smooth = 1.0f - std::exp(-12.0f * std::clamp(dt, 0.0f, 0.1f));
    const glm::mat4 hidden_mat = glm::scale(glm::translate(glm::mat4(1.0f), {0.0f, -40.0f, 0.0f}), glm::vec3(0.001f));

    for (uint32_t i = 0; i < kMaxActorSlots; ++i) {
        auto& slot = actor_slots_[i];
        if (!slot.initialized || !slot.alive) {
            skin_ubo.joint_matrices[slot.actor_joint] = hidden_mat;
            skin_ubo.joint_matrices[slot.hp_joint] = hidden_mat;
            continue;
        }

        slot.current_pos = glm::mix(slot.current_pos, slot.target_pos, smooth);
        // Smooth shortest-angle yaw interpolation
        float dyaw = slot.target_yaw - slot.facing_yaw;
        while (dyaw > kPi) dyaw -= 2.0f * kPi;
        while (dyaw < -kPi) dyaw += 2.0f * kPi;
        slot.facing_yaw += dyaw * smooth;

        const float bob = 0.025f * std::sin(elapsed * 2.8f + static_cast<float>(i) * 1.1f);
        glm::mat4 m = glm::translate(glm::mat4(1.0f), slot.current_pos + glm::vec3(0.0f, bob, 0.0f));
        m = glm::rotate(m, slot.facing_yaw, glm::vec3(0.0f, 1.0f, 0.0f));
        skin_ubo.joint_matrices[slot.actor_joint] = m;

        // Diegetic HP bar hovering above actor's head
        glm::mat4 hp_m = glm::translate(glm::mat4(1.0f), slot.current_pos + glm::vec3(0.0f, 1.62f + bob, 0.0f));
        hp_m = glm::scale(hp_m, glm::vec3(std::max(0.05f, slot.hp_ratio), 1.0f, 1.0f));
        skin_ubo.joint_matrices[slot.hp_joint] = hp_m;
    }

    // Active controlled unit selection ring
    const Malazan::Entity ctrl = make_context().controlled();
    auto ctrl_it = entity_to_slot_.find(ctrl);
    if (ctrl_it != entity_to_slot_.end() && actor_slots_[ctrl_it->second].alive) {
        const float pulse = 1.0f + 0.07f * std::sin(elapsed * 5.0f);
        glm::mat4 sel = glm::translate(glm::mat4(1.0f), actor_slots_[ctrl_it->second].current_pos);
        sel = glm::rotate(sel, elapsed * 1.1f, glm::vec3(0.0f, 1.0f, 0.0f));
        sel = glm::scale(sel, glm::vec3(pulse, 1.0f, pulse));
        skin_ubo.joint_matrices[kSelectionRingJoint] = sel;
    } else {
        skin_ubo.joint_matrices[kSelectionRingJoint] = hidden_mat;
    }

    // Selected target crimson ring
    auto tgt_it = entity_to_slot_.find(selected_target_);
    if (tgt_it != entity_to_slot_.end() && actor_slots_[tgt_it->second].alive) {
        const float pulse = 1.0f + 0.09f * std::sin(elapsed * 6.5f);
        glm::mat4 tgt = glm::translate(glm::mat4(1.0f), actor_slots_[tgt_it->second].current_pos);
        tgt = glm::rotate(tgt, -elapsed * 1.6f, glm::vec3(0.0f, 1.0f, 0.0f));
        tgt = glm::scale(tgt, glm::vec3(pulse, 1.0f, pulse));
        skin_ubo.joint_matrices[kTargetRingJoint] = tgt;
    } else {
        skin_ubo.joint_matrices[kTargetRingJoint] = hidden_mat;
    }

    // Mouse-hover tile highlight frame
    if (hover_tile_.has_value()) {
        const auto& roof = active_map().get_cell(*hover_tile_, Malazan::ElevationLevel::Rooftop);
        const bool has_roof = (roof.terrain == Malazan::TileTerrain::SlateRooftop ||
                               roof.terrain == Malazan::TileTerrain::FlatTerrace);
        const glm::vec3 hp = grid_to_world(*hover_tile_, has_roof ? Malazan::ElevationLevel::Rooftop : Malazan::ElevationLevel::Street);
        glm::mat4 hm = glm::translate(glm::mat4(1.0f), hp);
        hm = glm::rotate(hm, 0.7853982f, glm::vec3(0.0f, 1.0f, 0.0f)); // Align 4-segment diamond to square tile
        skin_ubo.joint_matrices[kHoverTileJoint] = hm;
    } else {
        skin_ubo.joint_matrices[kHoverTileJoint] = hidden_mat;
    }
}

std::vector<TacticalVfxEvent> TacticalBridge::consume_vfx_events() {
    std::vector<TacticalVfxEvent> out;
    out.swap(pending_vfx_);
    return out;
}

Malazan::Entity TacticalBridge::controlled_entity() const {
    Malazan::Entity active = Malazan::SquadTacticsSystem::get_active_member(state_, reg_);
    if (active != Malazan::NULL_ENTITY &&
        reg_.has<Malazan::ActorComponent>(active) &&
        reg_.get<Malazan::ActorComponent>(active).is_alive &&
        reg_.has<Malazan::PositionComponent>(active)) {
        return active;
    }
    return boot_.kalam;
}

glm::vec3 TacticalBridge::controlled_world_pos() const {
    const Malazan::Entity ctrl = controlled_entity();
    if (ctrl != Malazan::NULL_ENTITY && reg_.has<Malazan::PositionComponent>(ctrl)) {
        const auto& p = reg_.get<Malazan::PositionComponent>(ctrl);
        return grid_to_world(p.coord, p.elevation);
    }
    return {0.0f, kStreetY, 0.0f};
}

std::string TacticalBridge::controlled_name() const {
    const Malazan::Entity ctrl = controlled_entity();
    if (ctrl != Malazan::NULL_ENTITY && reg_.has<Malazan::ActorComponent>(ctrl)) {
        return reg_.get<Malazan::ActorComponent>(ctrl).name;
    }
    return "None";
}

int32_t TacticalBridge::controlled_hp() const {
    const Malazan::Entity ctrl = controlled_entity();
    if (ctrl != Malazan::NULL_ENTITY && reg_.has<Malazan::ActorComponent>(ctrl)) {
        return reg_.get<Malazan::ActorComponent>(ctrl).hp;
    }
    return 0;
}

int32_t TacticalBridge::controlled_max_hp() const {
    const Malazan::Entity ctrl = controlled_entity();
    if (ctrl != Malazan::NULL_ENTITY && reg_.has<Malazan::ActorComponent>(ctrl)) {
        return reg_.get<Malazan::ActorComponent>(ctrl).max_hp;
    }
    return 0;
}

Malazan::Vec2i TacticalBridge::controlled_coord() const {
    const Malazan::Entity ctrl = controlled_entity();
    if (ctrl != Malazan::NULL_ENTITY && reg_.has<Malazan::PositionComponent>(ctrl)) {
        return reg_.get<Malazan::PositionComponent>(ctrl).coord;
    }
    return {0, 0};
}

Malazan::ElevationLevel TacticalBridge::controlled_elevation() const {
    const Malazan::Entity ctrl = controlled_entity();
    if (ctrl != Malazan::NULL_ENTITY && reg_.has<Malazan::PositionComponent>(ctrl)) {
        return reg_.get<Malazan::PositionComponent>(ctrl).elevation;
    }
    return Malazan::ElevationLevel::Street;
}

std::string TacticalBridge::selected_target_name() const {
    if (selected_target_ != Malazan::NULL_ENTITY && reg_.has<Malazan::ActorComponent>(selected_target_)) {
        return reg_.get<Malazan::ActorComponent>(selected_target_).name;
    }
    return "None";
}

int32_t TacticalBridge::selected_target_hp() const {
    if (selected_target_ != Malazan::NULL_ENTITY && reg_.has<Malazan::ActorComponent>(selected_target_)) {
        return reg_.get<Malazan::ActorComponent>(selected_target_).hp;
    }
    return 0;
}

size_t TacticalBridge::alive_actor_count() const {
    size_t count = 0;
    for (const auto& s : actor_slots_) {
        if (s.alive) ++count;
    }
    return count;
}

std::string TacticalBridge::latest_log() const {
    if (logs_.empty()) return "";
    return logs_.back();
}

std::string TacticalBridge::hud_status_line() const {
    char buf[256];
    std::snprintf(
        buf,
        sizeof(buf),
        "Tick %llu | %s (%d/%d HP) | Target: %s (%d HP)",
        static_cast<unsigned long long>(state_.turn.global_tick_count),
        controlled_name().c_str(),
        controlled_hp(),
        controlled_max_hp(),
        selected_target_name().c_str(),
        selected_target_hp()
    );
    return std::string(buf);
}

} // namespace malazan3d
