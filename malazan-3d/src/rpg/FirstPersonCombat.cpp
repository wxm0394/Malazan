#include "rpg/FirstPersonCombat.hpp"
#include "Story/SideQuestSystem.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <glm/gtc/matrix_transform.hpp>

namespace malazan3d {

namespace {

constexpr float kPi = 3.14159265359f;
constexpr float kGravity = 20.5f;
constexpr float kJumpSpeed = 8.8f;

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


void append_ramp_prism(
    MeshData& mesh,
    const RampVolume& r,
    float base_y,
    const glm::vec4& top_col,
    const glm::vec4& top_mat,
    const glm::vec4& side_col,
    const glm::vec4& side_mat
) {
    const float x0 = r.min_xz.x, x1 = r.max_xz.x;
    const float z0 = r.min_xz.y, z1 = r.max_xz.y;
    // Corners of the sloped top quad (y varies along z if along_z, else along x)
    const float y00 = r.y_start;
    const float y10 = r.along_z ? r.y_start : r.y_end;
    const float y01 = r.along_z ? r.y_end   : r.y_start;
    const float y11 = r.y_end;

    auto push_quad = [&](const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3,
                         const glm::vec3& n, const glm::vec4& col, const glm::vec4& mat) {
        const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
        const glm::vec2 uvs[4] = {{0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f}};
        const glm::vec3 pts[4] = {p0, p1, p2, p3};
        for (int i = 0; i < 4; ++i) {
            Vertex v{};
            v.position = pts[i];
            v.normal = n;
            v.uv = uvs[i];
            v.base_color = col;
            v.material_params = mat;
            mesh.vertices.push_back(v);
        }
        mesh.indices.push_back(base + 0);
        mesh.indices.push_back(base + 1);
        mesh.indices.push_back(base + 2);
        mesh.indices.push_back(base + 0);
        mesh.indices.push_back(base + 2);
        mesh.indices.push_back(base + 3);
    };

    const glm::vec3 t00{x0, y00, z0};
    const glm::vec3 t10{x1, y10, z0};
    const glm::vec3 t11{x1, y11, z1};
    const glm::vec3 t01{x0, y01, z1};
    const glm::vec3 n_top = glm::normalize(glm::cross(t01 - t00, t10 - t00));
    push_quad(t00, t01, t11, t10, n_top, top_col, top_mat);

    // Side skirts down to base_y so ramps look solid from all angles
    const glm::vec3 b00{x0, base_y, z0};
    const glm::vec3 b10{x1, base_y, z0};
    const glm::vec3 b11{x1, base_y, z1};
    const glm::vec3 b01{x0, base_y, z1};
    push_quad(b00, b01, t01, t00, {-1.0f, 0.0f, 0.0f}, side_col, side_mat);
    push_quad(b11, b10, t10, t11, { 1.0f, 0.0f, 0.0f}, side_col, side_mat);
    push_quad(b10, b00, t00, t10, { 0.0f, 0.0f,-1.0f}, side_col, side_mat);
    push_quad(b01, b11, t11, t01, { 0.0f, 0.0f, 1.0f}, side_col, side_mat);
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
        case Malazan::Faction::Bridgeburners:      return {0.13f, 0.21f, 0.26f, 1.0f}; // Weathered slate-iron
        case Malazan::Faction::ImperialClaw:       return {0.26f, 0.07f, 0.09f, 1.0f}; // Dried oxblood-crimson
        case Malazan::Faction::TisteAndii:         return {0.10f, 0.08f, 0.15f, 1.0f}; // Obsidian-violet
        case Malazan::Faction::PhoenixInnCircle:   return {0.25f, 0.19f, 0.12f, 1.0f}; // Dark leather-umber
        case Malazan::Faction::TlanImass:          return {0.24f, 0.21f, 0.17f, 1.0f}; // Ancient bone-ash
        case Malazan::Faction::JaghutTyrantRaest:  return {0.13f, 0.26f, 0.24f, 1.0f}; // Glacial jade-slate
        case Malazan::Faction::ShadowThrone:       return {0.16f, 0.09f, 0.24f, 1.0f}; // Shadow-cloth
        case Malazan::Faction::ChaosVoidDemons:    return {0.36f, 0.11f, 0.06f, 1.0f}; // Charred ember
        default:                                   return {0.16f, 0.18f, 0.21f, 1.0f}; // Charcoal guard
    }
}

glm::vec4 faction_accent_color(Malazan::Faction faction) {
    switch (faction) {
        case Malazan::Faction::Bridgeburners:      return {0.20f, 0.58f, 0.74f, 1.0f};
        case Malazan::Faction::ImperialClaw:       return {0.82f, 0.18f, 0.14f, 1.0f};
        case Malazan::Faction::TisteAndii:         return {0.44f, 0.26f, 0.68f, 1.0f};
        case Malazan::Faction::PhoenixInnCircle:   return {0.78f, 0.54f, 0.20f, 1.0f};
        default:                                   return {0.42f, 0.52f, 0.62f, 1.0f};
    }
}

bool is_hostile_faction(Malazan::Faction f) {
    return f == Malazan::Faction::ImperialClaw ||
           f == Malazan::Faction::JaghutTyrantRaest ||
           f == Malazan::Faction::ChaosVoidDemons ||
           f == Malazan::Faction::CityAssassinsGuild ||
           f == Malazan::Faction::ShadowThrone;
}

float wrap_angle(float a) {
    while (a > kPi) a -= 2.0f * kPi;
    while (a < -kPi) a += 2.0f * kPi;
    return a;
}

} // namespace

glm::vec3 FirstPersonCombat::grid_to_world(Malazan::Vec2i coord, Malazan::ElevationLevel elev) const {
    const auto& m = world_.active_map();
    const float half_w = 0.5f * static_cast<float>(m.width() - 1);
    const float half_h = 0.5f * static_cast<float>(m.height() - 1);
    const float y = (elev == Malazan::ElevationLevel::Rooftop) ? kRooftopY : kStreetY;
    return {
        (static_cast<float>(coord.x) - half_w) * kTileSize,
        y,
        (static_cast<float>(coord.y) - half_h) * kTileSize
    };
}

void FirstPersonCombat::initialize() {
    reg_ = Malazan::Registry{};
    world_ = Malazan::WorldManager::create_darujhistan_world();
    state_ = Malazan::WorldState{};
    boot_ = Malazan::GameBootstrap::new_game(reg_, world_, state_);

    buildings_.clear();
    ramps_.clear();
    zone_floors_.clear();
    pillars_.clear();
    gas_lamps_.clear();
    actors_.clear();
    pending_vfx_.clear();
    projectiles_.assign(kMaxProjectiles, RpgProjectile{});
    for (uint32_t i = 0; i < kMaxProjectiles; ++i) {
        projectiles_[i].joint_idx = kProjectileJointBase + i;
    }
    loot_drops_.assign(kMaxLootDrops, LootDrop{});
    for (uint32_t i = 0; i < kMaxLootDrops; ++i) {
        loot_drops_[i].joint_idx = kLootJointBase + i;
    }
    init_quests_and_relics();

    // Register exact colliders for the 8 Gothic colonnade pillars + central Azath pedestal from build_darujhistan_courtyard()
    constexpr float kColonnadeR = 10.5f;
    for (int i = 0; i < 8; ++i) {
        const float angle = static_cast<float>(i) * (2.0f * 3.1415926535f / 8.0f) + 3.1415926535f / 8.0f;
        pillars_.push_back(CylinderCollider{
            {std::cos(angle) * kColonnadeR, std::sin(angle) * kColonnadeR},
            0.78f,
            6.5f
        });
    }
    pillars_.push_back(CylinderCollider{{0.0f, 0.0f}, 0.85f, 1.45f});

    // Extract real DarujhistanMap rooftops & gas lamps as 3D colliders (seamless 0.50 tile, keep inner courtyard arena open)
    const auto& m = world_.active_map();
    const float half_tile = kTileSize * 0.50f;
    for (int32_t y = 0; y < m.height(); ++y) {
        for (int32_t x = 0; x < m.width(); ++x) {
            const Malazan::Vec2i c{x, y};
            const auto& roof = m.get_cell(c, Malazan::ElevationLevel::Rooftop);
            const auto& street = m.get_cell(c, Malazan::ElevationLevel::Street);
            if (roof.terrain == Malazan::TileTerrain::SlateRooftop ||
                roof.terrain == Malazan::TileTerrain::FlatTerrace) {
                const glm::vec3 p = grid_to_world(c, Malazan::ElevationLevel::Street);
                // Keep inner combat arena (radius < 11.4m) clear so rooftops never clip into the colonnade
                if (glm::length(glm::vec2(p.x, p.z)) >= 11.4f && std::abs(p.x) >= 4.4f) {
                    buildings_.push_back(AABB3{
                        {p.x - half_tile, 0.0f, p.z - half_tile},
                        {p.x + half_tile, kRooftopY, p.z + half_tile}
                    });
                }
            } else if (street.has_gas_lamp) {
                const glm::vec3 p = grid_to_world(c, Malazan::ElevationLevel::Street);
                gas_lamps_.push_back(RpgGasLamp{p + glm::vec3(0.0f, 1.78f, 0.0f), true, 5.4f, 70.0f});
            }
        }
    }

    // Also pull BlueFireNodeComponent entities from malazan-engine ECS
    const auto sec_id = world_.active_sector_id();
    for (auto [e, bf] : reg_.view<Malazan::BlueFireNodeComponent>()) {
        (void)e;
        if (bf.sector == sec_id) {
            const glm::vec3 p = grid_to_world(bf.coord, bf.elevation);
            gas_lamps_.push_back(RpgGasLamp{p + glm::vec3(0.0f, 1.78f, 0.0f), true, 5.8f, 78.0f});
        }
    }

    // Guarantee 4 destructible Darujhistan courtyard blue-fire gas lamps around the combat plaza
    const glm::vec3 courtyard_lamps[4] = {
        {-5.2f, kStreetY + 1.78f,  3.2f},
        { 5.2f, kStreetY + 1.78f,  3.2f},
        {-5.2f, kStreetY + 1.78f, -4.6f},
        { 5.2f, kStreetY + 1.78f, -4.6f}
    };
    for (const auto& lp : courtyard_lamps) {
        bool dup = false;
        for (const auto& existing : gas_lamps_) {
            if (glm::length(existing.position - lp) < 1.2f) { dup = true; break; }
        }
        if (!dup) {
            gas_lamps_.push_back(RpgGasLamp{lp, true, 5.6f, 74.0f});
        }
    }

    // Phase 7B: Three Connected Darujhistan Zones & Slope Ramps
    // Zone 1: Blue-Fire Alley (South corridor z in [13.5, 25.0], high-density gas lamps for knockback combos)
    buildings_.push_back(AABB3{{-10.5f, 0.0f, kAlleyStartZ}, {-5.4f, 4.6f, 25.5f}});
    buildings_.push_back(AABB3{{  5.4f, 0.0f, kAlleyStartZ}, {10.5f, 4.6f, 25.5f}});
    buildings_.push_back(AABB3{{-10.5f, 0.0f, 25.0f},        {10.5f, 5.0f, 26.2f}}); // South end wall
    const glm::vec3 alley_lamps[6] = {
        {-4.4f, kStreetY + 1.78f, 15.8f},
        { 4.4f, kStreetY + 1.78f, 15.8f},
        {-4.4f, kStreetY + 1.78f, 19.2f},
        { 4.4f, kStreetY + 1.78f, 19.2f},
        {-4.4f, kStreetY + 1.78f, 22.6f},
        { 4.4f, kStreetY + 1.78f, 22.6f}
    };
    for (const auto& lp : alley_lamps) {
        gas_lamps_.push_back(RpgGasLamp{lp, true, 5.8f, 76.0f});
    }

    // Zone 2: Phoenix Inn Courtyard side ramps leading toward rooftop elevation
    ramps_.push_back(RampVolume{{-11.2f, -3.2f}, {-7.4f, -0.8f}, kRooftopY, kStreetY, false}); // West ramp (rises -X)
    ramps_.push_back(RampVolume{{  7.4f, -3.2f}, {11.2f, -0.8f}, kStreetY, kRooftopY, false}); // East ramp (rises +X)

    // Zone 3: Bell-Tower Citadel (North elevated terrace at kCitadelY = 1.65f, connected by wide stone ramp)
    ramps_.push_back(RampVolume{{-3.4f, kCitadelFloorStartZ}, {3.4f, kCitadelRampStartZ}, kCitadelY, kStreetY, true});
    zone_floors_.push_back(AABB3{{-10.8f, 0.0f, -26.2f}, {10.8f, kCitadelY, kCitadelFloorStartZ}});
    // Flanking gothic parapet walls & back bell-tower plinth
    buildings_.push_back(AABB3{{-11.2f, kCitadelY, -26.5f}, {-10.0f, kCitadelY + 1.35f, kCitadelFloorStartZ}});
    buildings_.push_back(AABB3{{ 10.0f, kCitadelY, -26.5f}, { 11.2f, kCitadelY + 1.35f, kCitadelFloorStartZ}});
    buildings_.push_back(AABB3{{-10.8f, kCitadelY, -26.8f}, { 10.8f, kCitadelY + 3.20f, -25.8f}});
    // Citadel flanking pillars
    pillars_.push_back(CylinderCollider{{-5.8f, -22.2f}, 0.65f, kCitadelY + 5.8f});
    pillars_.push_back(CylinderCollider{{ 5.8f, -22.2f}, 0.65f, kCitadelY + 5.8f});
    // 4 elevated destructible blue-fire braziers on Bell-Tower Citadel terrace
    const glm::vec3 citadel_lamps[4] = {
        {-6.8f, kCitadelY + 1.78f, -19.8f},
        { 6.8f, kCitadelY + 1.78f, -19.8f},
        {-4.2f, kCitadelY + 1.78f, -24.2f},
        { 4.2f, kCitadelY + 1.78f, -24.2f}
    };
    for (const auto& lp : citadel_lamps) {
        gas_lamps_.push_back(RpgGasLamp{lp, true, 6.0f, 80.0f});
    }

    // Pull real malazan-engine actors (stats, names, factions, spawn positions)
    const auto active_sec = world_.active_sector_id();
    uint32_t slot = 0;
    for (auto [e, pos, act] : reg_.view<Malazan::PositionComponent, Malazan::ActorComponent>()) {
        if (pos.sector != active_sec || e == boot_.kalam || slot >= kMaxActorSlots) {
            continue;
        }
        RpgActor a{};
        a.entity = e;
        a.name = act.name;
        a.faction = act.faction;
        a.hostile = is_hostile_faction(act.faction);
        a.body_joint = kJointBase + slot;
        a.hp_joint = kHpBarJointBase + slot;
        a.position = grid_to_world(pos.coord, pos.elevation);
        a.home_pos = a.position;
        a.max_hp = std::max(40.0f, static_cast<float>(act.max_hp));
        a.hp = a.max_hp;
        a.alive = act.is_alive && act.hp > 0;
        if (a.hostile) {
            a.move_speed = 4.2f;
            a.attack_damage = 16.0f;
            a.aggro_range = 18.0f;
        }
        actors_.push_back(a);
        ++slot;
    }

    // Configure ECS-loaded actors: Wave 1 hostiles + active combat allies (Quick Ben ranged mage / melee guard)
    int ally_count = 0;
    for (auto& a : actors_) {
        if (a.hostile) {
            a.wave_index = 1;
            a.max_hp = 75.0f;
            a.hp = a.max_hp;
            a.attack_damage = 13.0f;
            // Ensure hostile starts inside the open courtyard arena
            if (glm::length(glm::vec2(a.position.x, a.position.z)) > 8.5f) {
                a.position = {-3.2f, kStreetY, -1.8f};
                a.home_pos = a.position;
            }
        } else {
            ++ally_count;
            const bool mage = (ally_count == 1) || (a.name.find("Ben") != std::string::npos) || (a.name.find("本") != std::string::npos);
            a.is_ranged = mage;
            a.max_hp = mage ? 48.0f : 62.0f;
            a.hp = a.max_hp;
            a.move_speed = mage ? 4.1f : 4.7f;
            a.aggro_range = 24.0f;
            a.attack_range = mage ? 10.5f : 2.15f;
            a.attack_damage = mage ? 6.0f : 5.5f;
            a.position = mage ? glm::vec3(-3.8f, kStreetY, 5.8f) : glm::vec3(3.2f + 1.2f * static_cast<float>(ally_count % 2), kStreetY, 5.6f - 0.8f * static_cast<float>(ally_count % 2));
            a.home_pos = a.position;
            a.alive = true;
        }
    }
    // Guarantee at least 2 active allies (1 ranged Warren mage + 1 melee Bridgeburner vanguard)
    if (ally_count < 1 && slot < kMaxActorSlots) {
        RpgActor qb{};
        qb.name = "Quick Ben";
        qb.faction = Malazan::Faction::Bridgeburners;
        qb.hostile = false;
        qb.is_ranged = true;
        qb.body_joint = kJointBase + slot;
        qb.hp_joint = kHpBarJointBase + slot;
        qb.position = {-3.6f, kStreetY, 5.8f};
        qb.home_pos = qb.position;
        qb.max_hp = 48.0f;
        qb.hp = qb.max_hp;
        qb.move_speed = 4.1f;
        qb.aggro_range = 24.0f;
        qb.attack_range = 10.5f;
        qb.attack_damage = 6.0f;
        qb.alive = true;
        actors_.push_back(qb);
        ++slot;
        ++ally_count;
    }
    if (ally_count < 2 && slot < kMaxActorSlots) {
        RpgActor vg{};
        vg.name = "Bridgeburner Vanguard";
        vg.faction = Malazan::Faction::Bridgeburners;
        vg.hostile = false;
        vg.is_ranged = false;
        vg.body_joint = kJointBase + slot;
        vg.hp_joint = kHpBarJointBase + slot;
        vg.position = {3.6f, kStreetY, 5.6f};
        vg.home_pos = vg.position;
        vg.max_hp = 62.0f;
        vg.hp = vg.max_hp;
        vg.move_speed = 4.7f;
        vg.aggro_range = 24.0f;
        vg.attack_range = 2.15f;
        vg.attack_damage = 5.5f;
        vg.alive = true;
        actors_.push_back(vg);
        ++slot;
    }

    // Structured 3-wave encounter roster: Wave 1 (2), Wave 2 (3), Wave 3 Boss (Commander + Guard)
    struct WaveDef {
        const char* name;
        glm::vec3 pos;
        float hp;
        float speed;
        float dmg;
        int wave;
        bool boss;
    };
    const WaveDef wave_defs[] = {
        // Wave 1 (paired with malazan-engine Claw Assassin)
        {"Claw Blade",      { 3.6f, kStreetY,  0.8f},  75.0f, 4.1f, 13.0f, 1, false},
        // Wave 2: Courtyard ambush
        {"Claw Stalker",    {-4.2f, kStreetY, -1.2f},  90.0f, 4.5f, 15.0f, 2, false},
        {"Claw Sapper",     { 4.4f, kStreetY, -2.5f},  85.0f, 4.4f, 15.0f, 2, false},
        {"Claw Duelist",    { 0.2f, kStreetY, -6.2f}, 100.0f, 4.7f, 17.0f, 2, false},
        // Wave 3: Boss finale
        {"Claw Commander",  { 0.0f, kStreetY, -5.0f}, 220.0f, 4.2f, 24.0f, 3, true},
        {"Claw Vanguard",   {-3.4f, kStreetY, -3.2f},  95.0f, 4.5f, 16.0f, 3, false},
    };
    for (const auto& wd : wave_defs) {
        if (slot >= kMaxActorSlots) break;
        RpgActor a{};
        a.name = wd.name;
        a.faction = Malazan::Faction::ImperialClaw;
        a.hostile = true;
        a.is_boss = wd.boss;
        a.wave_index = wd.wave;
        a.body_joint = kJointBase + slot;
        a.hp_joint = kHpBarJointBase + slot;
        a.position = wd.pos;
        a.home_pos = wd.pos;
        a.max_hp = wd.hp;
        a.hp = wd.hp;
        a.move_speed = wd.speed;
        a.attack_damage = wd.dmg;
        a.aggro_range = 28.0f;
        a.attack_range = wd.boss ? 2.65f : 2.05f;
        if (wd.boss) {
            a.archetype = EnemyArchetype::BossCommander;
            a.max_posture = 140.0f;
        } else if (std::string(wd.name).find("Sapper") != std::string::npos) {
            a.archetype = EnemyArchetype::Sapper;
            a.is_ranged = true;
            a.attack_range = 10.5f;
            a.max_posture = 75.0f;
        } else if (std::string(wd.name).find("Duelist") != std::string::npos ||
                   std::string(wd.name).find("Vanguard") != std::string::npos) {
            a.archetype = EnemyArchetype::Duelist;
            a.max_posture = 105.0f;
        } else {
            a.archetype = EnemyArchetype::Assassin;
            a.max_posture = 85.0f;
        }
        a.strafe_dir = ((slot % 2) == 0) ? 1.0f : -1.0f;
        a.alive = false; // Activated cleanly wave-by-wave
        actors_.push_back(a);
        ++slot;
    }

    // Spawn player (Kalam) facing the courtyard skirmish on street level
    player_ = PlayerState{};
    player_.feet_pos = {0.0f, kStreetY, 8.4f};
    player_.yaw = -1.5707963f; // Looking -Z straight into the courtyard
    player_.pitch = -0.05f;
    if (boot_.kalam != Malazan::NULL_ENTITY && reg_.has<Malazan::ActorComponent>(boot_.kalam)) {
        const auto& kalam = reg_.get<Malazan::ActorComponent>(boot_.kalam);
        player_.max_hp = std::max(140.0f, static_cast<float>(kalam.max_hp));
        player_.hp = player_.max_hp;
    }

    // Enter Briefing state: hostiles hidden until start_battle()
    battle_phase_ = BattlePhase::Briefing;
    current_wave_ = 0;
    next_wave_ = 1;
    transition_timer_ = 0.0f;
    report_printed_ = false;
    stats_ = BattleStats{};
    for (auto& a : actors_) {
        if (a.hostile) a.alive = false;
    }
    last_event_msg_ = "Press [Enter] or LMB to Start";
}

void FirstPersonCombat::activate_wave(int wave_num) {
    current_wave_ = wave_num;
    for (auto& a : actors_) {
        if (!a.hostile) continue;
        if (a.wave_index == wave_num) {
            a.position = a.home_pos;
            a.velocity = {0.0f, 0.0f, 0.0f};
            a.hp = a.max_hp;
            a.alive = true;
            a.ai_state = EnemyAIState::Chase;
            a.posture = 0.0f;
            a.posture_decay_delay = 0.0f;
            a.blocking = false;
            a.block_timer = 0.0f;
            a.attack_unblockable = false;
            a.has_attack_token = false;
            a.attack_counter = 0;
            a.boss_phase = 1;
            a.boss_nova_cooldown = 3.5f;
            a.boss_flurry_remaining = 0;
            a.boss_nova_attack = false;
            a.state_timer = 0.0f;
            a.hit_flash_timer = 0.0f;
            a.did_attack_hit = false;
            pending_vfx_.push_back({
                a.position + glm::vec3(0.0f, 1.0f, 0.0f),
                wave_num == 3 ? WarrenSpellPreset::TelasFirestorm : WarrenSpellPreset::MeanasShadow,
                a.is_boss ? 1.45f : 0.75f
            });
        }
    }

    if (wave_num == 1) {
        battle_phase_ = BattlePhase::Wave1_Skirmish;
        last_event_msg_ = "Wave 1/3: Claw Scouts Engaged!";
    } else if (wave_num == 2) {
        battle_phase_ = BattlePhase::Wave2_Ambush;
        last_event_msg_ = "Wave 2/3: Courtyard Ambush!";
    } else {
        battle_phase_ = BattlePhase::Wave3_Boss;
        last_event_msg_ = "Wave 3/3: BOSS - Claw Commander!";
    }
    std::cout << "[RPG] === " << last_event_msg_ << " ===\n";
}

void FirstPersonCombat::start_battle() {
    if (battle_phase_ == BattlePhase::Briefing) {
        stats_ = BattleStats{};
        report_printed_ = false;
        activate_wave(1);
    } else if (battle_phase_ == BattlePhase::Victory || battle_phase_ == BattlePhase::Defeat) {
        reset_encounter(true);
    }
}

void FirstPersonCombat::finalize_battle(bool victory) {
    battle_phase_ = victory ? BattlePhase::Victory : BattlePhase::Defeat;
    if (victory) {
        int score = 100;
        if (stats_.damage_taken > 40.0f) score -= 15;
        if (stats_.damage_taken > 95.0f) score -= 20;
        if (stats_.elapsed_seconds > 45.0f) score -= 10;
        if (stats_.elapsed_seconds > 90.0f) score -= 15;
        score += stats_.parries * 8 + stats_.gas_chains * 10;
        if (score >= 95) stats_.grade = 'S';
        else if (score >= 80) stats_.grade = 'A';
        else if (score >= 60) stats_.grade = 'B';
        else stats_.grade = 'C';
        last_event_msg_ = std::string("VICTORY! Grade ") + stats_.grade + " | [R] Replay";
        pending_vfx_.push_back({player_.feet_pos + glm::vec3(0.0f, 1.5f, -3.5f), WarrenSpellPreset::BlueFireGas, 1.6f});
        emit_sfx(CombatSfxId::WaveClear, 1.15f);
    } else {
        stats_.grade = 'F';
        last_event_msg_ = "DEFEATED | Press [R] or [Enter] to Retry";
    }
    if (!report_printed_) {
        report_printed_ = true;
        std::cout << "\n" << battle_summary_report() << "\n";
    }
}

void FirstPersonCombat::advance_battle_phase(float dt) {
    if (battle_phase_ == BattlePhase::Briefing ||
        battle_phase_ == BattlePhase::Victory ||
        battle_phase_ == BattlePhase::Defeat) {
        return;
    }

    stats_.elapsed_seconds += dt;

    if (!player_.alive) {
        finalize_battle(false);
        return;
    }

    if (battle_phase_ == BattlePhase::WaveTransition) {
        transition_timer_ -= dt;
        if (transition_timer_ <= 0.0f) {
            activate_wave(next_wave_);
        }
        return;
    }

    // Active combat wave: check if all enemies cleared
    if (alive_hostile_count() == 0) {
        if (battle_phase_ == BattlePhase::Wave1_Skirmish) {
            next_wave_ = 2;
            transition_timer_ = 1.6f;
            battle_phase_ = BattlePhase::WaveTransition;
            player_.hp = std::min(player_.max_hp, player_.hp + 35.0f);
            player_.stamina = player_.max_stamina;
            player_.mana = player_.max_mana;
            for (auto& ally : actors_) {
                if (!ally.hostile) {
                    ally.alive = true;
                    ally.hp = ally.max_hp;
                    ally.ai_state = EnemyAIState::Idle;
                    ally.state_timer = 0.0f;
                }
            }
            pending_vfx_.push_back({player_.feet_pos + glm::vec3(0.0f, 1.2f, -2.0f), WarrenSpellPreset::BlueFireGas, 0.9f});
            emit_sfx(CombatSfxId::WaveClear, 0.9f);
            last_event_msg_ = "Wave 1 Cleared! +35 HP — Wave 2 incoming...";
            std::cout << "[RPG] " << last_event_msg_ << "\n";
        } else if (battle_phase_ == BattlePhase::Wave2_Ambush) {
            next_wave_ = 3;
            transition_timer_ = 1.6f;
            battle_phase_ = BattlePhase::WaveTransition;
            player_.hp = std::min(player_.max_hp, player_.hp + 35.0f);
            player_.stamina = player_.max_stamina;
            player_.mana = player_.max_mana;
            for (auto& ally : actors_) {
                if (!ally.hostile) {
                    ally.alive = true;
                    ally.hp = ally.max_hp;
                    ally.ai_state = EnemyAIState::Idle;
                    ally.state_timer = 0.0f;
                }
            }
            pending_vfx_.push_back({player_.feet_pos + glm::vec3(0.0f, 1.2f, -2.0f), WarrenSpellPreset::MeanasShadow, 1.1f});
            emit_sfx(CombatSfxId::WaveClear, 0.95f);
            last_event_msg_ = "Wave 2 Cleared! +35 HP — BOSS incoming...";
            std::cout << "[RPG] " << last_event_msg_ << "\n";
        } else if (battle_phase_ == BattlePhase::Wave3_Boss) {
            finalize_battle(true);
        }
    }
}

void FirstPersonCombat::reset_encounter(bool auto_start) {
    player_.feet_pos = {0.0f, kStreetY, 8.4f};
    player_.velocity = {0.0f, 0.0f, 0.0f};
    player_.yaw = -1.5707963f;
    player_.pitch = -0.05f;
    player_.hp = player_.max_hp;
    player_.stamina = player_.max_stamina;
    player_.mana = player_.max_mana;
    player_.alive = true;
    player_.kills = 0;
    player_.melee_phase = MeleePhase::Ready;
    player_.attack_kind = MeleeAttackKind::Light1;
    player_.combo_step = 0;
    player_.heavy_charge = 0.0f;
    player_.charging_heavy = false;
    player_.buffered_input = BufferedInput::None;
    player_.buffer_timer = 0.0f;
    player_.hit_dir_alpha = 0.0f;
    player_.blocking = false;
    locked_actor_idx_ = -1;
    last_hit_actor_idx_ = -1;
    last_hit_focus_timer_ = 0.0f;
    player_.damage_flash = 0.0f;
    player_.parry_flash = 0.0f;
    player_.cast_flash = 0.0f;
    player_.warren_stress = 0.0f;
    player_.stress_decay_delay = 0.0f;
    player_.warren_overheated = false;
    player_.blade_infusion_timer = 0.0f;
    player_.shadow_blink_cooldown = 0.0f;
    player_.blink_backstab_window = 0.0f;
    pending_sfx_.clear();
    player_.block_alpha = 0.0f;
    player_.hitstop_timer = 0.0f;
    player_.camera_shake = 0.0f;

    for (auto& a : actors_) {
        a.position = a.home_pos;
        a.velocity = {0.0f, 0.0f, 0.0f};
        a.hp = a.max_hp;
        a.alive = !a.hostile;
        a.ai_state = EnemyAIState::Idle;
        a.posture = 0.0f;
        a.posture_decay_delay = 0.0f;
        a.blocking = false;
        a.block_timer = 0.0f;
        a.attack_unblockable = false;
        a.has_attack_token = false;
        a.attack_counter = 0;
        a.boss_phase = 1;
        a.boss_nova_cooldown = 3.5f;
        a.boss_flurry_remaining = 0;
        a.boss_nova_attack = false;
        a.state_timer = 0.0f;
        a.hit_flash_timer = 0.0f;
        a.attack_cooldown = a.is_ranged ? 1.2f : 0.4f;
        a.attack_anim = 0.0f;
        a.aggro_player_bias = 0.0f;
        a.target_actor_idx = -1;
        a.did_attack_hit = false;
    }
    for (auto& g : gas_lamps_) {
        g.intact = true;
    }
    for (auto& p : projectiles_) {
        p.active = false;
    }
    for (auto& l : loot_drops_) {
        l.active = false;
    }
    init_quests_and_relics();
    stats_ = BattleStats{};
    report_printed_ = false;
    current_wave_ = 0;
    next_wave_ = 1;
    transition_timer_ = 0.0f;

    if (auto_start) {
        activate_wave(1);
    } else {
        battle_phase_ = BattlePhase::Briefing;
        last_event_msg_ = "Press [Enter] or LMB to Start";
        std::cout << "[RPG] Encounter reset — ready in Briefing phase.\n";
    }
}

RpgModelAssets FirstPersonCombat::discover_model_assets(const char* argv0) {
    namespace fs = std::filesystem;
    std::vector<fs::path> dirs = {
        fs::path("assets/models"),
        fs::path("malazan-3d/assets/models")
    };
    if (argv0 && argv0[0] != '\0') {
        const fs::path exe_dir = fs::weakly_canonical(fs::path(argv0)).parent_path();
        dirs.push_back(exe_dir / "assets/models");
        dirs.push_back(exe_dir.parent_path() / "assets/models");
    }

    auto find_named = [&](const char* stem) -> fs::path {
        const char* exts[4] = {".glb", ".gltf", ".GLB", ".GLTF"};
        for (const auto& d : dirs) {
            if (!fs::exists(d) || !fs::is_directory(d)) continue;
            for (const char* ext : exts) {
                const fs::path cand = d / (std::string(stem) + ext);
                if (fs::exists(cand) && fs::is_regular_file(cand)) {
                    return cand;
                }
            }
        }
        return {};
    };

    RpgModelAssets out{};
    out.enemy_claw = find_named("enemy_claw");
    out.boss_commander = find_named("boss_commander");
    out.ally_mage = find_named("ally_mage");
    out.ally_vanguard = find_named("ally_vanguard");
    out.weapon_blade = find_named("weapon_blade");
    return out;
}

void FirstPersonCombat::append_scene_geometry(
    CourtyardScene& scene,
    const RpgModelAssets& assets,
    TextureImageData* out_primary_tex,
    bool allow_skeletal_pool,
    TextureImageData* out_primary_normal,
    TextureImageData* out_primary_mr,
    std::array<GltfPbrTextureSlot, kMaxGltfTexSlots>* out_tex_slots
) {
    loaded_enemy_glb_ = false;
    loaded_boss_glb_ = false;
    loaded_ally_glb_ = false;
    loaded_weapon_glb_ = false;
    actor_skeletons_.clear();
    for (auto& a : actors_) {
        a.skel_index = -1;
        a.skel_bone_offset = 0;
        a.skel_bone_count = 0;
    }

    struct LoadedSlotAsset {
        GltfLoadResult skinned;
        MeshData rigid_fallback;
        int skel_template_idx = -1;
        bool valid = false;
    };

    auto load_slot_asset = [&](const std::filesystem::path& path, float target_h, bool& loaded_flag, bool register_skel, uint32_t tex_slot_idx) -> LoadedSlotAsset {
        LoadedSlotAsset out{};
        if (path.empty() || !std::filesystem::exists(path)) return out;
        auto res = GltfLoader::load_file(path);
        if (!res.ok || res.mesh.vertices.empty()) {
            std::cerr << "[RPG] Failed to load glTF '" << path << "': " << res.error << "\n";
            return out;
        }
        GltfLoader::normalize_and_ground(res, target_h, glm::vec3(0.0f));
        if (register_skel && (!res.skeleton.has_skin() || res.skeleton.joint_count() < 20)) {
            GltfLoader::auto_rig_humanoid_22(res);
        }
        const float slot_tag = 4.0f + static_cast<float>(std::min(tex_slot_idx, kMaxGltfTexSlots - 1));
        for (auto& v : res.mesh.vertices) {
            if (v.material_params.w >= 3.5f) {
                v.material_params.w = slot_tag;
            }
        }
        if (out_tex_slots && tex_slot_idx < kMaxGltfTexSlots) {
            if (res.has_base_color_texture)         (*out_tex_slots)[tex_slot_idx].albedo = res.base_color_texture;
            if (res.has_normal_texture)             (*out_tex_slots)[tex_slot_idx].normal = res.normal_texture;
            if (res.has_metallic_roughness_texture) (*out_tex_slots)[tex_slot_idx].mr     = res.metallic_roughness_texture;
        }
        if (out_primary_tex && res.has_base_color_texture && out_primary_tex->rgba.empty()) {
            *out_primary_tex = res.base_color_texture;
        }
        if (out_primary_normal && res.has_normal_texture && out_primary_normal->rgba.empty()) {
            *out_primary_normal = res.normal_texture;
        }
        if (out_primary_mr && res.has_metallic_roughness_texture && out_primary_mr->rgba.empty()) {
            *out_primary_mr = res.metallic_roughness_texture;
        }

        // Prepare baked rest-pose rigid copy for extra clones or non-skinned slots
        GltfLoadResult rigid_copy = res;
        if (rigid_copy.skeleton.has_skin()) {
            GltfLoader::bake_rest_pose(rigid_copy);
        }
        out.rigid_fallback = std::move(rigid_copy.mesh);

        if (register_skel && res.skeleton.has_skin() && res.skeleton.joint_count() <= kSkelBonePoolSize) {
            SkinnedSlotTemplate tmpl;
            tmpl.skeleton = res.skeleton;
            tmpl.idle_clip = tmpl.skeleton.find_clip_index({"idle", "stand", "breath", "guard"});
            tmpl.move_clip = tmpl.skeleton.find_clip_index({"run", "walk", "move", "sprint", "stride"});
            tmpl.attack_clip = tmpl.skeleton.find_clip_index({"attack", "slash", "swing", "strike", "cast"});
            out.skel_template_idx = static_cast<int>(actor_skeletons_.size());
            actor_skeletons_.push_back(std::move(tmpl));
        }

        out.skinned = std::move(res);
        out.valid = true;
        loaded_flag = true;
        std::cout << "[RPG] Loaded realistic .glb slot: " << path.filename().string()
                  << " (" << out.skinned.mesh.vertices.size() << " verts, "
                  << (out.skinned.mesh.indices.size() / 3) << " tris"
                  << (out.skinned.skeleton.has_skin()
                      ? (", " + std::to_string(out.skinned.skeleton.joint_count()) + " bones" +
                         (out.skinned.skeleton.is_procedural_humanoid_22
                              ? ", 22-joint combat rig"
                              : (", " + std::to_string(out.skinned.skeleton.animations.size()) + " anim clips")))
                      : ", static")
                  << ")\n";
        return out;
    };

    bool loaded_vanguard_glb = false;
    const auto enemy_slot    = load_slot_asset(assets.enemy_claw,     1.85f, loaded_enemy_glb_,   allow_skeletal_pool, 0);
    const auto boss_slot     = load_slot_asset(assets.boss_commander, 2.25f, loaded_boss_glb_,    allow_skeletal_pool, 1);
    const auto ally_slot     = load_slot_asset(assets.ally_mage,      1.82f, loaded_ally_glb_,    allow_skeletal_pool, 2);
    const auto vanguard_slot = load_slot_asset(assets.ally_vanguard,  1.86f, loaded_vanguard_glb, allow_skeletal_pool, 3);
    if (loaded_vanguard_glb) loaded_ally_glb_ = true;
    const auto weapon_slot   = load_slot_asset(assets.weapon_blade,   0.62f, loaded_weapon_glb_,  false,               4);

    auto append_rigid_glb = [&](const MeshData& src, uint32_t joint_idx, const glm::vec4& tint) {
        const uint32_t base = static_cast<uint32_t>(scene.mesh.vertices.size());
        scene.mesh.vertices.reserve(scene.mesh.vertices.size() + src.vertices.size());
        for (Vertex v : src.vertices) {
            v.joints = {joint_idx, 0u, 0u, 0u};
            v.weights = {1.0f, 0.0f, 0.0f, 0.0f};
            if (v.material_params.w < 3.5f) {
                v.base_color *= tint;
            }
            scene.mesh.vertices.push_back(v);
        }
        scene.mesh.indices.reserve(scene.mesh.indices.size() + src.indices.size());
        for (uint32_t idx : src.indices) {
            scene.mesh.indices.push_back(base + idx);
        }
    };

    auto append_skinned_glb = [&](const MeshData& src, uint32_t bone_offset, uint32_t bone_count, const glm::vec4& tint) {
        const uint32_t base = static_cast<uint32_t>(scene.mesh.vertices.size());
        scene.mesh.vertices.reserve(scene.mesh.vertices.size() + src.vertices.size());
        const uint32_t max_local = (bone_count > 0) ? (bone_count - 1u) : 0u;
        for (Vertex v : src.vertices) {
            const float wsum = v.weights.x + v.weights.y + v.weights.z + v.weights.w;
            if (wsum > 1e-4f) {
                v.joints = {
                    bone_offset + std::min(v.joints.x, max_local),
                    bone_offset + std::min(v.joints.y, max_local),
                    bone_offset + std::min(v.joints.z, max_local),
                    bone_offset + std::min(v.joints.w, max_local)
                };
            } else {
                v.joints = {bone_offset, 0u, 0u, 0u};
                v.weights = {1.0f, 0.0f, 0.0f, 0.0f};
            }
            if (v.material_params.w < 3.5f) {
                v.base_color *= tint;
            }
            scene.mesh.vertices.push_back(v);
        }
        scene.mesh.indices.reserve(scene.mesh.indices.size() + src.indices.size());
        for (uint32_t idx : src.indices) {
            scene.mesh.indices.push_back(base + idx);
        }
    };

    // 1. Dark Souls grimdark Gothic ruins, oppressive eaves & iron gas braziers
    const glm::vec4 wall_col{0.085f, 0.090f, 0.105f, 1.0f};
    const glm::vec4 wall_mat{0.88f, 0.04f, 0.0f, 2.0f};
    const glm::vec4 roof_col{0.055f, 0.060f, 0.075f, 1.0f};
    const glm::vec4 roof_mat{0.78f, 0.06f, 0.0f, 1.0f};
    const glm::vec4 lamp_col{0.12f, 0.52f, 0.78f, 1.0f};
    const glm::vec4 lamp_mat{0.22f, 0.08f, 1.85f, 3.0f};

    for (const auto& b : buildings_) {
        const glm::vec3 center = 0.5f * (b.min + b.max);
        const glm::vec3 half_ext = 0.5f * (b.max - b.min);
        append_box(scene.mesh, center, half_ext, wall_col, wall_mat);
        // Heavy gothic cornice overhang + rooftop parapet merlons for oppressive skyline
        append_box(scene.mesh, {center.x, b.max.y - 0.06f, center.z}, {half_ext.x + 0.12f, 0.10f, half_ext.z + 0.12f}, roof_col, roof_mat);
        append_box(scene.mesh, {center.x - half_ext.x + 0.25f, b.max.y + 0.42f, center.z}, {0.22f, 0.42f, half_ext.z * 0.75f}, wall_col, wall_mat);
        append_box(scene.mesh, {center.x + half_ext.x - 0.25f, b.max.y + 0.42f, center.z}, {0.22f, 0.42f, half_ext.z * 0.75f}, wall_col, wall_mat);
    }

    // Phase 7B: Elevated zone terraces, sloped ramps & South alley gateway arch
    const glm::vec4 stone_top_col{0.10f, 0.11f, 0.13f, 1.0f};
    const glm::vec4 stone_top_mat{0.78f, 0.06f, 0.0f, 1.0f};
    const glm::vec4 stone_side_col{0.075f, 0.080f, 0.095f, 1.0f};
    const glm::vec4 stone_side_mat{0.88f, 0.04f, 0.0f, 2.0f};

    for (const auto& zf : zone_floors_) {
        const glm::vec3 center = 0.5f * (zf.min + zf.max);
        const glm::vec3 half_ext = 0.5f * (zf.max - zf.min);
        append_box(scene.mesh, center, half_ext, stone_side_col, stone_side_mat);
        append_box(scene.mesh, {center.x, zf.max.y - 0.05f, center.z}, {half_ext.x + 0.06f, 0.05f, half_ext.z + 0.06f}, stone_top_col, stone_top_mat);
    }
    for (const auto& r : ramps_) {
        append_ramp_prism(scene.mesh, r, 0.0f, stone_top_col, stone_top_mat, stone_side_col, stone_side_mat);
    }
    // South Blue-Fire Alley entrance archway lintel
    append_box(scene.mesh, {0.0f, 4.35f, kAlleyStartZ + 0.35f}, {5.4f, 0.42f, 0.45f}, wall_col, wall_mat);
    // North Bell-Tower Citadel flanking archway plinths
    append_box(scene.mesh, {-4.1f, 2.65f, kCitadelRampStartZ + 0.1f}, {0.72f, 2.65f, 0.72f}, wall_col, wall_mat);
    append_box(scene.mesh, { 4.1f, 2.65f, kCitadelRampStartZ + 0.1f}, {0.72f, 2.65f, 0.72f}, wall_col, wall_mat);
    // North Citadel towering bell-frame silhouette
    append_cylinder(scene.mesh, {-5.8f, kCitadelY, -22.2f}, 0.65f, 0.55f, 5.8f, 10, stone_side_col, stone_side_mat, 0, false);
    append_cylinder(scene.mesh, { 5.8f, kCitadelY, -22.2f}, 0.65f, 0.55f, 5.8f, 10, stone_side_col, stone_side_mat, 0, false);

    for (const auto& g : gas_lamps_) {
        const float base_y = std::max(kStreetY, g.position.y - 1.78f);
        const glm::vec3 base = {g.position.x, base_y, g.position.z};
        append_cylinder(scene.mesh, base, 0.095f, 0.052f, 1.65f, 10, {0.09f, 0.10f, 0.12f, 1.0f}, {0.40f, 0.80f, 0.0f, 0.0f}, 0, false);
        append_cylinder(scene.mesh, g.position - glm::vec3(0.0f, 0.18f, 0.0f), 0.12f, 0.15f, 0.30f, 8, lamp_col, lamp_mat, 0, false);
    }

    // 2. Enemy & Ally 3D actor meshes: prioritize live multi-bone glTF skinning in [0..63] pool
    // Order priority: Boss -> Wave 1 hostiles -> Allies -> Wave 2/3 hostiles
    std::vector<size_t> actor_order(actors_.size());
    for (size_t i = 0; i < actors_.size(); ++i) actor_order[i] = i;
    std::stable_sort(actor_order.begin(), actor_order.end(), [&](size_t ia, size_t ib) {
        auto prio = [&](const RpgActor& a) -> int {
            if (a.is_boss) return 0;
            if (a.hostile && a.wave_index == 1) return 1;
            if (!a.hostile) return 2;
            return 3;
        };
        return prio(actors_[ia]) < prio(actors_[ib]);
    });

    uint32_t bone_pool_cursor = kSkelBonePoolStart;

    for (size_t idx : actor_order) {
        auto& a = actors_[idx];
        const glm::vec4 body_col = faction_primary_color(a.faction);
        const glm::vec4 accent_col = faction_accent_color(a.faction);

        const LoadedSlotAsset* slot_asset = nullptr;
        if (a.is_boss && boss_slot.valid) slot_asset = &boss_slot;
        else if (a.hostile && enemy_slot.valid) slot_asset = &enemy_slot;
        else if (!a.hostile && !a.is_ranged && vanguard_slot.valid) slot_asset = &vanguard_slot;
        else if (!a.hostile && ally_slot.valid) slot_asset = &ally_slot;

        if (slot_asset && slot_asset->valid) {
            const bool can_skin = allow_skeletal_pool &&
                                  slot_asset->skel_template_idx >= 0 &&
                                  (bone_pool_cursor + actor_skeletons_[static_cast<size_t>(slot_asset->skel_template_idx)].skeleton.joint_count() <= kSkelBonePoolStart + kSkelBonePoolSize);
            if (can_skin) {
                const uint32_t jcount = actor_skeletons_[static_cast<size_t>(slot_asset->skel_template_idx)].skeleton.joint_count();
                a.skel_index = slot_asset->skel_template_idx;
                a.skel_bone_offset = bone_pool_cursor;
                a.skel_bone_count = jcount;
                bone_pool_cursor += jcount;
                append_skinned_glb(slot_asset->skinned.mesh, a.skel_bone_offset, a.skel_bone_count, glm::vec4(1.0f));
            } else {
                append_rigid_glb(slot_asset->rigid_fallback, a.body_joint, glm::vec4(1.0f));
            }
        } else {
            // Weathered dark-fantasy cloaked warrior/assassin fallback built & auto-rigged to 22 articulated joints
            GltfLoadResult proc_actor{};
            proc_actor.ok = true;
            const glm::vec4 dark_leather{0.06f, 0.06f, 0.08f, 1.0f};
            const glm::vec4 dark_iron{0.14f, 0.16f, 0.19f, 1.0f};
            const glm::vec4 forged_steel{0.28f, 0.31f, 0.36f, 1.0f};
            const glm::vec4 shadow_void{0.02f, 0.02f, 0.03f, 1.0f};
            const glm::vec4 armor_mat{0.44f, 0.72f, 0.00f, 0.0f};
            const glm::vec4 cloth_mat{0.88f, 0.04f, 0.00f, 0.0f};
            const glm::vec4 blade_mat{0.24f, 0.90f, 0.00f, 0.0f};
            const glm::vec4 ember_eye_mat{0.20f, 0.05f, 1.15f, 0.0f};

            // Articulated left/right boots, shins, thighs (clearly separated laterally for 22-joint skinning)
            append_cylinder(proc_actor.mesh, { 0.14f, 0.00f, 0.00f}, 0.075f, 0.060f, 0.44f, 10, dark_leather, cloth_mat, 0u, false);
            append_cylinder(proc_actor.mesh, { 0.14f, 0.42f, 0.00f}, 0.072f, 0.088f, 0.44f, 10, dark_iron,    armor_mat, 0u, false);
            append_cylinder(proc_actor.mesh, {-0.14f, 0.00f, 0.00f}, 0.075f, 0.060f, 0.44f, 10, dark_leather, cloth_mat, 0u, false);
            append_cylinder(proc_actor.mesh, {-0.14f, 0.42f, 0.00f}, 0.072f, 0.088f, 0.44f, 10, dark_iron,    armor_mat, 0u, false);
            // Pelvis, belt & tapered dark-iron cuirass / chestplate
            append_cylinder(proc_actor.mesh, {0.0f, 0.80f, 0.0f}, 0.21f, 0.20f, 0.14f, 12, dark_iron, armor_mat, 0u, false);
            append_cylinder(proc_actor.mesh, {0.0f, 0.92f, 0.0f}, 0.18f, 0.24f, 0.46f, 14, body_col * 0.82f, armor_mat, 0u, false);
            // Layered steel shoulder pauldrons + gorget collar
            append_cylinder(proc_actor.mesh, { 0.29f, 1.24f, 0.00f}, 0.105f, 0.085f, 0.15f, 10, dark_iron, armor_mat, 0u, false);
            append_cylinder(proc_actor.mesh, {-0.29f, 1.24f, 0.00f}, 0.105f, 0.085f, 0.15f, 10, dark_iron, armor_mat, 0u, false);
            append_cylinder(proc_actor.mesh, { 0.00f, 1.35f, 0.00f}, 0.14f, 0.11f, 0.10f, 12, dark_iron, armor_mat, 0u, false);
            // Left & right upper arms + forearms + gauntlets (distinct lateral offsets for clean arm articulation)
            append_cylinder(proc_actor.mesh, { 0.34f, 1.00f, 0.02f}, 0.056f, 0.068f, 0.30f, 8, dark_iron,    armor_mat, 0u, false);
            append_cylinder(proc_actor.mesh, { 0.37f, 0.74f, 0.06f}, 0.048f, 0.056f, 0.28f, 8, dark_leather, cloth_mat, 0u, false);
            append_cylinder(proc_actor.mesh, {-0.34f, 1.00f, 0.02f}, 0.056f, 0.068f, 0.30f, 8, dark_iron,    armor_mat, 0u, false);
            append_cylinder(proc_actor.mesh, {-0.37f, 0.74f, 0.06f}, 0.048f, 0.056f, 0.28f, 8, dark_leather, cloth_mat, 0u, false);
            // Pointed medieval hood + shadowed face void + glowing ember eye slits
            append_cylinder(proc_actor.mesh, {0.0f, 1.42f, -0.02f}, 0.150f, 0.072f, 0.36f, 12, body_col * 0.55f, cloth_mat, 0u, false);
            append_cylinder(proc_actor.mesh, {0.0f, 1.46f,  0.03f}, 0.092f, 0.082f, 0.22f, 10, shadow_void, cloth_mat, 0u, false);
            append_box(proc_actor.mesh, {-0.042f, 1.58f, 0.118f}, {0.018f, 0.007f, 0.008f}, accent_col, ember_eye_mat, 0u, false);
            append_box(proc_actor.mesh, { 0.042f, 1.58f, 0.118f}, {0.018f, 0.007f, 0.008f}, accent_col, ember_eye_mat, 0u, false);
            // Weapon held in right hand (-X side, extending forward +Z so WeaponTipR drives the blade swing)
            if (a.is_ranged) {
                append_cylinder(proc_actor.mesh, {-0.38f, 0.18f, 0.20f}, 0.024f, 0.020f, 1.65f, 8, {0.14f, 0.10f, 0.07f, 1.0f}, cloth_mat, 0u, false);
                append_cylinder(proc_actor.mesh, {-0.38f, 1.80f, 0.20f}, 0.068f, 0.015f, 0.18f, 8, accent_col, ember_eye_mat, 0u, false);
            } else {
                append_box(proc_actor.mesh, {-0.38f, 0.78f, 0.42f}, {0.012f, 0.026f, 0.46f}, forged_steel, blade_mat, 0u, false);
                append_box(proc_actor.mesh, {-0.38f, 0.78f, 0.08f}, {0.075f, 0.014f, 0.014f}, dark_iron, armor_mat, 0u, false);
            }

            if (allow_skeletal_pool &&
                (bone_pool_cursor + kHumanoid22JointCount <= kSkelBonePoolStart + kSkelBonePoolSize) &&
                GltfLoader::auto_rig_humanoid_22(proc_actor)) {
                SkinnedSlotTemplate tmpl;
                tmpl.skeleton = proc_actor.skeleton;
                a.skel_index = static_cast<int>(actor_skeletons_.size());
                actor_skeletons_.push_back(std::move(tmpl));
                a.skel_bone_offset = bone_pool_cursor;
                a.skel_bone_count = kHumanoid22JointCount;
                bone_pool_cursor += kHumanoid22JointCount;
                append_skinned_glb(proc_actor.mesh, a.skel_bone_offset, a.skel_bone_count, glm::vec4(1.0f));
            } else {
                append_rigid_glb(proc_actor.mesh, a.body_joint, glm::vec4(1.0f));
            }
        }

        // Diegetic 3D HP bar above head (restrained emissive so it stays legible without blooming)
        const glm::vec4 hp_col = a.hostile
            ? glm::vec4(0.86f, 0.16f, 0.18f, 1.0f)
            : glm::vec4(0.18f, 0.72f, 0.48f, 1.0f);
        append_box(scene.mesh, {0.0f, 0.0f, 0.0f}, {0.40f, 0.036f, 0.036f}, hp_col, {0.25f, 0.0f, 0.95f, 0.0f}, a.hp_joint, true);
    }

    // 3. First-Person Right-Hand Weapon Viewmodel (slot 112): external weapon_blade.glb or dark forged Darujhistan blade
    if (weapon_slot.valid) {
        append_rigid_glb(weapon_slot.rigid_fallback, kWeaponViewmodelJoint, glm::vec4(1.0f));
    } else {
        const uint32_t j = kWeaponViewmodelJoint;
        const glm::vec4 dark_leather{0.08f, 0.07f, 0.06f, 1.0f};
        const glm::vec4 dark_iron{0.16f, 0.18f, 0.21f, 1.0f};
        const glm::vec4 tarnished_bronze{0.42f, 0.31f, 0.15f, 1.0f};
        const glm::vec4 damascus_steel{0.34f, 0.38f, 0.44f, 1.0f};
        // Dark-leather gloved forearm & riveted iron vambrace (replaces pale cylinder)
        append_cylinder(scene.mesh, {0.0f, -0.07f, 0.14f}, 0.048f, 0.042f, 0.20f, 10, dark_leather, {0.78f, 0.08f, 0.0f, 0.0f}, j, true);
        append_cylinder(scene.mesh, {0.0f, -0.06f, 0.10f}, 0.052f, 0.047f, 0.12f, 10, dark_iron, {0.38f, 0.82f, 0.0f, 0.0f}, j, true);
        // Wrapped leather hilt, iron pommel & tarnished bronze crossguard
        append_box(scene.mesh, {0.0f, 0.015f, -0.08f}, {0.020f, 0.025f, 0.10f}, dark_leather, {0.82f, 0.05f, 0.0f, 0.0f}, j, true);
        append_box(scene.mesh, {0.0f, 0.015f,  0.03f}, {0.026f, 0.028f, 0.022f}, tarnished_bronze, {0.32f, 0.88f, 0.0f, 0.0f}, j, true);
        append_box(scene.mesh, {0.0f, 0.025f, -0.19f}, {0.105f, 0.016f, 0.018f}, tarnished_bronze, {0.30f, 0.88f, 0.0f, 0.0f}, j, true);
        // Forged Damascus steel blade + subtle rune fuller (restrained glow, no blinding cyan bar)
        append_box(scene.mesh, {0.0f, 0.035f, -0.55f}, {0.011f, 0.028f, 0.35f}, damascus_steel, {0.24f, 0.92f, 0.0f, 0.0f}, j, true);
        append_box(scene.mesh, {0.0f, 0.035f, -0.92f}, {0.007f, 0.016f, 0.045f}, damascus_steel, {0.22f, 0.94f, 0.0f, 0.0f}, j, true);
        append_box(scene.mesh, {0.0f, 0.052f, -0.50f}, {0.005f, 0.005f, 0.24f}, {0.14f, 0.62f, 0.82f, 1.0f}, {0.20f, 0.20f, 0.65f, 0.0f}, j, true);
    }

    // 4. First-Person Left-Hand Obsidian Warren Talisman (slot 113) — sleek dark-iron & obsidian focus (eliminates glowing white cube!)
    {
        const uint32_t j = kOffhandFocusJoint;
        const glm::vec4 obsidian{0.10f, 0.08f, 0.14f, 1.0f};
        const glm::vec4 bronze_ring{0.34f, 0.25f, 0.13f, 1.0f};
        // Slender vertical faceted obsidian shard (hidden when holding Blade; low-glare rune vein when casting)
        append_cylinder(scene.mesh, {0.0f, -0.055f, 0.0f}, 0.022f, 0.004f, 0.055f, 6, obsidian, {0.22f, 0.35f, 0.0f, 0.0f}, j, true);
        append_cylinder(scene.mesh, {0.0f,  0.000f, 0.0f}, 0.022f, 0.004f, 0.075f, 6, obsidian, {0.22f, 0.35f, 0.0f, 0.0f}, j, true);
        append_cylinder(scene.mesh, {0.0f, -0.008f, 0.0f}, 0.032f, 0.032f, 0.016f, 8, bronze_ring, {0.32f, 0.86f, 0.0f, 0.0f}, j, true);
        append_cylinder(scene.mesh, {0.0f,  0.010f, 0.0f}, 0.011f, 0.006f, 0.042f, 6, {0.42f, 0.22f, 0.72f, 1.0f}, {0.18f, 0.10f, 0.72f, 0.0f}, j, true);
    }

    // 5. Flying 3D Projectiles (slots 114..121)
    for (uint32_t i = 0; i < kMaxProjectiles; ++i) {
        const uint32_t j = kProjectileJointBase + i;
        append_cylinder(scene.mesh, {0.0f, -0.11f, 0.0f}, 0.11f, 0.02f, 0.11f, 8, {0.85f, 0.42f, 0.14f, 1.0f}, {0.18f, 0.10f, 2.10f, 3.0f}, j, true);
        append_cylinder(scene.mesh, {0.0f,  0.00f, 0.0f}, 0.11f, 0.02f, 0.11f, 8, {0.85f, 0.42f, 0.14f, 1.0f}, {0.18f, 0.10f, 2.10f, 3.0f}, j, true);
    }

    // 6. Impact shockwave ring (slot 122)
    append_ring(scene.mesh, 0.72f, 0.92f, 0.08f, 20, {0.16f, 0.68f, 0.86f, 1.0f}, {0.20f, 0.0f, 1.40f, 3.0f}, kImpactRingJoint);
    // Phase 7C: Hovering crystalline loot relic beacons (slots [251..255], zero extra passes)
    for (uint32_t i = 0; i < kMaxLootDrops; ++i) {
        const uint32_t j = kLootJointBase + i;
        append_box(scene.mesh, {0.0f, 0.0f, 0.0f}, {0.18f, 0.24f, 0.18f},
                   {0.25f, 0.85f, 1.00f, 1.0f}, {0.18f, 0.35f, 1.65f, 3.0f}, j, true);
        append_box(scene.mesh, {0.0f, 0.0f, 0.0f}, {0.26f, 0.04f, 0.26f},
                   {0.96f, 0.76f, 0.28f, 1.0f}, {0.22f, 0.92f, 0.85f, 3.0f}, j, true);
    }
}

glm::vec3 FirstPersonCombat::eye_position() const {
    const float bob = std::sin(player_.walk_bob_phase) * 0.045f;
    const float shake_x = std::sin(player_.walk_bob_phase * 7.3f + 1.2f) * player_.camera_shake * 0.09f;
    const float shake_y = std::cos(player_.walk_bob_phase * 9.1f + 0.4f) * player_.camera_shake * 0.09f;
    return player_.feet_pos + glm::vec3(shake_x, player_.eye_height + bob + shake_y, 0.0f);
}

glm::vec3 FirstPersonCombat::look_forward() const {
    const float cp = std::cos(player_.pitch);
    return glm::normalize(glm::vec3(
        std::cos(player_.yaw) * cp,
        std::sin(player_.pitch),
        std::sin(player_.yaw) * cp
    ));
}

void FirstPersonCombat::apply_to_camera(Camera& camera) const {
    const glm::vec3 eye = eye_position();
    camera.look_at(eye, eye + look_forward());
}

void FirstPersonCombat::rotate_look(float delta_yaw_rad, float delta_pitch_rad) {
    player_.yaw += delta_yaw_rad;
    player_.pitch = std::clamp(player_.pitch + delta_pitch_rad, -1.35f, 1.35f);
}

void FirstPersonCombat::select_weapon_slot(WeaponSlot slot) {
    player_.active_slot = slot;
    last_event_msg_ = "Equipped: " + weapon_name();
}

void FirstPersonCombat::cycle_weapon_slot(int dir) {
    const int cur = static_cast<int>(player_.active_slot);
    const int next = (cur + dir + 4) % 4;
    select_weapon_slot(static_cast<WeaponSlot>(next));
}

float FirstPersonCombat::support_height_at(float x, float z, float current_y, float radius) const {
    float best_y = kStreetY;
    // Smooth step-up onto central Azath / Warren Rift dais steps
    const float r_center = glm::length(glm::vec2(x, z));
    if (r_center < 3.65f && current_y >= 0.28f - 0.35f) {
        best_y = std::max(best_y, 0.28f);
    }
    if (r_center < 2.45f && current_y >= 0.54f - 0.35f) {
        best_y = std::max(best_y, 0.54f);
    }
    for (const auto& zf : zone_floors_) {
        if (x + radius > zf.min.x && x - radius < zf.max.x &&
            z + radius > zf.min.z && z - radius < zf.max.z) {
            if (current_y >= zf.max.y - 0.65f && zf.max.y > best_y) {
                best_y = zf.max.y;
            }
        }
    }
    for (const auto& r : ramps_) {
        if (x + radius * 0.25f >= r.min_xz.x && x - radius * 0.25f <= r.max_xz.x &&
            z + radius * 0.25f >= r.min_xz.y && z - radius * 0.25f <= r.max_xz.y) {
            float t = 0.0f;
            if (r.along_z) {
                const float span = std::max(1e-4f, r.max_xz.y - r.min_xz.y);
                t = std::clamp((z - r.min_xz.y) / span, 0.0f, 1.0f);
            } else {
                const float span = std::max(1e-4f, r.max_xz.x - r.min_xz.x);
                t = std::clamp((x - r.min_xz.x) / span, 0.0f, 1.0f);
            }
            const float ramp_y = r.y_start + (r.y_end - r.y_start) * t;
            if (current_y >= ramp_y - 0.75f && ramp_y > best_y) {
                best_y = ramp_y;
            }
        }
    }
    for (const auto& b : buildings_) {
        if (x + radius > b.min.x && x - radius < b.max.x &&
            z + radius > b.min.z && z - radius < b.max.z) {
            if (current_y >= b.max.y - 0.55f && b.max.y > best_y) {
                best_y = b.max.y;
            }
        }
    }
    return best_y;
}

bool FirstPersonCombat::collides_building_wall(const glm::vec3& pos, float radius, float player_height) const {
    for (const auto& b : buildings_) {
        if (pos.y < b.max.y - 0.40f && (pos.y + player_height) > b.min.y) {
            const float cx = std::clamp(pos.x, b.min.x, b.max.x);
            const float cz = std::clamp(pos.z, b.min.z, b.max.z);
            const float dx = pos.x - cx;
            const float dz = pos.z - cz;
            if ((dx * dx + dz * dz) < (radius * radius)) {
                return true;
            }
        }
    }
    for (const auto& p : pillars_) {
        if (pos.y < p.max_y - 0.40f) {
            const float dx = pos.x - p.center.x;
            const float dz = pos.z - p.center.y;
            const float min_d = p.radius + radius;
            if ((dx * dx + dz * dz) < (min_d * min_d)) {
                return true;
            }
        }
    }
    return false;
}

void FirstPersonCombat::resolve_circle_world_collision(
    glm::vec3& pos,
    glm::vec3* vel,
    float radius,
    float actor_height
) const {
    const float limit = map_half_extent() - 0.85f;
    // 3 iterations of minimum-penetration push-out guarantees smooth wall-sliding and zero getting stuck
    for (int iter = 0; iter < 3; ++iter) {
        bool pushed = false;

        // 1. Circle vs Darujhistan building AABBs
        for (const auto& b : buildings_) {
            if (pos.y >= b.max.y - 0.40f || (pos.y + actor_height) <= b.min.y) continue;
            const float cx = std::clamp(pos.x, b.min.x, b.max.x);
            const float cz = std::clamp(pos.z, b.min.z, b.max.z);
            float dx = pos.x - cx;
            float dz = pos.z - cz;
            const float dist2 = dx * dx + dz * dz;
            if (dist2 < radius * radius) {
                glm::vec2 normal{0.0f};
                float pen = 0.0f;
                if (dist2 > 1e-6f) {
                    const float dist = std::sqrt(dist2);
                    normal = {dx / dist, dz / dist};
                    pen = radius - dist;
                } else {
                    // Center is inside AABB: push out along nearest face
                    const float d_left = pos.x - b.min.x;
                    const float d_right = b.max.x - pos.x;
                    const float d_front = pos.z - b.min.z;
                    const float d_back = b.max.z - pos.z;
                    const float m = std::min({d_left, d_right, d_front, d_back});
                    if (m == d_left) { normal = {-1.0f, 0.0f}; pen = d_left + radius; }
                    else if (m == d_right) { normal = {1.0f, 0.0f}; pen = d_right + radius; }
                    else if (m == d_front) { normal = {0.0f, -1.0f}; pen = d_front + radius; }
                    else { normal = {0.0f, 1.0f}; pen = d_back + radius; }
                }
                pos.x += normal.x * (pen + 0.002f);
                pos.z += normal.y * (pen + 0.002f);
                if (vel) {
                    const float vn = vel->x * normal.x + vel->z * normal.y;
                    if (vn < 0.0f) {
                        vel->x -= normal.x * vn;
                        vel->z -= normal.y * vn;
                    }
                }
                pushed = true;
            }
        }

        // 2. Circle vs Gothic colonnade pillars & central bronze pedestal
        for (const auto& p : pillars_) {
            if (pos.y >= p.max_y - 0.40f) continue;
            const float dx = pos.x - p.center.x;
            const float dz = pos.z - p.center.y;
            const float min_d = p.radius + radius;
            const float dist2 = dx * dx + dz * dz;
            if (dist2 < min_d * min_d) {
                const float dist = std::sqrt(std::max(dist2, 1e-6f));
                const glm::vec2 normal = (dist2 > 1e-6f) ? glm::vec2(dx / dist, dz / dist) : glm::vec2(0.0f, 1.0f);
                const float pen = min_d - dist;
                pos.x += normal.x * (pen + 0.002f);
                pos.z += normal.y * (pen + 0.002f);
                if (vel) {
                    const float vn = vel->x * normal.x + vel->z * normal.y;
                    if (vn < 0.0f) {
                        vel->x -= normal.x * vn;
                        vel->z -= normal.y * vn;
                    }
                }
                pushed = true;
            }
        }

        pos.x = std::clamp(pos.x, -limit, limit);
        pos.z = std::clamp(pos.z, map_min_z() + 0.85f, map_max_z() - 0.85f);
        if (!pushed) break;
    }
}

void FirstPersonCombat::resolve_player_movement(float dt, const PlayerInputState& input) {
    const glm::vec3 flat_fwd = glm::normalize(glm::vec3(std::cos(player_.yaw), 0.0f, std::sin(player_.yaw)));
    const glm::vec3 flat_right = glm::normalize(glm::cross(flat_fwd, glm::vec3(0.0f, 1.0f, 0.0f)));

    player_.dodge_cooldown = std::max(0.0f, player_.dodge_cooldown - dt);
    if (player_.dodge_timer > 0.0f) {
        player_.dodge_timer = std::max(0.0f, player_.dodge_timer - dt);
    }

    // Dodge dash (i-frames + quick burst; cancels melee recovery or charging)
    const bool wants_dodge = input.dodge_pressed || (player_.buffered_input == BufferedInput::Dodge && player_.buffer_timer > 0.0f);
    const bool can_dodge_now = (player_.melee_phase == MeleePhase::Ready || player_.melee_phase == MeleePhase::Recovery);
    if (wants_dodge && can_dodge_now && player_.dodge_cooldown <= 0.0f && player_.stamina >= 24.0f) {
        if (player_.melee_phase == MeleePhase::Recovery) {
            player_.melee_phase = MeleePhase::Ready;
            player_.melee_timer = 0.0f;
        }
        player_.charging_heavy = false;
        player_.heavy_charge = 0.0f;
        if (player_.buffered_input == BufferedInput::Dodge) {
            player_.buffered_input = BufferedInput::None;
            player_.buffer_timer = 0.0f;
        }
        glm::vec3 dir = flat_fwd * input.move_forward + flat_right * input.move_right;
        if (glm::length(dir) < 0.1f) dir = flat_fwd;
        player_.dodge_dir = glm::normalize(dir);
        player_.dodge_timer = 0.24f;
        player_.dodge_cooldown = 0.55f;
        stats_.dodges++;
        emit_sfx(CombatSfxId::DodgeWhoosh, 0.85f);
        player_.stamina -= 24.0f;
        regen_delay_ = 0.65f;
    }

    glm::vec3 wish = flat_fwd * input.move_forward + flat_right * input.move_right;
    if (glm::length(wish) > 1e-4f) wish = glm::normalize(wish);

    const bool sprinting = input.sprint && glm::length(wish) > 0.1f && !player_.blocking && player_.stamina > 5.0f;
    float target_speed = sprinting ? 8.8f : (player_.blocking ? 3.2f : 5.8f);
    if (sprinting) {
        player_.stamina = std::max(0.0f, player_.stamina - 16.0f * dt);
        regen_delay_ = 0.35f;
    }

    if (player_.dodge_timer > 0.0f) {
        player_.velocity.x = player_.dodge_dir.x * 13.5f;
        player_.velocity.z = player_.dodge_dir.z * 13.5f;
    } else {
        const float accel = player_.grounded ? 14.0f : 6.0f;
        const float alpha = 1.0f - std::exp(-accel * dt);
        player_.velocity.x = glm::mix(player_.velocity.x, wish.x * target_speed, alpha);
        player_.velocity.z = glm::mix(player_.velocity.z, wish.z * target_speed, alpha);
    }

    // Coyote time + Jump
    if (player_.grounded) {
        player_.coyote_timer = 0.10f;
    } else {
        player_.coyote_timer = std::max(0.0f, player_.coyote_timer - dt);
    }
    if (input.jump_pressed && player_.coyote_timer > 0.0f) {
        player_.velocity.y = kJumpSpeed;
        player_.grounded = false;
        player_.coyote_timer = 0.0f;
    }

    player_.velocity.y -= kGravity * dt;

    // Iterative circle-vs-world minimum-penetration push-out (smooth wall-sliding, zero sticking)
    glm::vec3 next = player_.feet_pos;
    next.x += player_.velocity.x * dt;
    next.z += player_.velocity.z * dt;
    resolve_circle_world_collision(next, &player_.velocity, player_.radius, 1.75f);

    next.y += player_.velocity.y * dt;
    const float floor_y = support_height_at(next.x, next.z, player_.feet_pos.y, player_.radius);
    if (next.y <= floor_y) {
        next.y = floor_y;
        player_.velocity.y = 0.0f;
        player_.grounded = true;
    } else {
        player_.grounded = false;
    }

    player_.feet_pos = next;

    const float horiz_speed = glm::length(glm::vec2(player_.velocity.x, player_.velocity.z));
    if (player_.grounded && horiz_speed > 0.5f) {
        player_.walk_bob_phase += dt * (horiz_speed * 1.65f);
    }
}

CombatActionDef FirstPersonCombat::action_def(MeleeAttackKind kind) {
    switch (kind) {
        case MeleeAttackKind::Light1:
            return {0.09f, 0.14f, 0.17f, 11.0f, 24.0f, 20.0f, 3.45f, 4.4f, 2.0f, false};
        case MeleeAttackKind::Light2:
            return {0.08f, 0.14f, 0.17f, 11.0f, 28.0f, 24.0f, 3.55f, 4.8f, 2.4f, false};
        case MeleeAttackKind::Light3:
            return {0.11f, 0.16f, 0.22f, 15.0f, 40.0f, 34.0f, 3.90f, 7.2f, 3.8f, false};
        case MeleeAttackKind::Heavy:
            return {0.13f, 0.17f, 0.25f, 22.0f, 58.0f, 52.0f, 4.05f, 8.6f, 5.8f, true};
        case MeleeAttackKind::Kick:
            return {0.08f, 0.13f, 0.18f, 16.0f, 10.0f, 42.0f, 2.95f, 10.5f, 3.2f, true};
        case MeleeAttackKind::Riposte:
            return {0.08f, 0.16f, 0.24f, 10.0f, 98.0f, 0.0f,  3.15f, 7.5f, 4.5f, true};
        default:
            return {};
    }
}

void FirstPersonCombat::emit_sfx(CombatSfxId id, float volume, const glm::vec3* world_pos) {
    float pan = 0.0f;
    if (world_pos) {
        const glm::vec3 delta = *world_pos - player_.feet_pos;
        const float dist = glm::length(glm::vec2(delta.x, delta.z));
        if (dist > 0.25f) {
            const glm::vec3 flat_fwd = glm::normalize(glm::vec3(std::cos(player_.yaw), 0.0f, std::sin(player_.yaw)));
            const glm::vec3 flat_right = glm::normalize(glm::cross(flat_fwd, glm::vec3(0.0f, 1.0f, 0.0f)));
            const glm::vec3 dir = glm::vec3(delta.x, 0.0f, delta.z) / dist;
            pan = std::clamp(glm::dot(dir, flat_right), -1.0f, 1.0f);
            const float atten = std::clamp(1.0f - (dist / 26.0f) * 0.65f, 0.30f, 1.0f);
            volume *= atten;
        }
    }
    pending_sfx_.push_back({id, volume, pan});
}

void FirstPersonCombat::add_warren_stress(float amount) {
    if (amount <= 0.0f) return;
    player_.warren_stress = std::min(100.0f, player_.warren_stress + amount);
    player_.stress_decay_delay = 1.45f;
    if (player_.warren_stress >= 100.0f && !player_.warren_overheated) {
        player_.warren_overheated = true;
        player_.damage_flash = std::max(player_.damage_flash, 0.55f);
        player_.camera_shake = std::max(player_.camera_shake, 0.58f);
        player_.hp = std::max(1.0f, player_.hp - 18.0f);
        stats_.damage_taken += 18.0f;
        pending_vfx_.push_back({player_.feet_pos + glm::vec3(0.0f, 1.2f, 0.0f), WarrenSpellPreset::TelasFirestorm, 1.35f});
        emit_sfx(CombatSfxId::WarrenBacklash, 1.15f);
        last_impact_pos_ = player_.feet_pos;
        impact_ring_radius_ = 3.8f;
        impact_ring_timer_ = 0.42f;
        // Warren Backlash shockwave also scorches & staggers nearby enemies!
        for (auto& a : actors_) {
            if (!a.alive || !a.hostile) continue;
            const glm::vec3 d = a.position - player_.feet_pos;
            const float dist = glm::length(glm::vec2(d.x, d.z));
            if (dist <= 3.8f) {
                const glm::vec3 knock = (dist > 0.05f) ? glm::normalize(glm::vec3(d.x, 0.0f, d.z)) : glm::vec3(0.0f, 0.0f, -1.0f);
                damage_actor(a, 24.0f, knock, 6.2f, true, true, 30.0f, true);
            }
        }
        last_event_msg_ = "[WARREN BACKLASH] Overheated! (-18 HP, nearby foes scorched)";
        std::cout << "[RPG] " << last_event_msg_ << "\n";
    }
}

bool FirstPersonCombat::trigger_blade_infusion() {
    if (!player_.alive || player_.warren_overheated || player_.mana < 22.0f) return false;
    player_.mana -= 22.0f;
    player_.blade_infusion_timer = 8.0f;
    player_.cast_flash = 0.90f;
    player_.active_slot = WeaponSlot::Blade;
    regen_delay_ = 0.45f;
    pending_vfx_.push_back({eye_position() + look_forward() * 0.85f, WarrenSpellPreset::BlueFireGas, 0.85f});
    emit_sfx(CombatSfxId::BlueFireInfuse, 1.0f);
    add_warren_stress(28.0f);
    last_event_msg_ = "[SPELLBLADE] Blue-Fire Blade Infused (8s, +38% DMG)";
    std::cout << "[RPG] " << last_event_msg_ << "\n";
    return true;
}

bool FirstPersonCombat::trigger_shadow_blink() {
    if (!player_.alive || player_.warren_overheated || player_.shadow_blink_cooldown > 0.0f || player_.mana < 26.0f) {
        return false;
    }
    player_.mana -= 26.0f;
    player_.shadow_blink_cooldown = 3.5f;
    player_.dodge_timer = std::max(player_.dodge_timer, 0.30f);
    player_.blink_backstab_window = 1.80f;
    player_.cast_flash = 0.95f;
    regen_delay_ = 0.45f;

    const glm::vec3 start_pos = player_.feet_pos;
    pending_vfx_.push_back({start_pos + glm::vec3(0.0f, 1.1f, 0.0f), WarrenSpellPreset::MeanasShadow, 0.95f});

    // If a hostile is locked/focused within 11m, blink directly behind their back for a Backstab!
    int tidx = focused_target_index();
    bool blinked_behind = false;
    if (tidx >= 0 && tidx < static_cast<int>(actors_.size())) {
        const auto& tgt = actors_[static_cast<size_t>(tidx)];
        const float dist = glm::length(glm::vec2(tgt.position.x - start_pos.x, tgt.position.z - start_pos.z));
        if (tgt.alive && tgt.hostile && dist <= 11.0f) {
            const glm::vec3 enemy_fwd(std::sin(tgt.facing_yaw), 0.0f, std::cos(tgt.facing_yaw));
            glm::vec3 dest = tgt.position - enemy_fwd * 1.85f;
            dest.y = support_height_at(dest.x, dest.z, tgt.position.y, player_.radius);
            resolve_circle_world_collision(dest, nullptr, player_.radius, player_.eye_height + 0.15f);
            player_.feet_pos = dest;
            // Face directly toward target's back
            const glm::vec2 to_tgt(tgt.position.x - dest.x, tgt.position.z - dest.z);
            if (glm::length(to_tgt) > 0.05f) {
                player_.yaw = std::atan2(to_tgt.y, to_tgt.x);
            }
            blinked_behind = true;
        }
    }

    if (!blinked_behind) {
        const glm::vec3 flat_fwd = glm::normalize(glm::vec3(std::cos(player_.yaw), 0.0f, std::sin(player_.yaw)));
        glm::vec3 dest = start_pos;
        constexpr int kSteps = 10;
        const float step_dist = 6.5f / static_cast<float>(kSteps);
        for (int s = 0; s < kSteps; ++s) {
            glm::vec3 next = dest + flat_fwd * step_dist;
            if (collides_building_wall(next, player_.radius, player_.eye_height + 0.15f)) break;
            dest = next;
        }
        resolve_circle_world_collision(dest, nullptr, player_.radius, player_.eye_height + 0.15f);
        dest.y = support_height_at(dest.x, dest.z, dest.y, player_.radius);
        player_.feet_pos = dest;
    }

    pending_vfx_.push_back({player_.feet_pos + glm::vec3(0.0f, 1.1f, 0.0f), WarrenSpellPreset::MeanasShadow, 1.15f});
    emit_sfx(CombatSfxId::ShadowBlink, 1.05f);
    add_warren_stress(32.0f);
    last_event_msg_ = blinked_behind
        ? "[SHADOW BLINK] Teleported behind target! Backstab ready!"
        : "[SHADOW BLINK] Meanas phase step!";
    std::cout << "[RPG] " << last_event_msg_ << "\n";
    return true;
}

void FirstPersonCombat::apply_posture_damage(RpgActor& actor, float posture_dmg) {
    if (!actor.alive || !actor.hostile || posture_dmg <= 0.0f) return;
    if (actor.ai_state == EnemyAIState::Exposed) return;
    actor.posture = std::min(actor.max_posture, actor.posture + posture_dmg);
    actor.posture_decay_delay = 3.2f;
    if (actor.posture >= actor.max_posture) {
        actor.ai_state = EnemyAIState::Exposed;
        actor.state_timer = 2.60f;
        actor.blocking = false;
        actor.block_timer = 0.0f;
        actor.attack_unblockable = false;
        actor.did_attack_hit = false;
        pending_vfx_.push_back({actor.position + glm::vec3(0.0f, 1.25f, 0.0f), WarrenSpellPreset::TelasFirestorm, 0.95f});
        last_impact_pos_ = actor.position;
        impact_ring_radius_ = 2.3f;
        impact_ring_timer_ = 0.36f;
        emit_sfx(CombatSfxId::GuardBreak, 1.05f, &actor.position);
        last_event_msg_ = "[EXPOSED] " + actor.name + " posture broken! LMB to RIPOSTE!";
        std::cout << "[RPG] " << last_event_msg_ << "\n";
    }
}

void FirstPersonCombat::damage_actor(
    RpgActor& actor,
    float damage,
    const glm::vec3& knock_dir,
    float knock_speed,
    bool stagger,
    bool from_player,
    float posture_dmg,
    bool breaks_guard
) {
    if (!actor.alive) return;
    if (from_player) {
        damage *= relic_damage_mult();
        posture_dmg *= relic_posture_mult();
    }

    // Track focused hostile for top-center Target HP/Posture HUD
    if (from_player && actor.hostile) {
        const ptrdiff_t idx = &actor - actors_.data();
        if (idx >= 0 && idx < static_cast<ptrdiff_t>(actors_.size())) {
            last_hit_actor_idx_ = static_cast<int>(idx);
            last_hit_focus_timer_ = 4.5f;
        }
    }

    // Enemy Guard / Guard-Break Rock-Paper-Scissors
    if (actor.hostile && actor.blocking && actor.ai_state != EnemyAIState::Exposed) {
        if (breaks_guard) {
            actor.blocking = false;
            actor.block_timer = 0.0f;
            stats_.guard_breaks++;
            stagger = true;
            posture_dmg += 42.0f;
            emit_sfx(CombatSfxId::GuardBreak, 1.0f, &actor.position);
            last_event_msg_ = "[GUARD BREAK] " + actor.name + " guard shattered!";
            std::cout << "[RPG] " << last_event_msg_ << "\n";
        } else {
            // Light attack clangs off enemy guard: reduced chip damage, no stagger
            const float chip = std::max(3.0f, damage * 0.22f);
            actor.hp = std::max(1.0f, actor.hp - chip);
            actor.hit_flash_timer = 0.10f;
            actor.velocity += knock_dir * (knock_speed * 0.35f);
            if (from_player) {
                player_.hit_marker_timer = std::max(player_.hit_marker_timer, 0.16f);
                actor.aggro_player_bias = std::min(6.0f, actor.aggro_player_bias + 1.5f);
                emit_sfx(CombatSfxId::HitClang, 0.95f, &actor.position);
                last_event_msg_ = "[CLANG] " + actor.name + " blocked! Hold LMB or press [E] Kick!";
            }
            apply_posture_damage(actor, std::max(10.0f, posture_dmg * 0.45f));
            return;
        }
    }

    actor.hp -= damage;
    actor.hit_flash_timer = 0.16f;
    if (from_player && actor.hostile) {
        player_.hit_marker_timer = std::max(player_.hit_marker_timer, 0.24f);
        actor.aggro_player_bias = std::min(6.0f, actor.aggro_player_bias + 2.5f);
    }
    actor.velocity += knock_dir * knock_speed;

    if (stagger && actor.ai_state != EnemyAIState::Exposed) {
        actor.ai_state = EnemyAIState::Staggered;
        actor.state_timer = actor.is_boss ? 0.28f : 0.44f;
        actor.did_attack_hit = false;
        actor.attack_unblockable = false;
    }

    if (actor.hp > 0.0f && actor.is_boss && actor.boss_phase == 1 && actor.hp <= actor.max_hp * 0.55f) {
        actor.boss_phase = 2;
        stats_.boss_phase2_triggered = true;
        actor.posture = 0.0f;
        actor.blocking = false;
        actor.move_speed *= 1.22f;
        actor.attack_damage *= 1.15f;
        actor.boss_nova_cooldown = 2.8f;
        actor.ai_state = EnemyAIState::Staggered;
        actor.state_timer = 0.85f;
        pending_vfx_.push_back({actor.position + glm::vec3(0.0f, 1.4f, 0.0f), WarrenSpellPreset::TelasFirestorm, 1.65f});
        emit_sfx(CombatSfxId::BossRoar, 1.25f, &actor.position);
        last_impact_pos_ = actor.position;
        impact_ring_radius_ = 4.6f;
        impact_ring_timer_ = 0.55f;
        player_.camera_shake = std::max(player_.camera_shake, 0.65f);
        last_event_msg_ = "[BOSS PHASE 2] " + actor.name + " unleashed Ascendant Overdrive!";
        std::cout << "[RPG] " << last_event_msg_ << "\n";
    } else if (actor.hp > 0.0f && posture_dmg > 0.0f) {
        apply_posture_damage(actor, posture_dmg);
    }

    char buf[128];
    if (actor.hp <= 0.0f) {
        actor.hp = 0.0f;
        actor.alive = false;
        actor.blocking = false;
        actor.has_attack_token = false;
        actor.ai_state = EnemyAIState::Dead;
        if (actor.hostile) {
            player_.kills++;
            stats_.kills++;
            const float ls = relic_lifesteal_on_kill();
            if (ls > 0.0f && player_.alive) {
                player_.hp = std::min(player_.max_hp, player_.hp + ls);
            }
            if (actor.is_boss) {
                boss_defeated_ = true;
                RelicItem boss_relic{};
                boss_relic.name = "Ascendant Claw Fang";
                boss_relic.slot = RelicSlot::Blade;
                boss_relic.rarity = RelicRarity::Ascendant;
                boss_relic.damage_mult_bonus = 0.32f;
                boss_relic.posture_mult_bonus = 0.25f;
                boss_relic.lifesteal_on_kill = 10.0f;
                spawn_loot_drop(actor.position, boss_relic);
            } else if (actor.wave_index >= 2 || (stats_.kills % 2 == 0)) {
                RelicItem drop{};
                if (stats_.kills % 3 == 0) {
                    drop.name = "Bridgeburner Ember";
                    drop.slot = RelicSlot::Charm;
                    drop.rarity = RelicRarity::Rare;
                    drop.max_hp_bonus = 25.0f;
                    drop.lifesteal_on_kill = 8.0f;
                } else {
                    drop.name = "Darujhistan Shard";
                    drop.slot = RelicSlot::Warren;
                    drop.rarity = RelicRarity::Rare;
                    drop.mana_regen_bonus = 3.2f;
                    drop.stress_decay_bonus = 4.5f;
                }
                spawn_loot_drop(actor.position, drop);
            }
            std::snprintf(buf, sizeof(buf), "[KO] %s defeated! (Kills: %d)", actor.name.c_str(), player_.kills);
        } else {
            std::snprintf(buf, sizeof(buf), "[ALLY DOWN] %s staggered out of combat (recovers next wave)", actor.name.c_str());
        }
    } else {
        std::snprintf(buf, sizeof(buf), "%s %s -%.0f HP (%.0f/%.0f)",
                      from_player ? "[HIT]" : "[ALLY]", actor.name.c_str(), damage, actor.hp, actor.max_hp);
    }
    if (from_player || !actor.alive) {
        last_event_msg_ = buf;
        std::cout << "[RPG] " << buf << "\n";
    }
}

void FirstPersonCombat::damage_player(float raw_damage, const glm::vec3& attacker_pos, RpgActor* attacker, bool unblockable) {
    if (!player_.alive) return;
    if (player_.dodge_timer > 0.0f) {
        last_event_msg_ = unblockable ? "[DODGE] Evaded UNBLOCKABLE cleave!" : "[DODGE] Evaded!";
        return;
    }

    const glm::vec3 flat_delta{attacker_pos.x - player_.feet_pos.x, 0.0f, attacker_pos.z - player_.feet_pos.z};
    const float fd_len = glm::length(flat_delta);
    const glm::vec3 to_att = (fd_len > 1e-3f) ? (flat_delta / fd_len) : glm::vec3(0.0f, 0.0f, -1.0f);
    const glm::vec3 flat_fwd = glm::normalize(glm::vec3(std::cos(player_.yaw), 0.0f, std::sin(player_.yaw)));
    const glm::vec3 flat_right = glm::normalize(glm::cross(flat_fwd, glm::vec3(0.0f, 1.0f, 0.0f)));
    const bool facing_attacker = glm::dot(to_att, flat_fwd) > 0.25f;

    // Record directional hit indicator angle (0 = front, +pi/2 = right, pi = behind)
    player_.hit_dir_angle = std::atan2(glm::dot(to_att, flat_right), glm::dot(to_att, flat_fwd));
    player_.hit_dir_alpha = 1.0f;

    if (!unblockable && player_.blocking && facing_attacker) {
        if (player_.block_elapsed <= 0.32f) {
            // Perfect Parry! Golden flash + stamina refund + massive posture damage
            player_.hitstop_timer = 0.075f;
            player_.camera_shake = 0.38f;
            player_.parry_flash = 1.0f;
            player_.stamina = std::min(player_.max_stamina, player_.stamina + 18.0f);
            if (attacker) {
                attacker->ai_state = EnemyAIState::Staggered;
                attacker->state_timer = 1.45f;
                attacker->did_attack_hit = false;
                attacker->blocking = false;
                const glm::vec3 push = glm::normalize(glm::vec3(attacker->position.x - player_.feet_pos.x, 0.0f, attacker->position.z - player_.feet_pos.z) + glm::vec3(0.0f, 0.0f, 1e-4f));
                attacker->velocity += push * 5.2f;
                apply_posture_damage(*attacker, 56.0f);
                last_impact_pos_ = attacker->position;
                impact_ring_radius_ = 2.2f;
                impact_ring_timer_ = 0.34f;
                pending_vfx_.push_back({attacker->position + glm::vec3(0.0f, 1.1f, 0.0f), WarrenSpellPreset::BlueFireGas, 0.9f});
            }
            stats_.parries++;
            emit_sfx(CombatSfxId::ParryClang, 1.15f, &attacker_pos);
            last_event_msg_ = "[PARRY] Counter opening!";
            std::cout << "[RPG] [PARRY] Perfect parry! Attacker staggered (+56 posture).\n";
            return;
        }
        const float reduced = raw_damage * 0.25f;
        player_.hp = std::max(0.0f, player_.hp - reduced);
        stats_.damage_taken += reduced;
        player_.stamina = std::max(0.0f, player_.stamina - 14.0f);
        player_.camera_shake = 0.28f;
        regen_delay_ = 0.6f;
        emit_sfx(CombatSfxId::HitClang, 0.85f, &attacker_pos);
        last_event_msg_ = "[BLOCK] Mitigated hit";
        return;
    }

    player_.hp = std::max(0.0f, player_.hp - raw_damage);
    stats_.damage_taken += raw_damage;
    player_.damage_flash = unblockable ? 0.65f : 0.45f;
    player_.camera_shake = unblockable ? 0.72f : 0.55f;
    emit_sfx(CombatSfxId::PlayerHit, unblockable ? 1.15f : 0.90f, &attacker_pos);
    if (unblockable && player_.blocking) {
        player_.blocking = false;
        last_event_msg_ = "[CRUSHED] Unblockable hit! Press [Q] to Dodge crimson strikes!";
    }
    if (player_.hp <= 0.0f) {
        player_.alive = false;
        last_event_msg_ = "[DEAD] Press [R] to respawn";
        std::cout << "[RPG] You fell in Darujhistan. Press [R] to reset encounter.\n";
    }
}

void FirstPersonCombat::start_melee_attack(MeleeAttackKind kind) {
    const CombatActionDef def = action_def(kind);
    if (player_.stamina < def.stamina_cost) return;

    player_.attack_kind = kind;
    player_.melee_phase = MeleePhase::Windup;
    player_.melee_duration = def.windup;
    player_.melee_timer = def.windup;
    player_.melee_hit_mask = 0;
    player_.stamina = std::max(0.0f, player_.stamina - def.stamina_cost);
    player_.charging_heavy = false;
    player_.heavy_charge = 0.0f;
    regen_delay_ = 0.55f;

    // Forward combat lunge impulse for crisp melee momentum
    if (def.lunge_speed > 0.01f) {
        const glm::vec3 flat_fwd = glm::normalize(glm::vec3(std::cos(player_.yaw), 0.0f, std::sin(player_.yaw)));
        player_.velocity.x += flat_fwd.x * def.lunge_speed;
        player_.velocity.z += flat_fwd.z * def.lunge_speed;
    }
    if (kind == MeleeAttackKind::Heavy) {
        emit_sfx(CombatSfxId::HeavyCleave, 0.95f);
    } else if (kind == MeleeAttackKind::Kick) {
        emit_sfx(CombatSfxId::Kick, 0.90f);
    } else if (kind == MeleeAttackKind::Riposte) {
        emit_sfx(CombatSfxId::Riposte, 1.15f);
    } else {
        emit_sfx(CombatSfxId::SwordSwing, 0.75f);
    }
}

namespace {

// Exact 3D closest-point distance between two line segments [p1,q1] and [p2,q2] (Ericson RTCD)
float segment_segment_closest(
    const glm::vec3& p1, const glm::vec3& q1,
    const glm::vec3& p2, const glm::vec3& q2,
    glm::vec3& out_c1, glm::vec3& out_c2
) {
    const glm::vec3 d1 = q1 - p1;
    const glm::vec3 d2 = q2 - p2;
    const glm::vec3 r = p1 - p2;
    const float a = glm::dot(d1, d1);
    const float e = glm::dot(d2, d2);
    const float f = glm::dot(d2, r);

    float s = 0.0f, t = 0.0f;
    if (a <= 1e-6f && e <= 1e-6f) {
        out_c1 = p1;
        out_c2 = p2;
        return glm::length(out_c1 - out_c2);
    }
    if (a <= 1e-6f) {
        s = 0.0f;
        t = std::clamp(f / e, 0.0f, 1.0f);
    } else {
        const float c = glm::dot(d1, r);
        if (e <= 1e-6f) {
            t = 0.0f;
            s = std::clamp(-c / a, 0.0f, 1.0f);
        } else {
            const float b = glm::dot(d1, d2);
            const float denom = a * e - b * b;
            s = (denom != 0.0f) ? std::clamp((b * f - c * e) / denom, 0.0f, 1.0f) : 0.0f;
            t = (b * s + f) / e;
            if (t < 0.0f) {
                t = 0.0f;
                s = std::clamp(-c / a, 0.0f, 1.0f);
            } else if (t > 1.0f) {
                t = 1.0f;
                s = std::clamp((b - c) / a, 0.0f, 1.0f);
            }
        }
    }
    out_c1 = p1 + d1 * s;
    out_c2 = p2 + d2 * t;
    return glm::length(out_c1 - out_c2);
}

bool segment_intersects_aabb(const glm::vec3& a, const glm::vec3& b, const AABB3& box) {
    const glm::vec3 dir = b - a;
    float tmin = 0.0f;
    float tmax = 1.0f;
    for (int axis = 0; axis < 3; ++axis) {
        const float d = dir[axis];
        if (std::abs(d) < 1e-6f) {
            if (a[axis] < box.min[axis] || a[axis] > box.max[axis]) return false;
        } else {
            float t1 = (box.min[axis] - a[axis]) / d;
            float t2 = (box.max[axis] - a[axis]) / d;
            if (t1 > t2) std::swap(t1, t2);
            tmin = std::max(tmin, t1);
            tmax = std::min(tmax, t2);
            if (tmin > tmax) return false;
        }
    }
    return tmin <= tmax && tmax >= 0.0f && tmin <= 1.0f;
}

} // namespace

bool FirstPersonCombat::segment_blocked_by_world(const glm::vec3& a, const glm::vec3& b) const {
    for (const auto& box : buildings_) {
        if (segment_intersects_aabb(a, b, box)) return true;
    }
    const glm::vec2 a2(a.x, a.z), b2(b.x, b.z);
    const glm::vec2 ab = b2 - a2;
    const float ab2 = glm::dot(ab, ab);
    for (const auto& pil : pillars_) {
        if (std::min(a.y, b.y) > pil.max_y) continue;
        const float u = (ab2 > 1e-6f) ? std::clamp(glm::dot(pil.center - a2, ab) / ab2, 0.0f, 1.0f) : 0.0f;
        const glm::vec2 closest = a2 + ab * u;
        if (glm::length(closest - pil.center) < pil.radius * 0.90f) return true;
    }
    return false;
}

void FirstPersonCombat::perform_melee_hit_check() {
    const CombatActionDef def = action_def(player_.attack_kind);
    const glm::vec3 eye = eye_position();
    const glm::vec3 fwd = look_forward();
    const glm::vec3 right = glm::normalize(glm::cross(fwd, glm::vec3(0.0f, 1.0f, 0.0f)));
    const glm::vec3 up = glm::normalize(glm::cross(right, fwd));

    const float cur_u = std::clamp(1.0f - player_.melee_timer / std::max(player_.melee_duration, 0.01f), 0.0f, 1.0f);
    const float prev_u = std::clamp(player_.melee_prev_u, 0.0f, cur_u);
    player_.melee_prev_u = cur_u;

    // Build true 3D swept weapon blade segment (hilt -> tip) at normalized swing progress u in [0,1]
    auto compute_blade_segment = [&](float u, glm::vec3& out_hilt, glm::vec3& out_tip) {
        const float blade_len = std::clamp(def.reach - 0.55f, 1.25f, 2.55f);
        float yaw_ang = 0.0f;
        float pitch_ang = 0.0f;
        glm::vec3 hand_offset = right * 0.24f - up * 0.16f + fwd * 0.35f;

        if (player_.attack_kind == MeleeAttackKind::Light1) {
            // Right-to-left diagonal slash
            yaw_ang = glm::mix(0.95f, -0.95f, u);
            pitch_ang = glm::mix(0.18f, -0.22f, u);
            hand_offset = right * glm::mix(0.32f, -0.24f, u) - up * 0.14f + fwd * 0.42f;
        } else if (player_.attack_kind == MeleeAttackKind::Light2) {
            // Left-to-right reverse slash
            yaw_ang = glm::mix(-0.95f, 0.95f, u);
            pitch_ang = glm::mix(-0.16f, 0.20f, u);
            hand_offset = right * glm::mix(-0.28f, 0.30f, u) - up * 0.14f + fwd * 0.42f;
        } else if (player_.attack_kind == MeleeAttackKind::Light3 || player_.attack_kind == MeleeAttackKind::Heavy) {
            // Overhead vertical cleave
            yaw_ang = glm::mix(0.16f, -0.14f, u);
            pitch_ang = glm::mix(0.95f, -0.68f, u);
            hand_offset = right * 0.12f + up * glm::mix(0.28f, -0.24f, u) + fwd * 0.45f;
        } else if (player_.attack_kind == MeleeAttackKind::Kick) {
            // Straight forward boot thrust at waist height
            yaw_ang = 0.0f;
            pitch_ang = -0.12f;
            hand_offset = -up * 0.52f + fwd * glm::mix(0.20f, 0.65f, u);
        } else {
            // Riposte deep thrust
            yaw_ang = 0.0f;
            pitch_ang = 0.0f;
            hand_offset = right * 0.10f - up * 0.10f + fwd * glm::mix(0.30f, 0.85f, u);
        }

        const glm::vec3 dir = glm::normalize(
            fwd * (std::cos(yaw_ang) * std::cos(pitch_ang)) +
            right * (std::sin(yaw_ang) * std::cos(pitch_ang)) +
            up * std::sin(pitch_ang)
        );
        out_hilt = eye + hand_offset;
        out_tip  = out_hilt + dir * blade_len;
    };

    bool landed = false;
    bool wall_clanked = false;
    constexpr int kSubSteps = 3;

    for (int step = 0; step < kSubSteps; ++step) {
        const float su = glm::mix(prev_u, cur_u, static_cast<float>(step + 1) / static_cast<float>(kSubSteps));
        glm::vec3 blade_a{}, blade_b{};
        compute_blade_segment(su, blade_a, blade_b);
        const float blade_radius = (player_.attack_kind == MeleeAttackKind::Heavy) ? 0.24f : 0.18f;

        for (size_t i = 0; i < actors_.size() && i < 32; ++i) {
            auto& a = actors_[i];
            if (!a.alive || !a.hostile) continue;
            if ((player_.melee_hit_mask & (1u << i)) != 0u) continue;

            // Broadphase bounding sphere reject
            const float h_scale = a.is_boss ? 1.24f : 1.0f;
            const glm::vec3 actor_mid = a.position + glm::vec3(0.0f, 0.95f * h_scale, 0.0f);
            if (glm::length(actor_mid - eye) > def.reach + 1.35f) continue;

            // 3-Zone Anatomical 3D Hurtboxes: Head (1.35x Crit), Torso (1.0x), Legs (0.85x)
            glm::vec3 c1{}, c2{}, hit_pt{};
            float zone_mult = 0.0f;
            bool is_headshot = false;

            const glm::vec3 head_c = a.position + glm::vec3(0.0f, 1.56f * h_scale, 0.0f);
            const float d_head = segment_segment_closest(blade_a, blade_b, head_c, head_c, c1, c2);
            if (d_head <= 0.28f * h_scale + blade_radius) {
                zone_mult = 1.35f;
                is_headshot = true;
                hit_pt = c2;
            } else {
                const glm::vec3 torso_a = a.position + glm::vec3(0.0f, 0.74f * h_scale, 0.0f);
                const glm::vec3 torso_b = a.position + glm::vec3(0.0f, 1.40f * h_scale, 0.0f);
                const float d_torso = segment_segment_closest(blade_a, blade_b, torso_a, torso_b, c1, c2);
                if (d_torso <= 0.44f * h_scale + blade_radius) {
                    zone_mult = 1.0f;
                    hit_pt = c2;
                } else {
                    const glm::vec3 leg_a = a.position + glm::vec3(0.0f, 0.14f * h_scale, 0.0f);
                    const glm::vec3 leg_b = a.position + glm::vec3(0.0f, 0.72f * h_scale, 0.0f);
                    const float d_legs = segment_segment_closest(blade_a, blade_b, leg_a, leg_b, c1, c2);
                    if (d_legs <= 0.36f * h_scale + blade_radius) {
                        zone_mult = 0.85f;
                        hit_pt = c2;
                    }
                }
            }

            if (zone_mult <= 0.0f) continue;

            // World geometry occlusion: stone walls and pillars physically block melee blades
            if (segment_blocked_by_world(eye, hit_pt)) {
                if (!wall_clanked) {
                    wall_clanked = true;
                    emit_sfx(CombatSfxId::BlockClang, 0.65f, &hit_pt);
                }
                continue;
            }

            player_.melee_hit_mask |= (1u << i);
            const glm::vec2 d_xz(a.position.x - player_.feet_pos.x, a.position.z - player_.feet_pos.z);
            const float dist_xz = glm::length(d_xz);
            const glm::vec3 knock = (dist_xz > 0.05f)
                ? glm::vec3(d_xz.x / dist_xz, 0.0f, d_xz.y / dist_xz)
                : glm::normalize(glm::vec3(fwd.x, 0.0f, fwd.z));

            float final_dmg = def.damage * zone_mult;
            float final_posture = def.posture_damage * (is_headshot ? 1.35f : 1.0f);
            bool breaks = def.breaks_guard;
            bool stagger = true;

            if (player_.attack_kind == MeleeAttackKind::Riposte && a.ai_state == EnemyAIState::Exposed) {
                a.posture = 0.0f;
                a.ai_state = EnemyAIState::Staggered;
                a.state_duration = 0.65f;
                a.state_timer = 0.65f;
                stats_.ripostes++;
                last_event_msg_ = "[RIPOSTE] Critical execution on " + a.name + "!";
                std::cout << "[RPG] [RIPOSTE] Critical finisher on " << a.name << " (-" << final_dmg << " HP)!\n";
            } else {
                const glm::vec2 enemy_fwd(std::sin(a.facing_yaw), std::cos(a.facing_yaw));
                const glm::vec2 attack_dir = (dist_xz > 0.05f) ? (d_xz / dist_xz) : glm::normalize(glm::vec2(fwd.x, fwd.z));
                if (glm::dot(attack_dir, enemy_fwd) > 0.45f && player_.attack_kind != MeleeAttackKind::Kick) {
                    final_dmg *= 1.50f;
                    final_posture *= 1.60f;
                    breaks = true;
                } else if (is_headshot && player_.attack_kind != MeleeAttackKind::Kick) {
                    last_event_msg_ = "[HEADSHOT] Critical cleave on " + a.name + "!";
                }
            }

            if (player_.blade_infusion_timer > 0.0f && player_.attack_kind != MeleeAttackKind::Kick) {
                const float stress_mult = is_warren_overcharged() ? 1.25f : 1.0f;
                final_dmg *= (1.38f * stress_mult);
                final_posture *= 1.25f;
                stats_.spellblade_combos++;
            }
            if (player_.blink_backstab_window > 0.0f && player_.attack_kind != MeleeAttackKind::Kick) {
                final_dmg *= 1.25f;
                stats_.spellblade_combos++;
                player_.blink_backstab_window = 0.0f;
            }

            if (player_.attack_kind == MeleeAttackKind::Kick) {
                const glm::vec3 probe = a.position + knock * 1.45f;
                if (collides_building_wall(probe, 0.48f, 1.75f)) {
                    final_dmg += 24.0f;
                    final_posture += 26.0f;
                    last_event_msg_ = "[WALL SLAM] Kicked " + a.name + " into stone!";
                }
            }

            damage_actor(a, final_dmg, knock, def.knock_speed, stagger, true, final_posture, breaks);
            emit_sfx(player_.attack_kind == MeleeAttackKind::Riposte ? CombatSfxId::Riposte : CombatSfxId::HitFlesh,
                     (is_headshot || player_.attack_kind == MeleeAttackKind::Heavy) ? 1.05f : 0.85f, &hit_pt);
            pending_vfx_.push_back({hit_pt, (is_headshot || player_.attack_kind == MeleeAttackKind::Heavy || player_.attack_kind == MeleeAttackKind::Riposte) ? WarrenSpellPreset::TelasFirestorm : WarrenSpellPreset::BlueFireGas, (is_headshot || player_.attack_kind == MeleeAttackKind::Riposte) ? 1.05f : 0.55f});
            last_impact_pos_ = hit_pt;
            impact_ring_radius_ = (player_.attack_kind == MeleeAttackKind::Riposte || player_.attack_kind == MeleeAttackKind::Heavy) ? 2.1f : 1.4f;
            impact_ring_timer_ = 0.25f;
            landed = true;
        }

        // Swept blade can also physically shatter blue-fire gas lamps
        for (auto& g : gas_lamps_) {
            if (!g.intact) continue;
            glm::vec3 c1{}, c2{};
            const float d_lamp = segment_segment_closest(blade_a, blade_b, g.position - glm::vec3(0.0f, 0.35f, 0.0f), g.position + glm::vec3(0.0f, 0.25f, 0.0f), c1, c2);
            if (d_lamp <= 0.36f + blade_radius && !segment_blocked_by_world(eye, g.position)) {
                g.intact = false;
                detonate_explosion(g.position, g.blast_radius, g.blast_damage, WarrenSpellPreset::BlueFireGas, true, true, false);
                landed = true;
            }
        }
    }

    if (landed) {
        player_.hit_marker_timer = 0.24f;
        if (player_.attack_kind == MeleeAttackKind::Riposte) {
            player_.hitstop_timer = 0.090f;
            player_.camera_shake = 0.60f;
        } else if (player_.attack_kind == MeleeAttackKind::Heavy || player_.attack_kind == MeleeAttackKind::Light3) {
            player_.hitstop_timer = 0.065f;
            player_.camera_shake = 0.45f;
        } else {
            player_.hitstop_timer = 0.040f;
            player_.camera_shake = 0.22f;
        }
    }
}

void FirstPersonCombat::fire_projectile(WeaponSlot slot) {
    float mana_cost = 0.0f;
    float speed = 22.0f;
    float damage = 36.0f;
    float blast = 3.2f;
    bool is_bomb = false;
    WarrenSpellPreset preset = WarrenSpellPreset::MeanasShadow;

    if (slot == WeaponSlot::MeanasBolt) {
        mana_cost = 18.0f;
        speed = 24.0f;
        damage = 38.0f;
        blast = 3.4f;
        preset = WarrenSpellPreset::MeanasShadow;
    } else if (slot == WeaponSlot::MoranthBomb) {
        mana_cost = 28.0f;
        speed = 15.5f;
        damage = 64.0f;
        blast = 5.2f;
        is_bomb = true;
        preset = WarrenSpellPreset::TelasFirestorm;
    } else if (slot == WeaponSlot::BlueFire) {
        mana_cost = 22.0f;
        speed = 28.0f;
        damage = 44.0f;
        blast = 4.0f;
        preset = WarrenSpellPreset::BlueFireGas;
    }

    if (player_.warren_overheated && !is_bomb) {
        last_event_msg_ = "[OVERHEATED] Warren venting — use Blade or Moranth Bomb!";
        return;
    }
    if (player_.mana < mana_cost || player_.cast_cooldown > 0.0f) {
        return;
    }
    if (!is_bomb && is_warren_overcharged()) {
        damage *= 1.25f;
    }

    auto it = std::find_if(projectiles_.begin(), projectiles_.end(), [](const RpgProjectile& p) { return !p.active; });
    if (it == projectiles_.end()) return;

    player_.mana -= mana_cost;
    player_.cast_cooldown = is_bomb ? 0.48f : 0.30f;
    player_.cast_recoil = 1.0f;
    player_.cast_flash = 0.85f;
    regen_delay_ = 0.50f;

    const glm::vec3 fwd = look_forward();
    it->active = true;
    it->from_player = true;
    it->hostile_projectile = false;
    it->is_bomb = is_bomb;
    it->preset = preset;
    it->position = eye_position() + fwd * 0.85f + glm::vec3(0.0f, -0.10f, 0.0f);
    it->velocity = fwd * speed + (is_bomb ? glm::vec3(0.0f, 4.6f, 0.0f) : glm::vec3(0.0f));
    it->radius = is_bomb ? 0.28f : 0.24f;
    it->blast_radius = blast;
    it->damage = damage;
    it->life = 4.0f;
    pending_vfx_.push_back({it->position, preset, 0.45f});
    emit_sfx(CombatSfxId::WarrenCast, is_bomb ? 0.80f : 0.95f);
    if (!is_bomb) {
        add_warren_stress(slot == WeaponSlot::BlueFire ? 20.0f : 16.0f);
    }
}

void FirstPersonCombat::detonate_explosion(
    const glm::vec3& pos,
    float radius,
    float damage,
    WarrenSpellPreset preset,
    bool can_chain_gas,
    bool from_player,
    bool hostile_blast
) {
    pending_vfx_.push_back({pos, preset, 1.35f});
    emit_sfx(CombatSfxId::GasExplosion, 1.05f, &pos);
    last_impact_pos_ = {pos.x, std::max(kStreetY, pos.y - 0.1f), pos.z};
    impact_ring_radius_ = radius * 0.85f;
    impact_ring_timer_ = 0.42f;
    player_.camera_shake = std::max(player_.camera_shake, 0.48f);

    if (hostile_blast) {
        // Hostile Moranth Sapper bomb damages player & allies within radius
        if (player_.alive) {
            const float dp = glm::length((player_.feet_pos + glm::vec3(0.0f, 0.9f, 0.0f)) - pos);
            if (dp <= radius) {
                const float falloff = 1.0f - 0.45f * (dp / std::max(radius, 0.01f));
                damage_player(damage * falloff, pos, nullptr, true);
            }
        }
        for (auto& a : actors_) {
            if (!a.alive || a.hostile) continue;
            const glm::vec3 diff = (a.position + glm::vec3(0.0f, 0.9f, 0.0f)) - pos;
            const float dist = glm::length(diff);
            if (dist <= radius) {
                const float falloff = 1.0f - 0.45f * (dist / std::max(radius, 0.01f));
                const glm::vec3 knock = (dist > 0.05f) ? glm::normalize(glm::vec3(diff.x, 0.0f, diff.z)) : glm::vec3(0.0f, 0.0f, 1.0f);
                damage_actor(a, damage * falloff * 0.7f, knock, 4.5f, false, false, 0.0f, true);
            }
        }
        return;
    }

    for (auto& a : actors_) {
        if (!a.alive || !a.hostile) continue;
        const glm::vec3 diff = (a.position + glm::vec3(0.0f, 0.9f, 0.0f)) - pos;
        const float dist = glm::length(diff);
        if (dist <= radius) {
            const float falloff = 1.0f - 0.45f * (dist / std::max(radius, 0.01f));
            const glm::vec3 knock = (dist > 0.05f) ? glm::normalize(glm::vec3(diff.x, 0.0f, diff.z)) : glm::vec3(0.0f, 0.0f, -1.0f);
            damage_actor(a, damage * falloff, knock, from_player ? 6.8f : 3.2f, from_player, from_player, from_player ? 28.0f : 6.0f, true);
        }
    }

    if (can_chain_gas) {
        for (auto& g : gas_lamps_) {
            if (!g.intact) continue;
            if (glm::length(g.position - pos) <= radius + 0.6f) {
                g.intact = false;
                stats_.gas_chains++;
                std::cout << "[RPG] [GAS-CHAIN] Blue-Fire gas lamp ruptured!\n";
                detonate_explosion(g.position, g.blast_radius, g.blast_damage, WarrenSpellPreset::BlueFireGas, true, from_player, false);
            }
        }
    }
}

void FirstPersonCombat::update_projectiles(float dt) {
    for (auto& p : projectiles_) {
        if (!p.active) continue;
        p.life -= dt;
        if (p.life <= 0.0f) {
            p.active = false;
            continue;
        }
        if (p.is_bomb) {
            p.velocity.y -= kGravity * 0.82f * dt;
        }
        p.position += p.velocity * dt;

        bool hit = (p.position.y <= kStreetY + 0.05f);
        if (!hit) {
            for (const auto& b : buildings_) {
                if (p.position.x > b.min.x && p.position.x < b.max.x &&
                    p.position.y > b.min.y && p.position.y < b.max.y &&
                    p.position.z > b.min.z && p.position.z < b.max.z) {
                    hit = true;
                    break;
                }
            }
        }
        if (!hit && p.hostile_projectile) {
            if (player_.alive && glm::length(p.position - (player_.feet_pos + glm::vec3(0.0f, 0.95f, 0.0f))) <= 0.72f + p.radius) {
                hit = true;
            }
        } else if (!hit) {
            for (const auto& a : actors_) {
                if (!a.alive || !a.hostile) continue;
                const glm::vec3 center = a.position + glm::vec3(0.0f, 0.95f, 0.0f);
                if (glm::length(p.position - center) <= 0.78f + p.radius) {
                    hit = true;
                    break;
                }
            }
        }
        if (!hit && !p.hostile_projectile) {
            for (const auto& g : gas_lamps_) {
                if (g.intact && glm::length(p.position - g.position) <= 0.80f + p.radius) {
                    hit = true;
                    break;
                }
            }
        }

        if (hit) {
            p.active = false;
            detonate_explosion(p.position, p.blast_radius, p.damage, p.preset, p.from_player && !p.hostile_projectile, p.from_player, p.hostile_projectile);
        }
    }
}

void FirstPersonCombat::toggle_target_lock() {
    if (locked_actor_idx_ >= 0 && locked_actor_idx_ < static_cast<int>(actors_.size()) &&
        actors_[static_cast<size_t>(locked_actor_idx_)].alive) {
        locked_actor_idx_ = -1;
        last_event_msg_ = "Target lock released";
        return;
    }
    const glm::vec2 flat_fwd = glm::normalize(glm::vec2(std::cos(player_.yaw), std::sin(player_.yaw)));
    int best = -1;
    float best_score = 1e9f;
    for (size_t i = 0; i < actors_.size(); ++i) {
        const auto& a = actors_[i];
        if (!a.alive || !a.hostile) continue;
        const glm::vec2 d(a.position.x - player_.feet_pos.x, a.position.z - player_.feet_pos.z);
        const float dist = glm::length(d);
        if (dist > 18.0f || dist < 0.1f) continue;
        const float align = glm::dot(d / dist, flat_fwd);
        if (align < 0.15f) continue;
        const float score = dist * (1.35f - align);
        if (score < best_score) {
            best_score = score;
            best = static_cast<int>(i);
        }
    }
    locked_actor_idx_ = best;
    if (best >= 0) {
        last_event_msg_ = "[LOCKED] " + actors_[static_cast<size_t>(best)].name;
    }
}

int FirstPersonCombat::focused_target_index() const {
    if (locked_actor_idx_ >= 0 && locked_actor_idx_ < static_cast<int>(actors_.size()) &&
        actors_[static_cast<size_t>(locked_actor_idx_)].alive && actors_[static_cast<size_t>(locked_actor_idx_)].hostile) {
        return locked_actor_idx_;
    }
    if (last_hit_focus_timer_ > 0.0f && last_hit_actor_idx_ >= 0 &&
        last_hit_actor_idx_ < static_cast<int>(actors_.size()) &&
        actors_[static_cast<size_t>(last_hit_actor_idx_)].alive && actors_[static_cast<size_t>(last_hit_actor_idx_)].hostile) {
        return last_hit_actor_idx_;
    }
    return -1;
}

void FirstPersonCombat::resolve_player_combat(float dt, const PlayerInputState& input) {
    player_.cast_cooldown = std::max(0.0f, player_.cast_cooldown - dt);
    player_.cast_recoil = std::max(0.0f, player_.cast_recoil - dt * 5.0f);
    player_.combo_reset_timer = std::max(0.0f, player_.combo_reset_timer - dt);
    player_.buffer_timer = std::max(0.0f, player_.buffer_timer - dt);
    if (player_.buffer_timer <= 0.0f) {
        player_.buffered_input = BufferedInput::None;
    }
    if (player_.combo_reset_timer <= 0.0f && player_.melee_phase == MeleePhase::Ready) {
        player_.combo_step = 0;
    }

    if (input.lock_toggle_pressed) {
        toggle_target_lock();
    }

    // Soft lock-on gentle camera tracking while locked
    if (locked_actor_idx_ >= 0) {
        if (locked_actor_idx_ >= static_cast<int>(actors_.size()) || !actors_[static_cast<size_t>(locked_actor_idx_)].alive) {
            locked_actor_idx_ = -1;
        } else {
            const auto& tgt = actors_[static_cast<size_t>(locked_actor_idx_)];
            const glm::vec3 d = (tgt.position + glm::vec3(0.0f, 1.15f, 0.0f)) - eye_position();
            const float dist = glm::length(d);
            if (dist > 22.0f) {
                locked_actor_idx_ = -1;
            } else if (dist > 0.25f) {
                const float target_yaw = std::atan2(d.z, d.x);
                const float target_pitch = std::clamp(std::asin(std::clamp(d.y / dist, -0.9f, 0.9f)), -0.85f, 0.85f);
                const float alpha = 1.0f - std::exp(-7.5f * dt);
                player_.yaw += wrap_angle(target_yaw - player_.yaw) * alpha;
                player_.pitch = glm::mix(player_.pitch, target_pitch, alpha * 0.7f);
            }
        }
    }

    // Block state (can cancel Recovery frames for crisp defensive response!)
    const bool can_block = (player_.melee_phase == MeleePhase::Ready || player_.melee_phase == MeleePhase::Recovery);
    const bool wants_block = input.block_held && can_block && player_.stamina > 2.0f;
    if (wants_block) {
        if (player_.melee_phase == MeleePhase::Recovery) {
            player_.melee_phase = MeleePhase::Ready;
            player_.melee_timer = 0.0f;
        }
        player_.charging_heavy = false;
        player_.heavy_charge = 0.0f;
        player_.blocking = true;
        player_.block_elapsed += dt;
        player_.block_alpha = std::min(1.0f, player_.block_alpha + dt * 9.0f);
    } else {
        player_.blocking = false;
        player_.block_elapsed = 0.0f;
        player_.block_alpha = std::max(0.0f, player_.block_alpha - dt * 9.0f);
    }

    // Phase 6B timers: Blade Infusion, Shadow Blink cooldown, Warren Stress cooling
    player_.blade_infusion_timer = std::max(0.0f, player_.blade_infusion_timer - dt);
    player_.shadow_blink_cooldown = std::max(0.0f, player_.shadow_blink_cooldown - dt);
    player_.blink_backstab_window = std::max(0.0f, player_.blink_backstab_window - dt);
    if (player_.warren_overheated) {
        player_.warren_stress = std::max(0.0f, player_.warren_stress - 34.0f * dt);
        if (player_.warren_stress <= 0.0f) {
            player_.warren_overheated = false;
            last_event_msg_ = "Warren cooled — spellcasting ready";
        }
    } else if (player_.stress_decay_delay > 0.0f) {
        player_.stress_decay_delay = std::max(0.0f, player_.stress_decay_delay - dt);
    } else if (player_.warren_stress > 0.0f) {
        player_.warren_stress = std::max(0.0f, player_.warren_stress - 14.0f * dt);
    }

    // Quick-cast & Spellblade hotkeys
    if (input.blade_infuse_pressed) {
        trigger_blade_infusion();
    } else if (input.shadow_blink_pressed) {
        trigger_shadow_blink();
    } else if (input.quick_warren_pressed) {
        fire_projectile(WeaponSlot::MeanasBolt);
    } else if (input.quick_bomb_pressed) {
        fire_projectile(WeaponSlot::MoranthBomb);
    }

    // Helper: check if an Exposed enemy is right in front for a Riposte finisher
    auto has_exposed_riposte_target = [&]() -> bool {
        const glm::vec2 flat_fwd = glm::normalize(glm::vec2(std::cos(player_.yaw), std::sin(player_.yaw)));
        for (const auto& a : actors_) {
            if (!a.alive || !a.hostile || a.ai_state != EnemyAIState::Exposed) continue;
            const glm::vec2 d(a.position.x - player_.feet_pos.x, a.position.z - player_.feet_pos.z);
            const float dist = glm::length(d);
            if (dist <= 2.95f && (dist < 0.2f || glm::dot(d / dist, flat_fwd) > 0.35f)) {
                return true;
            }
        }
        return false;
    };

    auto next_light_kind = [&]() -> MeleeAttackKind {
        if (has_exposed_riposte_target()) return MeleeAttackKind::Riposte;
        if (player_.combo_step == 1) return MeleeAttackKind::Light2;
        if (player_.combo_step == 2) return MeleeAttackKind::Light3;
        return MeleeAttackKind::Light1;
    };

    // Capture inputs into 0.16s input buffer if currently mid-swing
    if (player_.melee_phase != MeleePhase::Ready) {
        if (input.kick_pressed) {
            player_.buffered_input = BufferedInput::Kick;
            player_.buffer_timer = 0.16f;
        } else if (input.primary_attack_pressed && player_.active_slot == WeaponSlot::Blade) {
            player_.buffered_input = BufferedInput::LightAttack;
            player_.buffer_timer = 0.16f;
        } else if (input.dodge_pressed) {
            player_.buffered_input = BufferedInput::Dodge;
            player_.buffer_timer = 0.16f;
        }
    }

    // Ready-state attack / kick / heavy-charge logic
    if (!player_.blocking && player_.melee_phase == MeleePhase::Ready) {
        if (input.kick_pressed || (player_.buffered_input == BufferedInput::Kick && player_.buffer_timer > 0.0f)) {
            player_.buffered_input = BufferedInput::None;
            player_.buffer_timer = 0.0f;
            start_melee_attack(MeleeAttackKind::Kick);
        } else if (player_.active_slot == WeaponSlot::Blade) {
            if (player_.buffered_input == BufferedInput::LightAttack && player_.buffer_timer > 0.0f) {
                player_.buffered_input = BufferedInput::None;
                player_.buffer_timer = 0.0f;
                start_melee_attack(next_light_kind());
            } else if (input.primary_attack_pressed && !input.primary_attack_held) {
                // Single-frame tap (or automated test click): immediate light/riposte
                start_melee_attack(next_light_kind());
            } else if (input.primary_attack_pressed && input.primary_attack_held) {
                // Begin charging heavy (or immediate Riposte if an Exposed enemy is right in front!)
                if (has_exposed_riposte_target()) {
                    start_melee_attack(MeleeAttackKind::Riposte);
                } else {
                    player_.charging_heavy = true;
                    player_.heavy_charge = 0.0f;
                }
            } else if (player_.charging_heavy) {
                if (input.primary_attack_held) {
                    player_.heavy_charge = std::min(1.0f, player_.heavy_charge + dt / 0.34f);
                    if (player_.heavy_charge >= 1.0f) {
                        start_melee_attack(MeleeAttackKind::Heavy);
                    }
                } else {
                    // Released before full charge -> crisp light combo attack
                    const bool full = (player_.heavy_charge >= 0.82f);
                    start_melee_attack(full ? MeleeAttackKind::Heavy : next_light_kind());
                }
            }
        } else if (input.primary_attack_pressed) {
            fire_projectile(player_.active_slot);
        }
    }

    // Data-driven melee state machine
    if (player_.melee_phase != MeleePhase::Ready) {
        const CombatActionDef def = action_def(player_.attack_kind);
        player_.melee_timer -= dt;
        if (player_.melee_phase == MeleePhase::Windup && player_.melee_timer <= 0.0f) {
            player_.melee_phase = MeleePhase::Active;
            player_.melee_duration = def.active;
            player_.melee_timer = def.active;
            player_.melee_prev_u = 0.0f;
        } else if (player_.melee_phase == MeleePhase::Active) {
            perform_melee_hit_check();
            if (player_.melee_timer <= 0.0f) {
                player_.melee_phase = MeleePhase::Recovery;
                player_.melee_duration = def.recovery;
                player_.melee_timer = def.recovery;
            }
        } else if (player_.melee_phase == MeleePhase::Recovery && player_.melee_timer <= 0.0f) {
            player_.melee_phase = MeleePhase::Ready;
            if (player_.attack_kind == MeleeAttackKind::Light1 ||
                player_.attack_kind == MeleeAttackKind::Light2 ||
                player_.attack_kind == MeleeAttackKind::Light3) {
                player_.combo_step = (player_.combo_step + 1) % 3;
            } else {
                player_.combo_step = 0;
            }
            player_.combo_reset_timer = 1.15f;
        }
    }

    // Regenerate stamina & mana smoothly
    if (regen_delay_ > 0.0f) {
        regen_delay_ = std::max(0.0f, regen_delay_ - dt);
    } else {
        player_.stamina = std::min(player_.max_stamina, player_.stamina + 26.0f * dt);
    }
    player_.mana = std::min(player_.max_mana, player_.mana + (11.5f + relic_mana_regen_bonus()) * dt);
}

void FirstPersonCombat::fire_actor_spell(const RpgActor& caster, const glm::vec3& target_pos, bool hostile_bomb) {
    auto it = std::find_if(projectiles_.begin(), projectiles_.end(), [](const RpgProjectile& p) { return !p.active; });
    if (it == projectiles_.end()) return;

    const glm::vec3 origin = caster.position + glm::vec3(0.0f, 1.35f, 0.0f);
    glm::vec3 dir = (target_pos + glm::vec3(0.0f, 0.9f, 0.0f)) - origin;
    const float len = glm::length(dir);
    dir = (len > 1e-3f) ? (dir / len) : glm::vec3(0.0f, 0.0f, -1.0f);

    it->active = true;
    it->from_player = false;
    it->hostile_projectile = hostile_bomb;
    it->is_bomb = hostile_bomb;
    it->preset = hostile_bomb ? WarrenSpellPreset::TelasFirestorm : WarrenSpellPreset::MeanasShadow;
    it->position = origin + dir * 0.65f;
    it->velocity = hostile_bomb
        ? (dir * 11.5f + glm::vec3(0.0f, 4.8f, 0.0f))
        : (dir * 19.5f);
    it->radius = 0.24f;
    it->blast_radius = hostile_bomb ? 3.1f : 2.6f;
    it->damage = caster.attack_damage;
    it->life = 3.2f;
    pending_vfx_.push_back({it->position, it->preset, 0.40f});
}

void FirstPersonCombat::update_actors(float dt) {
    // 1. Attack Token Scheduler: at most kMaxAttackTokens (2) hostiles may engage player simultaneously
    int active_tokens = 0;
    for (auto& e : actors_) {
        if (!e.alive || !e.hostile || e.target_actor_idx != -1 ||
            e.ai_state == EnemyAIState::Exposed || e.ai_state == EnemyAIState::Staggered) {
            e.has_attack_token = false;
        } else if (e.has_attack_token) {
            ++active_tokens;
        }
    }
    if (active_tokens < kMaxAttackTokens) {
        // Grant tokens to closest player-targeting hostiles
        for (int pass = active_tokens; pass < kMaxAttackTokens; ++pass) {
            int best_idx = -1;
            float best_d = 1e9f;
            for (size_t i = 0; i < actors_.size(); ++i) {
                const auto& e = actors_[i];
                if (!e.alive || !e.hostile || e.has_attack_token || e.target_actor_idx != -1) continue;
                if (e.ai_state == EnemyAIState::Exposed || e.ai_state == EnemyAIState::Staggered) continue;
                const float d = glm::length(glm::vec2(e.position.x - player_.feet_pos.x, e.position.z - player_.feet_pos.z));
                const float priority = e.is_boss ? d * 0.65f : d;
                if (priority < best_d) {
                    best_d = priority;
                    best_idx = static_cast<int>(i);
                }
            }
            if (best_idx >= 0) {
                actors_[static_cast<size_t>(best_idx)].has_attack_token = true;
            }
        }
    }

    int enemies_on_player = 0;
    for (const auto& e : actors_) {
        if (e.alive && e.hostile && e.target_actor_idx == -1) ++enemies_on_player;
    }

    for (size_t idx = 0; idx < actors_.size(); ++idx) {
        auto& a = actors_[idx];
        if (!a.alive) continue;

        a.hit_flash_timer = std::max(0.0f, a.hit_flash_timer - dt);
        a.attack_cooldown = std::max(0.0f, a.attack_cooldown - dt);
        a.boss_nova_cooldown = std::max(0.0f, a.boss_nova_cooldown - dt);
        a.attack_anim = std::max(0.0f, a.attack_anim - dt * 3.2f);
        a.aggro_player_bias = std::max(0.0f, a.aggro_player_bias - dt * 0.45f);
        a.velocity *= std::exp(-8.5f * dt);

        // Posture natural decay when not recently struck
        if (a.posture_decay_delay > 0.0f) {
            a.posture_decay_delay = std::max(0.0f, a.posture_decay_delay - dt);
        } else if (a.ai_state != EnemyAIState::Exposed && a.posture > 0.0f) {
            a.posture = std::max(0.0f, a.posture - 14.0f * dt);
        }

        // Guard timer decay
        if (a.block_timer > 0.0f) {
            a.block_timer = std::max(0.0f, a.block_timer - dt);
            if (a.block_timer <= 0.0f) a.blocking = false;
        }

        const glm::vec3 prev_pos = a.position;

        if (!a.hostile) {
            // === ACTIVE ALLY COMBAT AI ===
            int best_enemy = -1;
            float best_dist = 1e9f;
            for (size_t j = 0; j < actors_.size(); ++j) {
                const auto& e = actors_[j];
                if (!e.alive || !e.hostile) continue;
                const float d = glm::length(glm::vec2(e.position.x - a.position.x, e.position.z - a.position.z));
                if (d < best_dist) {
                    best_dist = d;
                    best_enemy = static_cast<int>(j);
                }
            }

            if (best_enemy >= 0) {
                auto& target = actors_[static_cast<size_t>(best_enemy)];
                const glm::vec3 to_t = target.position - a.position;
                const float d = glm::length(glm::vec2(to_t.x, to_t.z));
                const float desired_yaw = std::atan2(to_t.x, to_t.z);
                const bool yaw_locked = (a.ai_state == EnemyAIState::ActiveSwing) ||
                                        (a.ai_state == EnemyAIState::Windup && a.state_timer < a.state_duration * 0.35f);
                if (!yaw_locked) {
                    a.facing_yaw += wrap_angle(desired_yaw - a.facing_yaw) * (1.0f - std::exp(-9.0f * dt));
                }

                if (a.ai_state == EnemyAIState::Staggered) {
                    a.state_timer -= dt;
                    if (a.state_timer <= 0.0f) a.ai_state = EnemyAIState::Chase;
                } else if (a.is_ranged) {
                    const glm::vec3 dir = (d > 1e-3f) ? glm::normalize(glm::vec3(to_t.x, 0.0f, to_t.z)) : glm::vec3(0.0f, 0.0f, -1.0f);
                    if (d < 4.4f) {
                        a.position -= dir * (a.move_speed * 0.85f * dt);
                    } else if (d > a.attack_range) {
                        a.position += dir * (a.move_speed * dt);
                    }
                    if (d <= 14.0f && a.attack_cooldown <= 0.0f) {
                        fire_actor_spell(a, target.position, false);
                        a.attack_cooldown = 3.40f;
                        a.attack_anim = 1.0f;
                        target.aggro_player_bias = std::max(0.0f, target.aggro_player_bias - 1.5f);
                    }
                } else {
                    if (a.ai_state == EnemyAIState::Windup) {
                        a.state_timer -= dt;
                        if (a.state_timer <= 0.0f) {
                            a.ai_state = EnemyAIState::ActiveSwing;
                            a.state_duration = 0.22f;
                            a.state_timer = 0.22f;
                            a.did_attack_hit = false;
                        }
                    } else if (a.ai_state == EnemyAIState::ActiveSwing) {
                        a.state_timer -= dt;
                        const float swing_u = std::clamp(1.0f - a.state_timer / std::max(a.state_duration, 0.01f), 0.0f, 1.0f);
                        if (!a.did_attack_hit && swing_u >= 0.22f && swing_u <= 0.82f && target.alive) {
                            glm::vec3 blade_a = a.anim_blend.initialized ? a.anim_blend.world_hand_r : (a.position + glm::vec3(0.0f, 1.1f, 0.0f));
                            glm::vec3 blade_dir = a.anim_blend.initialized
                                ? (a.anim_blend.world_weapon_tip_r - a.anim_blend.world_hand_r)
                                : glm::vec3(std::sin(a.facing_yaw), 0.0f, std::cos(a.facing_yaw));
                            const float blen = glm::length(blade_dir);
                            blade_dir = (blen > 1e-4f) ? (blade_dir / blen) : glm::vec3(std::sin(a.facing_yaw), 0.0f, std::cos(a.facing_yaw));
                            const glm::vec3 blade_b = blade_a + blade_dir * (a.attack_range * 0.85f);
                            glm::vec3 c1{}, c2{};
                            const float hit_d = segment_segment_closest(
                                blade_a, blade_b,
                                target.position + glm::vec3(0.0f, 0.25f, 0.0f),
                                target.position + glm::vec3(0.0f, 1.55f, 0.0f),
                                c1, c2
                            );
                            if (hit_d <= 0.62f && !segment_blocked_by_world(blade_a, c2)) {
                                const glm::vec3 knock = (d > 1e-3f) ? glm::normalize(glm::vec3(to_t.x, 0.0f, to_t.z)) : glm::vec3(0.0f, 0.0f, -1.0f);
                                damage_actor(target, a.attack_damage, knock, 4.2f, false, false, 8.0f, false);
                                pending_vfx_.push_back({c2, WarrenSpellPreset::BlueFireGas, 0.42f});
                                target.aggro_player_bias = std::max(0.0f, target.aggro_player_bias - 2.0f);
                                a.did_attack_hit = true;
                            }
                        }
                        if (a.state_timer <= 0.0f) {
                            a.ai_state = EnemyAIState::Recover;
                            a.state_duration = 0.72f;
                            a.state_timer = 0.72f;
                        }
                    } else if (a.ai_state == EnemyAIState::Recover) {
                        a.state_timer -= dt;
                        if (a.state_timer <= 0.0f) a.ai_state = EnemyAIState::Chase;
                    } else if (d <= a.attack_range) {
                        a.ai_state = EnemyAIState::Windup;
                        a.state_duration = 0.42f;
                        a.state_timer = 0.42f;
                        a.did_attack_hit = false;
                    } else {
                        const glm::vec3 dir = (d > 1e-3f) ? glm::normalize(glm::vec3(to_t.x, 0.0f, to_t.z)) : glm::vec3(0.0f, 0.0f, -1.0f);
                        a.position += dir * (a.move_speed * dt);
                        a.ai_state = EnemyAIState::Chase;
                    }
                }
            } else {
                const glm::vec3 escort = player_.feet_pos + (a.is_ranged ? glm::vec3(-3.0f, 0.0f, 1.8f) : glm::vec3(3.0f, 0.0f, 1.5f));
                const glm::vec3 to_e = escort - a.position;
                const float de = glm::length(glm::vec2(to_e.x, to_e.z));
                if (de > 1.4f) {
                    const glm::vec3 dir = glm::normalize(glm::vec3(to_e.x, 0.0f, to_e.z));
                    a.position += dir * (a.move_speed * 0.8f * dt);
                    a.facing_yaw += wrap_angle(std::atan2(dir.x, dir.z) - a.facing_yaw) * (1.0f - std::exp(-7.0f * dt));
                }
                a.ai_state = EnemyAIState::Idle;
            }
        } else {
            // === PHASE 6A HOSTILE AI: ARCHETYPES + ATTACK TOKENS + GUARD/STRAFE + EXPOSED ===
            if (a.ai_state == EnemyAIState::Exposed) {
                a.state_timer -= dt;
                a.blocking = false;
                if (a.state_timer <= 0.0f) {
                    a.posture = 0.0f;
                    a.ai_state = EnemyAIState::Chase;
                }
            } else {
                int chosen_target = -1;
                float best_score = 1e9f;

                if (player_.alive) {
                    const float dp = glm::length(glm::vec2(player_.feet_pos.x - a.position.x, player_.feet_pos.z - a.position.z));
                    const float dogpile_penalty = (enemies_on_player >= 2 && a.target_actor_idx != -1) ? 4.8f : 0.0f;
                    best_score = dp - a.aggro_player_bias + dogpile_penalty;
                    chosen_target = -1;
                }
                for (size_t j = 0; j < actors_.size(); ++j) {
                    const auto& ally = actors_[j];
                    if (!ally.alive || ally.hostile) continue;
                    const float da = glm::length(glm::vec2(ally.position.x - a.position.x, ally.position.z - a.position.z));
                    const float ally_score = da - (ally.is_ranged ? 0.4f : 1.4f);
                    if (ally_score < best_score) {
                        best_score = ally_score;
                        chosen_target = static_cast<int>(j);
                    }
                }

                if (a.target_actor_idx != chosen_target) {
                    if (a.target_actor_idx == -1) enemies_on_player = std::max(0, enemies_on_player - 1);
                    if (chosen_target == -1) ++enemies_on_player;
                    a.target_actor_idx = chosen_target;
                }

                const bool target_is_player = (chosen_target < 0);
                const glm::vec3 target_pos = target_is_player
                    ? player_.feet_pos
                    : actors_[static_cast<size_t>(chosen_target)].position;
                const bool target_alive = target_is_player
                    ? player_.alive
                    : actors_[static_cast<size_t>(chosen_target)].alive;

                const glm::vec3 to_target = target_pos - a.position;
                const float horiz_dist = glm::length(glm::vec2(to_target.x, to_target.z));
                const float desired_yaw = std::atan2(to_target.x, to_target.z);

                if (a.ai_state != EnemyAIState::Idle) {
                    a.facing_yaw += wrap_angle(desired_yaw - a.facing_yaw) * (1.0f - std::exp(-8.5f * dt));
                }

                const bool allowed_to_attack = (!target_is_player) || a.has_attack_token;

                switch (a.ai_state) {
                    case EnemyAIState::Idle:
                        if (target_alive && horiz_dist <= a.aggro_range) {
                            a.ai_state = EnemyAIState::Chase;
                        }
                        break;

                    case EnemyAIState::Strafe:
                        if (!target_alive) {
                            a.ai_state = EnemyAIState::Idle;
                            break;
                        }
                        a.strafe_timer -= dt;
                        if (a.strafe_timer <= 0.0f) {
                            a.strafe_dir = -a.strafe_dir;
                            a.strafe_timer = 1.6f;
                        }
                        if (allowed_to_attack) {
                            a.ai_state = EnemyAIState::Chase;
                            a.blocking = false;
                            break;
                        }
                        if (horiz_dist > 1e-3f) {
                            const glm::vec3 dir = glm::normalize(glm::vec3(to_target.x, 0.0f, to_target.z));
                            const glm::vec3 tangent{-dir.z * a.strafe_dir, 0.0f, dir.x * a.strafe_dir};
                            float radial = 0.0f;
                            if (horiz_dist > 5.0f) radial = 0.85f;
                            else if (horiz_dist < 3.4f) radial = -0.65f;
                            a.position += (tangent * 0.72f + dir * radial) * (a.move_speed * 0.78f * dt);
                            if (a.archetype == EnemyArchetype::Duelist && !a.blocking) {
                                a.blocking = true;
                                a.block_timer = 1.4f;
                            }
                        }
                        break;

                    case EnemyAIState::Chase:
                        if (!target_alive) {
                            a.ai_state = EnemyAIState::Idle;
                            break;
                        }
                        if (!allowed_to_attack && horiz_dist <= 5.4f) {
                            a.ai_state = EnemyAIState::Strafe;
                            a.strafe_timer = 1.4f;
                            break;
                        }
                        if (a.archetype == EnemyArchetype::Sapper) {
                            // Sapper keeps mid-range and lobs Moranth bombs!
                            const glm::vec3 dir = (horiz_dist > 1e-3f) ? glm::normalize(glm::vec3(to_target.x, 0.0f, to_target.z)) : glm::vec3(0.0f, 0.0f, 1.0f);
                            if (horiz_dist < 5.5f) {
                                a.position -= dir * (a.move_speed * 0.75f * dt);
                            } else if (horiz_dist > 10.5f) {
                                a.position += dir * (a.move_speed * dt);
                            }
                            if (horiz_dist <= 12.5f && a.attack_cooldown <= 0.0f) {
                                a.ai_state = EnemyAIState::Windup;
                                a.state_timer = 0.72f;
                                a.attack_unblockable = true;
                                a.did_attack_hit = false;
                            }
                        } else if (a.archetype == EnemyArchetype::BossCommander && a.boss_phase >= 2 &&
                                   a.boss_nova_cooldown <= 0.0f && horiz_dist >= 3.0f && horiz_dist <= 9.5f) {
                            // Phase 2 Signature: Crimson Unblockable Shadow-Fire Nova Leap
                            a.blocking = false;
                            a.ai_state = EnemyAIState::Windup;
                            a.attack_unblockable = true;
                            a.boss_nova_attack = true;
                            a.state_timer = 0.95f;
                            a.did_attack_hit = false;
                            emit_sfx(CombatSfxId::BossRoar, 0.95f, &a.position);
                        } else if (horiz_dist <= a.attack_range) {
                            a.blocking = false;
                            a.ai_state = EnemyAIState::Windup;
                            a.boss_nova_attack = false;
                            a.attack_counter++;
                            // Boss Commander unleashes crimson unblockable heavy cleave every 3rd swing (every 2nd in Phase 2)!
                            const int unblock_mod = (a.boss_phase >= 2) ? 2 : 3;
                            const bool unblock = (a.archetype == EnemyArchetype::BossCommander) && ((a.attack_counter % unblock_mod) == 0);
                            a.attack_unblockable = unblock;
                            const float p2_speed = (a.boss_phase >= 2) ? 0.85f : 1.0f;
                            a.state_duration = (unblock ? 0.82f : 0.60f) * p2_speed;
                            a.state_timer = a.state_duration;
                            a.did_attack_hit = false;
                            if (a.archetype == EnemyArchetype::BossCommander && a.boss_phase >= 2 && !unblock && a.boss_flurry_remaining == 0) {
                                a.boss_flurry_remaining = 1;
                            }
                        } else if (horiz_dist > 1e-3f) {
                            const glm::vec3 dir = glm::normalize(glm::vec3(to_target.x, 0.0f, to_target.z));
                            a.position += dir * (a.move_speed * dt);
                            // Duelists advance with guard raised until entering strike distance
                            if (a.archetype == EnemyArchetype::Duelist && horiz_dist < 4.5f && !a.blocking) {
                                a.blocking = true;
                                a.block_timer = 1.2f;
                            }
                        }
                        break;

                    case EnemyAIState::Windup:
                        a.state_timer -= dt;
                        a.blocking = false;
                        if (a.state_timer <= 0.0f) {
                            if (a.boss_nova_attack) {
                                a.boss_nova_attack = false;
                                a.boss_nova_cooldown = 7.5f;
                                const glm::vec3 lunge = (horiz_dist > 1e-3f)
                                    ? glm::normalize(glm::vec3(to_target.x, 0.0f, to_target.z))
                                    : glm::vec3(0.0f, 0.0f, 1.0f);
                                a.position += lunge * std::min(3.6f, std::max(0.0f, horiz_dist - 1.6f));
                                detonate_explosion(a.position + glm::vec3(0.0f, 0.8f, 0.0f), 3.8f, a.attack_damage * 1.25f,
                                                   WarrenSpellPreset::TelasFirestorm, true, false, true);
                                a.attack_unblockable = false;
                                a.ai_state = EnemyAIState::Recover;
                                a.state_duration = 0.65f;
                                a.state_timer = 0.65f;
                            } else if (a.archetype == EnemyArchetype::Sapper) {
                                fire_actor_spell(a, target_pos, true);
                                a.attack_cooldown = 3.2f;
                                a.attack_unblockable = false;
                                a.ai_state = EnemyAIState::Recover;
                                a.state_duration = 0.55f;
                                a.state_timer = 0.55f;
                            } else {
                                // Transition into visible 3D ActiveSwing arc (weapon sweeps physically across space!)
                                a.ai_state = EnemyAIState::ActiveSwing;
                                a.state_duration = a.attack_unblockable ? 0.26f : 0.22f;
                                a.state_timer = a.state_duration;
                                a.did_attack_hit = false;
                                emit_sfx(a.attack_unblockable ? CombatSfxId::HeavyCleave : CombatSfxId::SwordSwing, 0.78f, &a.position);
                            }
                        }
                        break;

                    case EnemyAIState::ActiveSwing: {
                        a.state_timer -= dt;
                        a.blocking = false;
                        const float swing_u = std::clamp(1.0f - a.state_timer / std::max(a.state_duration, 0.01f), 0.0f, 1.0f);
                        // Small forward lunge momentum on strike commitment
                        const glm::vec3 swing_fwd(std::sin(a.facing_yaw), 0.0f, std::cos(a.facing_yaw));
                        a.position += swing_fwd * (1.85f * dt * (1.0f - swing_u));

                        // True 3D swept weapon blade vs target body capsule hit detection (can be physically dodged/sidestepped!)
                        if (!a.did_attack_hit && target_alive && swing_u >= 0.18f && swing_u <= 0.84f) {
                            const float weapon_len = a.is_boss ? 2.15f : 1.55f;
                            glm::vec3 blade_a{}, blade_b{};
                            if (a.anim_blend.initialized) {
                                blade_a = a.anim_blend.world_hand_r;
                                glm::vec3 bdir = a.anim_blend.world_weapon_tip_r - a.anim_blend.world_hand_r;
                                const float bl = glm::length(bdir);
                                bdir = (bl > 1e-4f) ? (bdir / bl) : swing_fwd;
                                blade_b = blade_a + bdir * weapon_len;
                            } else {
                                const float arc = glm::mix(-0.95f, 0.95f, swing_u);
                                const glm::vec3 bdir(std::sin(a.facing_yaw + arc), 0.0f, std::cos(a.facing_yaw + arc));
                                blade_a = a.position + glm::vec3(0.0f, 1.15f, 0.0f);
                                blade_b = blade_a + bdir * weapon_len;
                            }

                            const glm::vec3 cap_a = target_pos + glm::vec3(0.0f, 0.22f, 0.0f);
                            const glm::vec3 cap_b = target_pos + glm::vec3(0.0f, 1.65f, 0.0f);
                            glm::vec3 c1{}, c2{};
                            const float hit_dist = segment_segment_closest(blade_a, blade_b, cap_a, cap_b, c1, c2);
                            const float hit_thresh = a.is_boss ? 0.62f : 0.48f;
                            // Also require target to be generally in front hemisphere of the committed swing
                            const glm::vec2 to_t_xz(target_pos.x - a.position.x, target_pos.z - a.position.z);
                            const float front_dot = (glm::length(to_t_xz) > 0.05f)
                                ? glm::dot(glm::normalize(to_t_xz), glm::vec2(swing_fwd.x, swing_fwd.z))
                                : 1.0f;

                            if (hit_dist <= hit_thresh && front_dot > -0.10f && !segment_blocked_by_world(blade_a, c2)) {
                                const float strike_dmg = a.attack_unblockable ? (a.attack_damage * 1.35f) : a.attack_damage;
                                if (target_is_player) {
                                    damage_player(strike_dmg, a.position, &a, a.attack_unblockable);
                                } else {
                                    auto& ally = actors_[static_cast<size_t>(chosen_target)];
                                    const glm::vec3 knock = (horiz_dist > 1e-3f)
                                        ? glm::normalize(glm::vec3(to_target.x, 0.0f, to_target.z))
                                        : swing_fwd;
                                    damage_actor(ally, strike_dmg * 1.15f, knock, 3.2f, false, false, 0.0f, true);
                                }
                                a.did_attack_hit = true;
                            }
                        }

                        if (a.state_timer <= 0.0f) {
                            a.attack_unblockable = false;
                            if (a.boss_flurry_remaining > 0 && target_alive && horiz_dist <= a.attack_range + 1.2f) {
                                a.boss_flurry_remaining--;
                                a.ai_state = EnemyAIState::Windup;
                                a.attack_unblockable = false;
                                a.state_duration = 0.42f;
                                a.state_timer = 0.42f;
                                a.did_attack_hit = false;
                            } else {
                                a.boss_flurry_remaining = 0;
                                a.ai_state = EnemyAIState::Recover;
                                a.state_duration = (a.boss_phase >= 2) ? 0.54f : 0.68f;
                                a.state_timer = a.state_duration;
                            }
                        }
                        break;
                    }

                    case EnemyAIState::Recover:
                    case EnemyAIState::Staggered:
                        a.state_timer -= dt;
                        if (a.state_timer <= 0.0f) {
                            // Duelists briefly raise guard after recovering
                            if (a.archetype == EnemyArchetype::Duelist) {
                                a.blocking = true;
                                a.block_timer = 1.3f;
                            }
                            a.ai_state = allowed_to_attack ? EnemyAIState::Chase : EnemyAIState::Strafe;
                        }
                        break;

                    case EnemyAIState::Dead:
                    default:
                        break;
                }
            }
        }

        // Apply knockback
        a.position.x += a.velocity.x * dt;
        a.position.z += a.velocity.z * dt;

        // Hard actor-to-player collision separation
        const float min_player_sep = a.hostile ? 1.28f : 1.05f;
        const glm::vec2 from_p(a.position.x - player_.feet_pos.x, a.position.z - player_.feet_pos.z);
        const float dp = glm::length(from_p);
        if (dp < min_player_sep) {
            const glm::vec2 push_dir = (dp > 1e-3f) ? (from_p / dp) : glm::vec2(0.0f, -1.0f);
            a.position.x = player_.feet_pos.x + push_dir.x * min_player_sep;
            a.position.z = player_.feet_pos.z + push_dir.y * min_player_sep;
        }

        // Soft actor-to-actor separation
        constexpr float kMinActorSep = 1.05f;
        for (size_t j = 0; j < actors_.size(); ++j) {
            if (j == idx || !actors_[j].alive) continue;
            const glm::vec2 sep(a.position.x - actors_[j].position.x, a.position.z - actors_[j].position.z);
            const float ds = glm::length(sep);
            if (ds < kMinActorSep && ds > 1e-3f) {
                const float push = (kMinActorSep - ds) * 0.5f;
                a.position.x += (sep.x / ds) * push;
                a.position.z += (sep.y / ds) * push;
            }
        }

        resolve_circle_world_collision(a.position, &a.velocity, 0.42f, 1.80f);
        a.position.y = support_height_at(a.position.x, a.position.z, a.position.y, 0.35f);

        const float moved = glm::length(glm::vec2(a.position.x - prev_pos.x, a.position.z - prev_pos.z));
        if (moved > 0.002f) {
            a.anim_phase += moved * 3.4f;
        }
    }
}

void FirstPersonCombat::update_skinning(float dt, float elapsed, SkinningUBO& skin_ubo) {
    const glm::mat4 hidden = glm::scale(glm::translate(glm::mat4(1.0f), {0.0f, -45.0f, 0.0f}), glm::vec3(0.001f));

    // Actors & HP bars [64..111]
    for (uint32_t i = 0; i < kMaxActorSlots; ++i) {
        skin_ubo.joint_matrices[kJointBase + i] = hidden;
        skin_ubo.joint_matrices[kHpBarJointBase + i] = hidden;
    }

    for (auto& a : actors_) {
        const bool has_live_skel = (a.skel_index >= 0 &&
                                    static_cast<size_t>(a.skel_index) < actor_skeletons_.size() &&
                                    a.skel_bone_count > 0);
        if (!a.alive) {
            if (has_live_skel) {
                for (uint32_t b = 0; b < a.skel_bone_count && (a.skel_bone_offset + b) < kMaxSkinJoints; ++b) {
                    skin_ubo.joint_matrices[a.skel_bone_offset + b] = hidden;
                }
            }
            continue;
        }

        const float idle_breath = 0.016f * std::sin(elapsed * 2.6f + static_cast<float>(a.body_joint));
        glm::mat4 m(1.0f);
        if (has_live_skel) {
            // Skinned glTF actor: drive true multi-bone skeletal animation in [0..63] pool
            m = glm::translate(glm::mat4(1.0f), a.position);
            m = glm::rotate(m, a.facing_yaw, glm::vec3(0.0f, 1.0f, 0.0f));
            if (a.ai_state == EnemyAIState::Staggered) {
                m = glm::rotate(m, 0.22f, glm::vec3(1.0f, 0.0f, 0.0f));
            }
            if (a.is_boss && !loaded_boss_glb_) {
                m = glm::scale(m, glm::vec3(1.36f, 1.36f, 1.36f));
            }
            if (a.hit_flash_timer > 0.0f) {
                m = glm::scale(m, glm::vec3(1.05f, 0.96f, 1.05f));
            }

            const auto& tmpl = actor_skeletons_[static_cast<size_t>(a.skel_index)];
            if (tmpl.skeleton.is_procedural_humanoid_22) {
                Humanoid22PoseInput pose{};
                pose.time_sec = elapsed;
                pose.dt = dt;
                pose.move_phase = a.anim_phase;
                pose.move_blend = (a.ai_state == EnemyAIState::Chase) ? 1.0f
                                : ((a.ai_state == EnemyAIState::Strafe) ? 0.75f : 0.0f);
                pose.strafe_dir = (a.ai_state == EnemyAIState::Strafe) ? a.strafe_dir : 0.0f;
                pose.windup_alpha = (a.ai_state == EnemyAIState::Windup)
                                  ? std::clamp(1.0f - a.state_timer / std::max(a.state_duration, 0.15f), 0.05f, 1.0f)
                                  : 0.0f;
                pose.active_swing_u = (a.ai_state == EnemyAIState::ActiveSwing)
                                    ? std::clamp(1.0f - a.state_timer / std::max(a.state_duration, 0.05f), 0.0f, 1.0f)
                                    : -1.0f;
                pose.recover_alpha = (a.ai_state == EnemyAIState::Recover)
                                   ? std::clamp(a.state_timer / std::max(a.state_duration, 0.15f), 0.0f, 1.0f)
                                   : 0.0f;
                pose.block_alpha = a.blocking ? 1.0f : 0.0f;
                pose.stagger_alpha = (a.ai_state == EnemyAIState::Staggered) ? 1.0f : 0.0f;
                pose.exposed_alpha = (a.ai_state == EnemyAIState::Exposed) ? 1.0f : 0.0f;
                pose.hit_flinch = std::clamp(a.hit_flash_timer * 5.0f, 0.0f, 1.0f);
                pose.is_ranged = a.is_ranged;
                pose.is_boss = a.is_boss;
                pose.unblockable = a.attack_unblockable;
                pose.phase_offset = static_cast<float>(a.body_joint) * 0.73f;
                tmpl.skeleton.evaluate_humanoid_22(pose, skin_ubo, a.skel_bone_offset, a.skel_bone_count, m, &a.anim_blend);
            } else {
                size_t clip_idx = tmpl.idle_clip;
                float anim_time = elapsed + static_cast<float>(a.body_joint) * 0.37f;
                if (a.ai_state == EnemyAIState::Windup || a.attack_anim > 0.1f) {
                    clip_idx = tmpl.attack_clip;
                    anim_time = elapsed * 1.35f;
                } else if (a.ai_state == EnemyAIState::Chase) {
                    clip_idx = tmpl.move_clip;
                    anim_time = a.anim_phase * 0.35f + elapsed * 0.35f;
                }
                tmpl.skeleton.evaluate_into(anim_time, skin_ubo, a.skel_bone_offset, a.skel_bone_count, m, clip_idx);
            }
        } else {
            // Rigid fallback / static glTF actor: organic stride bounce & shoulder sway
            const float stride_bob = std::abs(std::sin(a.anim_phase)) * 0.068f;
            const float stride_roll = std::sin(a.anim_phase) * 0.055f;
            const float slash_twist = a.attack_anim * 0.55f;

            m = glm::translate(glm::mat4(1.0f), a.position + glm::vec3(0.0f, stride_bob + idle_breath, 0.0f));
            m = glm::rotate(m, a.facing_yaw + slash_twist, glm::vec3(0.0f, 1.0f, 0.0f));
            m = glm::rotate(m, stride_roll, glm::vec3(0.0f, 0.0f, 1.0f));
            if (a.ai_state == EnemyAIState::Windup) {
                m = glm::rotate(m, -0.24f, glm::vec3(1.0f, 0.0f, 0.0f));
            } else if (a.ai_state == EnemyAIState::Exposed) {
                // Kneeling / slumped posture-broken pose (Riposte target)
                m = glm::translate(m, glm::vec3(0.0f, -0.26f, 0.0f));
                m = glm::rotate(m, 0.48f, glm::vec3(1.0f, 0.0f, 0.0f));
            } else if (a.ai_state == EnemyAIState::Staggered) {
                m = glm::rotate(m, 0.28f, glm::vec3(1.0f, 0.0f, 0.0f));
            } else if (a.attack_anim > 0.05f) {
                m = glm::rotate(m, 0.22f * a.attack_anim, glm::vec3(1.0f, 0.0f, 0.0f));
            }
            if (a.is_boss && !loaded_boss_glb_) {
                m = glm::scale(m, glm::vec3(1.36f, 1.36f, 1.36f));
            }
            if (a.hit_flash_timer > 0.0f) {
                m = glm::scale(m, glm::vec3(1.06f, 0.95f, 1.06f));
            }
            skin_ubo.joint_matrices[a.body_joint] = m;
        }

        const float hp_ratio = std::clamp(a.hp / std::max(a.max_hp, 1.0f), 0.04f, 1.0f);
        const float bar_h = a.is_boss ? 2.52f : 1.98f;
        glm::mat4 hp_m = glm::translate(glm::mat4(1.0f), a.position + glm::vec3(0.0f, bar_h + idle_breath, 0.0f));
        hp_m = glm::rotate(hp_m, std::atan2(player_.feet_pos.x - a.position.x, player_.feet_pos.z - a.position.z), glm::vec3(0.0f, 1.0f, 0.0f));
        hp_m = glm::scale(hp_m, glm::vec3(hp_ratio, 1.0f, 1.0f));
        skin_ubo.joint_matrices[a.hp_joint] = hp_m;
    }

    // Camera-attached First-Person Weapon Viewmodel [112] with smooth cubic-eased slash & block interpolation
    const glm::vec3 eye = eye_position();
    const glm::vec3 fwd = look_forward();
    const glm::mat4 cam_world = glm::inverse(glm::lookAt(eye, eye + fwd, glm::vec3(0.0f, 1.0f, 0.0f)));

    auto smooth01 = [](float x) {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    };

    float swing_yaw = 0.0f, swing_pitch = 0.0f, swing_roll = 0.0f;
    glm::vec3 vm_offset = loaded_weapon_glb_ ? glm::vec3(0.35f, -0.34f, -0.58f) : glm::vec3(0.34f, -0.25f, -0.44f);
    vm_offset.y += std::sin(player_.walk_bob_phase) * 0.015f;
    vm_offset.x += std::cos(player_.walk_bob_phase * 0.5f) * 0.008f;

    if (player_.active_slot != WeaponSlot::Blade && player_.block_alpha < 0.05f) {
        vm_offset.y -= 0.14f;
        swing_pitch -= 0.32f;
    }

    // Heavy attack wind-up charge pull-back while holding LMB
    if (player_.charging_heavy && player_.heavy_charge > 0.02f) {
        const float ch = smooth01(player_.heavy_charge);
        vm_offset.x += 0.14f * ch;
        vm_offset.y += 0.18f * ch;
        vm_offset.z += 0.10f * ch;
        swing_yaw -= 0.45f * ch;
        swing_pitch += 0.78f * ch;
        swing_roll -= 0.35f * ch;
    }

    if (player_.melee_phase != MeleePhase::Ready) {
        const float u = smooth01(1.0f - player_.melee_timer / std::max(player_.melee_duration, 0.01f));
        const float dir = (player_.attack_kind == MeleeAttackKind::Light2) ? -1.0f : 1.0f;
        const bool overhead = (player_.attack_kind == MeleeAttackKind::Light3 ||
                               player_.attack_kind == MeleeAttackKind::Heavy ||
                               player_.attack_kind == MeleeAttackKind::Riposte);
        if (player_.melee_phase == MeleePhase::Windup) {
            swing_yaw   = glm::mix(0.0f, overhead ? -0.18f : -0.78f * dir, u);
            swing_pitch = glm::mix(0.0f, overhead ? 0.72f : 0.44f, u);
            swing_roll  = glm::mix(0.0f, overhead ? 0.0f : -0.45f * dir, u);
            vm_offset.x += glm::mix(0.0f, 0.08f * dir, u);
            vm_offset.y += glm::mix(0.0f, overhead ? 0.16f : 0.06f, u);
        } else if (player_.melee_phase == MeleePhase::Active) {
            swing_yaw   = glm::mix(overhead ? -0.18f : -0.78f * dir, overhead ? 0.22f : 1.05f * dir, u);
            swing_pitch = glm::mix(overhead ? 0.72f : 0.44f, overhead ? -0.68f : -0.34f, u);
            swing_roll  = glm::mix(overhead ? 0.0f : -0.45f * dir, overhead ? 0.15f : 0.65f * dir, u);
            vm_offset.x += glm::mix(0.08f * dir, -0.22f * dir, u);
            vm_offset.z -= std::sin(u * 3.14159265f) * 0.20f;
        } else {
            swing_yaw   = glm::mix(overhead ? 0.22f : 1.05f * dir, 0.0f, u);
            swing_pitch = glm::mix(overhead ? -0.68f : -0.34f, 0.0f, u);
            swing_roll  = glm::mix(overhead ? 0.15f : 0.65f * dir, 0.0f, u);
            vm_offset.x += glm::mix(-0.22f * dir, 0.0f, u);
        }
    }

    if (player_.block_alpha > 0.001f) {
        const float b = smooth01(player_.block_alpha);
        vm_offset   = glm::mix(vm_offset, glm::vec3(0.04f, -0.12f, -0.42f), b);
        swing_yaw   = glm::mix(swing_yaw, 1.02f, b);
        swing_pitch = glm::mix(swing_pitch, 0.12f, b);
        swing_roll  = glm::mix(swing_roll, 0.88f, b);
    }

    glm::mat4 vm = cam_world * glm::translate(glm::mat4(1.0f), vm_offset);
    vm = glm::rotate(vm, swing_yaw + (loaded_weapon_glb_ ? 0.28f : 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    vm = glm::rotate(vm, swing_pitch + (loaded_weapon_glb_ ? -0.68f : 0.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    vm = glm::rotate(vm, swing_roll + (loaded_weapon_glb_ ? 0.14f : 0.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    skin_ubo.joint_matrices[kWeaponViewmodelJoint] = vm;

    // Left-hand Obsidian Warren Talisman [113] — hidden while wielding Blade; subtly raised when casting spells
    const bool spell_active = (player_.active_slot != WeaponSlot::Blade) || (player_.cast_recoil > 0.05f);
    if (!spell_active) {
        skin_ubo.joint_matrices[kOffhandFocusJoint] = hidden;
    } else {
        glm::vec3 oh_offset{-0.32f, -0.24f + 0.012f * std::sin(elapsed * 3.8f), -0.54f};
        oh_offset.z -= player_.cast_recoil * 0.16f;
        oh_offset.y += player_.cast_recoil * 0.04f;

        const float crystal_scale = 0.88f + player_.cast_recoil * 0.28f;
        glm::mat4 oh = cam_world * glm::translate(glm::mat4(1.0f), oh_offset);
        oh = glm::rotate(oh, elapsed * 2.2f, glm::vec3(0.0f, 1.0f, 0.0f));
        oh = glm::scale(oh, glm::vec3(crystal_scale));
        skin_ubo.joint_matrices[kOffhandFocusJoint] = oh;
    }

    // Flying projectiles [114..121]
    for (const auto& p : projectiles_) {
        if (!p.active) {
            skin_ubo.joint_matrices[p.joint_idx] = hidden;
            continue;
        }
        glm::mat4 pm = glm::translate(glm::mat4(1.0f), p.position);
        pm = glm::rotate(pm, elapsed * 6.5f, glm::vec3(1.0f, 1.0f, 0.0f));
        pm = glm::scale(pm, glm::vec3(p.is_bomb ? 1.25f : 1.05f));
        skin_ubo.joint_matrices[p.joint_idx] = pm;
    }

    // Impact ring [122]
    if (impact_ring_timer_ > 0.0f) {
        const float t = 1.0f - (impact_ring_timer_ / 0.42f);
        const float s = 0.4f + t * impact_ring_radius_;
        glm::mat4 rm = glm::translate(glm::mat4(1.0f), last_impact_pos_);
        rm = glm::scale(rm, glm::vec3(s, 1.0f, s));
        skin_ubo.joint_matrices[kImpactRingJoint] = rm;
    } else {
        skin_ubo.joint_matrices[kImpactRingJoint] = hidden;
    }

    // Phase 7C: LootDrop rotating crystalline beacons [251..255]
    for (const auto& l : loot_drops_) {
        if (l.joint_idx >= kMaxSkinJoints) continue;
        if (l.active) {
            const float bob = 0.14f * std::sin(elapsed * 3.8f + l.bob_phase);
            glm::mat4 lm = glm::translate(glm::mat4(1.0f), l.position + glm::vec3(0.0f, bob, 0.0f));
            lm = glm::rotate(lm, elapsed * 2.1f + l.bob_phase, glm::vec3(0.0f, 1.0f, 0.0f));
            const float sc = (l.item.rarity == RelicRarity::Ascendant) ? 1.35f :
                             (l.item.rarity == RelicRarity::Rare)      ? 1.12f : 0.90f;
            lm = glm::scale(lm, glm::vec3(sc));
            skin_ubo.joint_matrices[l.joint_idx] = lm;
        } else {
            skin_ubo.joint_matrices[l.joint_idx] = hidden;
        }
    }
}

void FirstPersonCombat::update(float dt, float elapsed, const PlayerInputState& input, SkinningUBO& skin_ubo) {
    const float clamped_dt = std::clamp(dt, 0.0f, 0.05f);

    player_.damage_flash = std::max(0.0f, player_.damage_flash - clamped_dt * 1.6f);
    player_.parry_flash = std::max(0.0f, player_.parry_flash - clamped_dt * 2.4f);
    player_.cast_flash = std::max(0.0f, player_.cast_flash - clamped_dt * 2.8f);
    player_.hit_marker_timer = std::max(0.0f, player_.hit_marker_timer - clamped_dt);
    player_.hit_dir_alpha = std::max(0.0f, player_.hit_dir_alpha - clamped_dt * 1.45f);
    last_hit_focus_timer_ = std::max(0.0f, last_hit_focus_timer_ - clamped_dt);
    player_.camera_shake = std::max(0.0f, player_.camera_shake - clamped_dt * 2.4f);
    impact_ring_timer_ = std::max(0.0f, impact_ring_timer_ - clamped_dt);

    // Hitstop freeze frame for crunchy melee impact feel
    if (player_.hitstop_timer > 0.0f) {
        player_.hitstop_timer = std::max(0.0f, player_.hitstop_timer - clamped_dt);
        update_skinning(dt, elapsed, skin_ubo);
        return;
    }

    if (player_.alive) {
        resolve_player_movement(clamped_dt, input);
        resolve_player_combat(clamped_dt, input);
    }

    if (battle_phase_ == BattlePhase::Wave1_Skirmish ||
        battle_phase_ == BattlePhase::Wave2_Ambush ||
        battle_phase_ == BattlePhase::Wave3_Boss) {
        update_projectiles(clamped_dt);
        update_actors(clamped_dt);
    }
    update_quests_and_loot(clamped_dt);
    advance_battle_phase(clamped_dt);
    update_skinning(dt, elapsed, skin_ubo);
}

void FirstPersonCombat::append_dynamic_lights(DynamicLightGPU* lights, uint32_t& light_idx, uint32_t max_lights) const {
    for (const auto& p : projectiles_) {
        if (!p.active || light_idx >= max_lights) continue;
        glm::vec3 col = {0.15f, 0.82f, 1.00f};
        if (p.preset == WarrenSpellPreset::MeanasShadow) col = {0.62f, 0.16f, 1.00f};
        else if (p.preset == WarrenSpellPreset::TelasFirestorm) col = {1.00f, 0.36f, 0.08f};
        lights[light_idx].position_radius = {p.position, 10.0f};
        lights[light_idx].color_intensity = {col, 24.0f};
        light_idx++;
    }
    // Combat telegraph lights: Amber = Parriable windup, Crimson = Unblockable (Dodge!), Gold = Exposed (Riposte!)
    for (const auto& a : actors_) {
        if (!a.alive || !a.hostile || light_idx >= max_lights) continue;
        if (a.ai_state == EnemyAIState::Windup) {
            lights[light_idx].position_radius = {a.position + glm::vec3(0.0f, 1.35f, 0.0f), a.attack_unblockable ? 7.8f : 6.2f};
            lights[light_idx].color_intensity = a.attack_unblockable
                ? glm::vec4(1.00f, 0.08f, 0.08f, 42.0f)
                : glm::vec4(1.00f, 0.72f, 0.14f, 28.0f);
            light_idx++;
        } else if (a.ai_state == EnemyAIState::Exposed) {
            lights[light_idx].position_radius = {a.position + glm::vec3(0.0f, 1.15f, 0.0f), 6.0f};
            lights[light_idx].color_intensity = {1.00f, 0.88f, 0.24f, 32.0f};
            light_idx++;
        } else if (a.is_boss && a.boss_phase >= 2) {
            lights[light_idx].position_radius = {a.position + glm::vec3(0.0f, 1.45f, 0.0f), 7.5f};
            lights[light_idx].color_intensity = {0.78f, 0.14f, 0.96f, 22.0f};
            light_idx++;
        }
    }
    // Player active spell-focus or block-ward diegetic light so combat stance is immediately readable in 3D
    if (player_.alive && light_idx < max_lights) {
        const glm::vec3 hand_pos = eye_position() + look_forward() * 0.72f + glm::vec3(0.0f, -0.18f, 0.0f);
        if (player_.blocking || player_.parry_flash > 0.05f) {
            lights[light_idx].position_radius = {hand_pos, 5.5f};
            lights[light_idx].color_intensity = {1.00f, 0.84f, 0.28f, 12.0f + player_.parry_flash * 26.0f};
            light_idx++;
        } else if (player_.blade_infusion_timer > 0.0f) {
            lights[light_idx].position_radius = {hand_pos, 7.2f};
            lights[light_idx].color_intensity = {0.14f, 0.88f, 1.00f, 20.0f + player_.cast_flash * 18.0f};
            light_idx++;
        } else if (player_.active_slot != WeaponSlot::Blade || player_.cast_flash > 0.05f) {
            glm::vec3 scol = {0.65f, 0.22f, 1.00f};
            if (player_.active_slot == WeaponSlot::MoranthBomb) scol = {1.00f, 0.44f, 0.10f};
            else if (player_.active_slot == WeaponSlot::BlueFire) scol = {0.16f, 0.86f, 1.00f};
            lights[light_idx].position_radius = {hand_pos, 6.2f};
            lights[light_idx].color_intensity = {scol, 10.0f + player_.cast_flash * 22.0f};
            light_idx++;
        }
    }
}

bool FirstPersonCombat::enemy_windup_nearby() const {
    return enemy_windup_alert_level() > 0;
}

int FirstPersonCombat::enemy_windup_alert_level() const {
    int level = 0;
    for (const auto& a : actors_) {
        if (!a.alive || !a.hostile || a.ai_state != EnemyAIState::Windup) continue;
        const float d = glm::length(glm::vec2(a.position.x - player_.feet_pos.x, a.position.z - player_.feet_pos.z));
        const float alert_r = a.is_ranged ? 13.0f : (a.attack_range + 1.8f);
        if (d <= alert_r) {
            level = std::max(level, a.attack_unblockable ? 2 : 1);
        }
    }
    return level;
}

std::vector<RpgVfxEvent> FirstPersonCombat::consume_vfx_events() {
    std::vector<RpgVfxEvent> out;
    out.swap(pending_vfx_);
    return out;
}

std::vector<RpgSfxEvent> FirstPersonCombat::consume_sfx_events() {
    std::vector<RpgSfxEvent> out;
    out.swap(pending_sfx_);
    return out;
}

size_t FirstPersonCombat::alive_hostile_count() const {
    size_t n = 0;
    for (const auto& a : actors_) {
        if (a.alive && a.hostile) ++n;
    }
    return n;
}

size_t FirstPersonCombat::alive_ally_count() const {
    size_t n = 0;
    for (const auto& a : actors_) {
        if (a.alive && !a.hostile) ++n;
    }
    return n;
}

size_t FirstPersonCombat::skinned_actor_count() const {
    size_t n = 0;
    for (const auto& a : actors_) {
        if (a.skel_index >= 0) ++n;
    }
    return n;
}

size_t FirstPersonCombat::active_projectile_count() const {
    size_t n = 0;
    for (const auto& p : projectiles_) {
        if (p.active) ++n;
    }
    return n;
}

std::string FirstPersonCombat::weapon_name() const {
    switch (player_.active_slot) {
        case WeaponSlot::MeanasBolt:  return "Meanas Bolt";
        case WeaponSlot::MoranthBomb: return "Moranth Cusser";
        case WeaponSlot::BlueFire:    return "Blue-Fire Lance";
        case WeaponSlot::Blade:
        default:                      return "Darujhistan Blade";
    }
}

WarrenSpellPreset FirstPersonCombat::active_spell_preset() const {
    switch (player_.active_slot) {
        case WeaponSlot::MeanasBolt:  return WarrenSpellPreset::MeanasShadow;
        case WeaponSlot::MoranthBomb: return WarrenSpellPreset::TelasFirestorm;
        case WeaponSlot::BlueFire:
        case WeaponSlot::Blade:
        default:                      return WarrenSpellPreset::BlueFireGas;
    }
}

std::string FirstPersonCombat::phase_label() const {
    switch (battle_phase_) {
        case BattlePhase::Briefing:       return "BRIEFING";
        case BattlePhase::Wave1_Skirmish: return "WAVE 1/3";
        case BattlePhase::WaveTransition: return "INTERMISSION";
        case BattlePhase::Wave2_Ambush:   return "WAVE 2/3";
        case BattlePhase::Wave3_Boss:     return "BOSS 3/3";
        case BattlePhase::Victory:        return std::string("VICTORY [") + stats_.grade + "]";
        case BattlePhase::Defeat:         return "DEFEAT";
        default:                          return "UNKNOWN";
    }
}

std::string FirstPersonCombat::battle_summary_report() const {
    char buf[512];
    std::snprintf(
        buf,
        sizeof(buf),
        "========== BATTLE REPORT (%s) ==========\n"
        "  Time        : %.1f s\n"
        "  Kills       : %d\n"
        "  Parries     : %d  (Ripostes: %d | Guard Breaks: %d)\n"
        "  Dodges      : %d  (Spellblade Combos: %d)\n"
        "  Gas Chains  : %d  (Boss Phase 2: %s)\n"
        "  Damage Taken: %.0f\n"
        "  Grade       : %c\n"
        "==================================================",
        battle_phase_ == BattlePhase::Victory ? "VICTORY" : "DEFEAT",
        stats_.elapsed_seconds,
        stats_.kills,
        stats_.parries,
        stats_.ripostes,
        stats_.guard_breaks,
        stats_.dodges,
        stats_.spellblade_combos,
        stats_.gas_chains,
        stats_.boss_phase2_triggered ? "YES" : "NO",
        stats_.damage_taken,
        stats_.grade
    );
    return std::string(buf);
}

ZoneId FirstPersonCombat::zone_at(const glm::vec3& pos) {
    if (pos.z > kAlleyStartZ) return ZoneId::BlueFireAlley;
    if (pos.z < kCitadelRampStartZ) return ZoneId::BellTowerCitadel;
    return ZoneId::PhoenixCourtyard;
}

const char* FirstPersonCombat::zone_name(ZoneId z) {
    switch (z) {
        case ZoneId::BlueFireAlley:    return "Blue-Fire Alley";
        case ZoneId::BellTowerCitadel: return "Bell-Tower Citadel";
        case ZoneId::PhoenixCourtyard:
        default:                       return "Phoenix Courtyard";
    }
}

glm::vec3 FirstPersonCombat::zone_fog_color(ZoneId z) {
    switch (z) {
        case ZoneId::BlueFireAlley:    return {0.002f, 0.007f, 0.011f}; // Choking blue-ash alley mist
        case ZoneId::BellTowerCitadel: return {0.006f, 0.005f, 0.008f}; // Cold ash-charcoal spire haze
        case ZoneId::PhoenixCourtyard:
        default:                       return {0.002f, 0.0025f, 0.004f}; // Oppressive Dark Souls night fog
    }
}

float FirstPersonCombat::zone_fog_density(ZoneId z) {
    switch (z) {
        case ZoneId::BlueFireAlley:    return 0.044f;
        case ZoneId::BellTowerCitadel: return 0.026f;
        case ZoneId::PhoenixCourtyard:
        default:                       return 0.036f;
    }
}

glm::vec4 FirstPersonCombat::zone_sun_ambient(ZoneId z) {
    switch (z) {
        case ZoneId::BlueFireAlley:    return {0.22f, 0.30f, 0.44f, 0.009f};
        case ZoneId::BellTowerCitadel: return {0.34f, 0.32f, 0.42f, 0.013f};
        case ZoneId::PhoenixCourtyard:
        default:                       return {0.28f, 0.28f, 0.36f, 0.010f};
    }
}


void FirstPersonCombat::init_quests_and_relics() {
    base_max_hp_ = 140.0f;
    boss_defeated_ = false;
    equipped_relics_[static_cast<size_t>(RelicSlot::Blade)] = RelicItem{
        "Iron Scimitar", RelicSlot::Blade, RelicRarity::Common, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f
    };
    equipped_relics_[static_cast<size_t>(RelicSlot::Warren)] = RelicItem{
        "Dim Warren Focus", RelicSlot::Warren, RelicRarity::Common, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f
    };
    equipped_relics_[static_cast<size_t>(RelicSlot::Charm)] = RelicItem{
        "Worn Coin", RelicSlot::Charm, RelicRarity::Common, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f
    };
    apply_relic_max_hp();

    quests_.clear();
    quests_.push_back(RpgQuestState{RpgQuestId::GasChainAlley, "Ignite Blue-Fire Lamps", 0, 2, false, false});
    quests_.push_back(RpgQuestState{RpgQuestId::ReachCitadel,  "Ascend Bell-Tower Citadel", 0, 1, false, false});
    quests_.push_back(RpgQuestState{RpgQuestId::SlayCommander, "Defeat Claw Commander", 0, 1, false, false});
}

void FirstPersonCombat::apply_relic_max_hp() {
    const float prev_max = player_.max_hp;
    const float bonus = equipped_relics_[static_cast<size_t>(RelicSlot::Charm)].max_hp_bonus;
    player_.max_hp = base_max_hp_ + bonus;
    if (player_.max_hp > prev_max && player_.alive) {
        player_.hp = std::min(player_.max_hp, player_.hp + (player_.max_hp - prev_max));
    } else {
        player_.hp = std::min(player_.hp, player_.max_hp);
    }
}

float FirstPersonCombat::relic_damage_mult() const {
    float mult = 1.0f;
    for (const auto& r : equipped_relics_) mult += r.damage_mult_bonus;
    return mult;
}

float FirstPersonCombat::relic_posture_mult() const {
    float mult = 1.0f;
    for (const auto& r : equipped_relics_) mult += r.posture_mult_bonus;
    return mult;
}

float FirstPersonCombat::relic_stress_decay_bonus() const {
    float bonus = 0.0f;
    for (const auto& r : equipped_relics_) bonus += r.stress_decay_bonus;
    return bonus;
}

float FirstPersonCombat::relic_mana_regen_bonus() const {
    float bonus = 0.0f;
    for (const auto& r : equipped_relics_) bonus += r.mana_regen_bonus;
    return bonus;
}

float FirstPersonCombat::relic_lifesteal_on_kill() const {
    float bonus = 0.0f;
    for (const auto& r : equipped_relics_) bonus += r.lifesteal_on_kill;
    return bonus;
}

bool FirstPersonCombat::equip_relic_if_better(const RelicItem& item) {
    const size_t idx = static_cast<size_t>(item.slot);
    if (idx >= equipped_relics_.size()) return false;
    if (item.power_score() > equipped_relics_[idx].power_score()) {
        equipped_relics_[idx] = item;
        apply_relic_max_hp();
        last_event_msg_ = "[RELIC+] Equipped " + item.name;
        emit_sfx(CombatSfxId::ParryClang, 0.72f);
        return true;
    }
    return false;
}

void FirstPersonCombat::spawn_loot_drop(const glm::vec3& world_pos, const RelicItem& item) {
    size_t target = loot_drops_.size();
    for (size_t i = 0; i < loot_drops_.size(); ++i) {
        if (!loot_drops_[i].active) {
            target = i;
            break;
        }
    }
    if (target == loot_drops_.size()) {
        target = 0;
        for (size_t i = 1; i < loot_drops_.size(); ++i) {
            if (loot_drops_[i].life < loot_drops_[target].life) target = i;
        }
    }
    auto& d = loot_drops_[target];
    d.active = true;
    const float ground_y = support_height_at(world_pos.x, world_pos.z, world_pos.y + 0.5f, 0.25f);
    d.position = {world_pos.x, ground_y + 0.55f, world_pos.z};
    d.bob_phase = static_cast<float>(target) * 1.4f;
    d.life = 45.0f;
    d.item = item;
}

void FirstPersonCombat::on_quest_completed(RpgQuestState& q) {
    if (q.reward_claimed) return;
    q.reward_claimed = true;
    RelicItem reward{};
    if (q.id == RpgQuestId::GasChainAlley) {
        reward = RelicItem{"Cyan Siphon Core", RelicSlot::Warren, RelicRarity::Rare, 0.08f, 0.0f, 5.5f, 4.0f, 0.0f, 0.0f};
    } else if (q.id == RpgQuestId::ReachCitadel) {
        reward = RelicItem{"Citadel Tempered Edge", RelicSlot::Blade, RelicRarity::Rare, 0.18f, 0.20f, 0.0f, 0.0f, 0.0f, 0.0f};
    } else {
        reward = RelicItem{"Azath Sovereign Sigil", RelicSlot::Charm, RelicRarity::Ascendant, 0.12f, 0.10f, 3.0f, 2.5f, 40.0f, 14.0f};
    }
    (void)equip_relic_if_better(reward);
    pending_vfx_.push_back(RpgVfxEvent{player_.feet_pos + glm::vec3(0.0f, 1.2f, 0.0f), WarrenSpellPreset::BlueFireGas, 1.15f});
    last_event_msg_ = "[QUEST DONE] " + q.title + " -> " + reward.name;
    std::cout << "[RPG] " << last_event_msg_ << "\n";
}

void FirstPersonCombat::update_quests_and_loot(float dt) {
    for (auto& q : quests_) {
        if (q.completed) continue;
        if (q.id == RpgQuestId::GasChainAlley) {
            q.progress = std::min(q.required, stats_.gas_chains);
        } else if (q.id == RpgQuestId::ReachCitadel) {
            if (current_zone() == ZoneId::BellTowerCitadel) q.progress = q.required;
        } else if (q.id == RpgQuestId::SlayCommander) {
            if (boss_defeated_) {
                q.progress = q.required;
            }
        }
        if (q.progress >= q.required) {
            q.completed = true;
            on_quest_completed(q);
        }
    }

    for (auto& d : loot_drops_) {
        if (!d.active) continue;
        d.life -= dt;
        if (d.life <= 0.0f) {
            d.active = false;
            continue;
        }
        const float dist = glm::length(glm::vec2(player_.feet_pos.x - d.position.x,
                                                 player_.feet_pos.z - d.position.z));
        if (dist <= 2.2f && player_.alive) {
            d.active = false;
            const bool upgraded = equip_relic_if_better(d.item);
            if (!upgraded) {
                player_.mana = std::min(player_.max_mana, player_.mana + 18.0f);
                last_event_msg_ = "[LOOT] Salvaged " + d.item.name + " (+18 MP)";
            }
            pending_vfx_.push_back(RpgVfxEvent{d.position, WarrenSpellPreset::BlueFireGas, 0.75f});
        }
    }
}

std::string FirstPersonCombat::active_quest_hud() const {
    int done = 0;
    std::string active;
    for (const auto& q : quests_) {
        if (q.completed) {
            ++done;
        } else if (active.empty()) {
            active = q.title + " (" + std::to_string(q.progress) + "/" + std::to_string(q.required) + ")";
        }
    }
    if (!active.empty()) {
        return "Q:" + std::to_string(done) + "/" + std::to_string(quests_.size()) + " " + active;
    }
    return "Q:ALL " + std::to_string(done) + "/" + std::to_string(quests_.size());
}

std::string FirstPersonCombat::side_quest_ecs_summary() const {
    return Malazan::SideQuestSystem::get_active_quest_summary(state_);
}

std::string FirstPersonCombat::hud_status_line() const {
    char buf[288];
    std::snprintf(
        buf,
        sizeof(buf),
        "[%s | %s] HP %.0f/%.0f | STA %.0f | MP %.0f | %s | %s | E:%zu K:%d P:%d | %s",
        zone_name(current_zone()),
        phase_label().c_str(),
        player_.hp,
        player_.max_hp,
        player_.stamina,
        player_.mana,
        weapon_name().c_str(),
        active_quest_hud().c_str(),
        alive_hostile_count(),
        stats_.kills,
        stats_.parries,
        last_event_msg_.c_str()
    );
    return std::string(buf);
}

} // namespace malazan3d
