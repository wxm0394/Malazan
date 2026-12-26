#include "scene/ProceduralMesh.hpp"

#include <cmath>

namespace malazan3d {
namespace {

constexpr float kPi = 3.14159265358979323846f;

void append_box(
    MeshData& out,
    const glm::vec3& center,
    const glm::vec3& half_extents,
    const glm::vec4& color,
    const glm::vec4& mat_params
) {
    struct Face {
        glm::vec3 n;
        glm::vec3 u;
        glm::vec3 v;
    };
    const Face faces[6] = {
        {{ 0.0f,  0.0f,  1.0f}, { 1.0f,  0.0f,  0.0f}, { 0.0f,  1.0f,  0.0f}},
        {{ 0.0f,  0.0f, -1.0f}, {-1.0f,  0.0f,  0.0f}, { 0.0f,  1.0f,  0.0f}},
        {{ 1.0f,  0.0f,  0.0f}, { 0.0f,  0.0f, -1.0f}, { 0.0f,  1.0f,  0.0f}},
        {{-1.0f,  0.0f,  0.0f}, { 0.0f,  0.0f,  1.0f}, { 0.0f,  1.0f,  0.0f}},
        {{ 0.0f,  1.0f,  0.0f}, { 1.0f,  0.0f,  0.0f}, { 0.0f,  0.0f, -1.0f}},
        {{ 0.0f, -1.0f,  0.0f}, { 1.0f,  0.0f,  0.0f}, { 0.0f,  0.0f,  1.0f}}
    };

    for (const auto& f : faces) {
        const uint32_t base = static_cast<uint32_t>(out.vertices.size());
        const glm::vec3 c = center + f.n * glm::abs(glm::dot(f.n, half_extents));
        const glm::vec3 du = f.u * glm::abs(glm::dot(f.u, half_extents));
        const glm::vec3 dv = f.v * glm::abs(glm::dot(f.v, half_extents));

        const glm::vec3 p[4] = {
            c - du - dv,
            c + du - dv,
            c + du + dv,
            c - du + dv
        };
        const glm::vec2 uv[4] = {
            {0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f}
        };

        for (int i = 0; i < 4; ++i) {
            out.vertices.push_back(Vertex{
                .position = p[i],
                .normal = f.n,
                .uv = uv[i],
                .base_color = color,
                .material_params = mat_params
            });
        }
        out.indices.push_back(base + 0);
        out.indices.push_back(base + 1);
        out.indices.push_back(base + 2);
        out.indices.push_back(base + 0);
        out.indices.push_back(base + 2);
        out.indices.push_back(base + 3);
    }
}

void append_tapered_cylinder(
    MeshData& out,
    const glm::vec3& base_center,
    float radius_bottom,
    float radius_top,
    float height,
    uint32_t segments,
    const glm::vec4& color,
    const glm::vec4& mat_params
) {
    const uint32_t start_idx = static_cast<uint32_t>(out.vertices.size());
    const float slope = (radius_bottom - radius_top) / std::max(height, 1e-4f);
    for (uint32_t i = 0; i <= segments; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(segments);
        const float angle = t * 2.0f * kPi;
        const float cx = std::cos(angle);
        const float sz = std::sin(angle);
        const glm::vec3 n = glm::normalize(glm::vec3(cx, slope, sz));

        out.vertices.push_back(Vertex{
            .position = base_center + glm::vec3(cx * radius_bottom, 0.0f, sz * radius_bottom),
            .normal = n,
            .uv = {t * 2.0f, 0.0f},
            .base_color = color,
            .material_params = mat_params
        });
        out.vertices.push_back(Vertex{
            .position = base_center + glm::vec3(cx * radius_top, height, sz * radius_top),
            .normal = n,
            .uv = {t * 2.0f, height * 0.5f},
            .base_color = color,
            .material_params = mat_params
        });
    }

    for (uint32_t i = 0; i < segments; ++i) {
        const uint32_t a = start_idx + i * 2;
        const uint32_t b = a + 1;
        const uint32_t c = a + 2;
        const uint32_t d = a + 3;
        out.indices.push_back(a);
        out.indices.push_back(c);
        out.indices.push_back(d);
        out.indices.push_back(a);
        out.indices.push_back(d);
        out.indices.push_back(b);
    }

    if (radius_top > 0.005f) {
        const uint32_t cap_center = static_cast<uint32_t>(out.vertices.size());
        out.vertices.push_back(Vertex{
            .position = base_center + glm::vec3(0.0f, height, 0.0f),
            .normal = {0.0f, 1.0f, 0.0f},
            .uv = {0.5f, 0.5f},
            .base_color = color,
            .material_params = mat_params
        });
        for (uint32_t i = 0; i <= segments; ++i) {
            const float angle = (static_cast<float>(i) / static_cast<float>(segments)) * 2.0f * kPi;
            out.vertices.push_back(Vertex{
                .position = base_center + glm::vec3(std::cos(angle) * radius_top, height, std::sin(angle) * radius_top),
                .normal = {0.0f, 1.0f, 0.0f},
                .uv = {0.5f + 0.5f * std::cos(angle), 0.5f + 0.5f * std::sin(angle)},
                .base_color = color,
                .material_params = mat_params
            });
        }
        for (uint32_t i = 0; i < segments; ++i) {
            out.indices.push_back(cap_center);
            out.indices.push_back(cap_center + 1 + i + 1);
            out.indices.push_back(cap_center + 1 + i);
        }
    }
}

void append_cylinder(
    MeshData& out,
    const glm::vec3& base_center,
    float radius,
    float height,
    uint32_t segments,
    const glm::vec4& color,
    const glm::vec4& mat_params
) {
    append_tapered_cylinder(out, base_center, radius, radius, height, segments, color, mat_params);
}

void append_sphere(
    MeshData& out,
    const glm::vec3& center,
    float radius,
    uint32_t rings,
    uint32_t sectors,
    const glm::vec4& color,
    const glm::vec4& mat_params
) {
    const uint32_t base = static_cast<uint32_t>(out.vertices.size());
    for (uint32_t r = 0; r <= rings; ++r) {
        const float v = static_cast<float>(r) / static_cast<float>(rings);
        const float phi = v * kPi;
        for (uint32_t s = 0; s <= sectors; ++s) {
            const float u = static_cast<float>(s) / static_cast<float>(sectors);
            const float theta = u * 2.0f * kPi;
            const glm::vec3 n = glm::normalize(glm::vec3(
                std::sin(phi) * std::cos(theta),
                std::cos(phi),
                std::sin(phi) * std::sin(theta)
            ));
            out.vertices.push_back(Vertex{
                .position = center + n * radius,
                .normal = n,
                .uv = {u, v},
                .base_color = color,
                .material_params = mat_params
            });
        }
    }
    const uint32_t stride = sectors + 1;
    for (uint32_t r = 0; r < rings; ++r) {
        for (uint32_t s = 0; s < sectors; ++s) {
            const uint32_t i0 = base + r * stride + s;
            const uint32_t i1 = i0 + 1;
            const uint32_t i2 = i0 + stride;
            const uint32_t i3 = i2 + 1;
            out.indices.push_back(i0);
            out.indices.push_back(i2);
            out.indices.push_back(i1);
            out.indices.push_back(i1);
            out.indices.push_back(i2);
            out.indices.push_back(i3);
        }
    }
}

void append_ground_plaza(MeshData& out, float half_size, uint32_t divisions) {
    const uint32_t base = static_cast<uint32_t>(out.vertices.size());
    for (uint32_t z = 0; z <= divisions; ++z) {
        const float vz = static_cast<float>(z) / static_cast<float>(divisions);
        const float wz = (vz * 2.0f - 1.0f) * half_size;
        for (uint32_t x = 0; x <= divisions; ++x) {
            const float vx = static_cast<float>(x) / static_cast<float>(divisions);
            const float wx = (vx * 2.0f - 1.0f) * half_size;
            // Subtle worn flagstone undulation
            const float h = 0.014f * std::sin(wx * 1.35f) * std::cos(wz * 1.35f);
            out.vertices.push_back(Vertex{
                .position = {wx, h, wz},
                .normal = {0.0f, 1.0f, 0.0f},
                .uv = {wx * 0.5f, wz * 0.5f},
                .base_color = {0.08f, 0.09f, 0.11f, 1.0f},
                // Dark weathered wet basalt flagstones (material_tag = 1.0)
                .material_params = {0.48f, 0.04f, 0.0f, 1.0f}
            });
        }
    }
    const uint32_t stride = divisions + 1;
    for (uint32_t z = 0; z < divisions; ++z) {
        for (uint32_t x = 0; x < divisions; ++x) {
            const uint32_t i0 = base + z * stride + x;
            const uint32_t i1 = i0 + 1;
            const uint32_t i2 = i0 + stride;
            const uint32_t i3 = i2 + 1;
            out.indices.push_back(i0);
            out.indices.push_back(i2);
            out.indices.push_back(i1);
            out.indices.push_back(i1);
            out.indices.push_back(i2);
            out.indices.push_back(i3);
        }
    }
}

// Gothic pointed-arch stone rib spanning between two pillar tops (creates oppressive cathedral silhouette)
void append_gothic_arch(
    MeshData& out,
    const glm::vec3& p0,
    const glm::vec3& p1,
    float base_y,
    float peak_rise,
    float thickness,
    const glm::vec4& color,
    const glm::vec4& mat_params
) {
    constexpr int kSteps = 6;
    for (int s = 0; s < kSteps; ++s) {
        const float u0 = static_cast<float>(s) / static_cast<float>(kSteps);
        const float u1 = static_cast<float>(s + 1) / static_cast<float>(kSteps);
        const float um = 0.5f * (u0 + u1);
        // Pointed Gothic ogive curve: sharp apex at u = 0.5
        const float arch_h = peak_rise * (1.0f - std::pow(std::abs(um * 2.0f - 1.0f), 1.45f));
        const glm::vec3 pos = glm::mix(p0, p1, um) + glm::vec3(0.0f, base_y + arch_h, 0.0f);
        const glm::vec3 seg = (p1 - p0) / static_cast<float>(kSteps);
        const glm::vec3 half = glm::max(glm::abs(seg) * 0.58f, glm::vec3(thickness)) + glm::vec3(0.0f, 0.24f, 0.0f);
        append_box(out, pos, half, color, mat_params);
    }
}

// Hanging wrought-iron gibbet cage suspended by an iron chain from high Gothic arches
void append_hanging_gibbet_cage(
    MeshData& out,
    const glm::vec3& anchor_top,
    float chain_len,
    const glm::vec4& iron_col,
    const glm::vec4& iron_mat
) {
    const float cage_top_y = anchor_top.y - chain_len;
    const float cage_h = 1.25f;
    const float cage_r = 0.42f;
    // Iron suspension chain
    append_cylinder(out, {anchor_top.x, cage_top_y, anchor_top.z}, 0.032f, chain_len, 6, iron_col, iron_mat);
    // Top & bottom forged iron rings
    append_cylinder(out, {anchor_top.x, cage_top_y - 0.05f, anchor_top.z}, cage_r, 0.07f, 8, iron_col, iron_mat);
    append_cylinder(out, {anchor_top.x, cage_top_y - cage_h, anchor_top.z}, cage_r * 0.88f, 0.08f, 8, iron_col, iron_mat);
    // 6 vertical iron cage bars
    for (int b = 0; b < 6; ++b) {
        const float ang = static_cast<float>(b) * (2.0f * kPi / 6.0f);
        const glm::vec3 bar_base = {
            anchor_top.x + std::cos(ang) * (cage_r * 0.84f),
            cage_top_y - cage_h,
            anchor_top.z + std::sin(ang) * (cage_r * 0.84f)
        };
        append_cylinder(out, bar_base, 0.024f, cage_h, 5, iron_col, iron_mat);
    }
}

// Weathered Dark Souls gothic tombstone / stone cross monolith
void append_tombstone(
    MeshData& out,
    const glm::vec3& base_pos,
    float height,
    bool with_cross,
    const glm::vec4& stone_col,
    const glm::vec4& stone_mat
) {
    append_box(out, base_pos + glm::vec3(0.0f, 0.14f, 0.0f), {0.42f, 0.14f, 0.24f}, stone_col * 0.85f, stone_mat);
    append_box(out, base_pos + glm::vec3(0.0f, 0.28f + height * 0.5f, 0.0f), {0.30f, height * 0.5f, 0.11f}, stone_col, stone_mat);
    if (with_cross) {
        append_box(out, base_pos + glm::vec3(0.0f, 0.28f + height * 0.72f, 0.0f), {0.56f, 0.11f, 0.10f}, stone_col, stone_mat);
    }
}

// Wrought-iron spiked perimeter fence run along Z axis
void append_iron_fence_z(
    MeshData& out,
    float x,
    float z_start,
    float z_end,
    float base_y,
    const glm::vec4& stone_col,
    const glm::vec4& stone_mat,
    const glm::vec4& iron_col,
    const glm::vec4& iron_mat
) {
    const float z_mid = 0.5f * (z_start + z_end);
    const float z_half = 0.5f * std::abs(z_end - z_start);
    // Low weathered stone curb
    append_box(out, {x, base_y + 0.32f, z_mid}, {0.26f, 0.32f, z_half}, stone_col, stone_mat);
    // Horizontal wrought-iron rails
    append_box(out, {x, base_y + 1.05f, z_mid}, {0.05f, 0.045f, z_half}, iron_col, iron_mat);
    append_box(out, {x, base_y + 2.15f, z_mid}, {0.05f, 0.045f, z_half}, iron_col, iron_mat);
    // Vertical iron pickets with spear tips
    const int pickets = std::max(2, static_cast<int>(std::abs(z_end - z_start) / 0.55f));
    for (int i = 0; i <= pickets; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(pickets);
        const float pz = glm::mix(z_start, z_end, u);
        append_cylinder(out, {x, base_y + 0.64f, pz}, 0.026f, 1.75f, 5, iron_col, iron_mat);
        append_tapered_cylinder(out, {x, base_y + 2.39f, pz}, 0.050f, 0.004f, 0.24f, 5, iron_col, iron_mat);
    }
}

} // namespace

CourtyardScene build_darujhistan_courtyard() {
    CourtyardScene scene;
    scene.rift_origin = {0.0f, 1.75f, 0.0f};

    // 1. Wet dark basalt cobblestone plaza (44m x 44m)
    append_ground_plaza(scene.mesh, 22.0f, 36);

    // Grimdark Souls-like architectural palette (weathered ash-stone, wet obsidian basalt, forged black iron)
    const glm::vec4 obsidian_stone{0.07f, 0.075f, 0.09f, 1.0f};
    const glm::vec4 dark_stone{0.10f, 0.105f, 0.125f, 1.0f};
    const glm::vec4 carved_stone{0.13f, 0.135f, 0.155f, 1.0f};
    const glm::vec4 iron_color{0.055f, 0.06f, 0.072f, 1.0f};
    const glm::vec4 bronze_metal{0.26f, 0.19f, 0.11f, 1.0f};
    const glm::vec4 stone_mat{0.82f, 0.04f, 0.0f, 2.0f};
    const glm::vec4 iron_mat{0.44f, 0.86f, 0.0f, 0.0f};
    const glm::vec4 bronze_mat{0.38f, 0.82f, 0.0f, 0.0f};

    // 2. Central stepped ruined Azath / Bonfire Altar Dais (preserves exact r=3.6m/2.4m collision footprint)
    append_cylinder(scene.mesh, {0.0f, 0.0f, 0.0f}, 3.6f, 0.28f, 24, obsidian_stone, stone_mat);
    append_cylinder(scene.mesh, {0.0f, 0.28f, 0.0f}, 2.4f, 0.26f, 24, dark_stone, stone_mat);
    append_tapered_cylinder(scene.mesh, {0.0f, 0.54f, 0.0f}, 0.78f, 0.58f, 0.88f, 12, bronze_metal, bronze_mat);
    // 4 short spiked iron altar-posts framing the central rift
    for (int k = 0; k < 4; ++k) {
        const float ang = static_cast<float>(k) * (kPi * 0.5f) + kPi * 0.25f;
        const glm::vec3 post_p{std::cos(ang) * 2.15f, 0.54f, std::sin(ang) * 2.15f};
        append_cylinder(scene.mesh, post_p, 0.065f, 1.15f, 6, iron_color, iron_mat);
        append_tapered_cylinder(scene.mesh, post_p + glm::vec3(0.0f, 1.15f, 0.0f), 0.10f, 0.008f, 0.30f, 6, iron_color, iron_mat);
    }

    // Restrained eerie arcane rift core (dim enough to preserve grimdark atmosphere)
    append_sphere(scene.mesh, scene.rift_origin, 0.22f, 12, 18,
                  {0.14f, 0.50f, 0.70f, 1.0f}, {0.14f, 0.0f, 2.6f, 3.0f});

    // 3. 8 Towering Gothic Colonnade Pillars + Pointed Arches + Overhead Vaulting + Hanging Gibbet Cages
    const float colonnade_r = 10.5f;
    glm::vec3 pillar_pts[8];
    for (int i = 0; i < 8; ++i) {
        const float angle = static_cast<float>(i) * (2.0f * kPi / 8.0f) + kPi / 8.0f;
        const float px = std::cos(angle) * colonnade_r;
        const float pz = std::sin(angle) * colonnade_r;
        pillar_pts[i] = {px, 0.0f, pz};

        // Heavy stepped Gothic plinth + ribbed shaft + flared capital + pointed pinnacle spire
        append_box(scene.mesh, {px, 0.38f, pz}, {0.74f, 0.38f, 0.74f}, obsidian_stone, stone_mat);
        append_cylinder(scene.mesh, {px, 0.76f, pz}, 0.46f, 6.1f, 12, carved_stone, stone_mat);
        append_box(scene.mesh, {px, 6.95f, pz}, {0.82f, 0.28f, 0.82f}, dark_stone, stone_mat);
        append_tapered_cylinder(scene.mesh, {px, 7.23f, pz}, 0.48f, 0.04f, 2.35f, 6, obsidian_stone, stone_mat);
    }

    for (int i = 0; i < 8; ++i) {
        const glm::vec3& a = pillar_pts[i];
        const glm::vec3& b = pillar_pts[(i + 1) % 8];
        // Pointed Gothic arch connecting every adjacent pair of colonnade pillars
        append_gothic_arch(scene.mesh, a, b, 6.6f, 2.25f, 0.34f, dark_stone, stone_mat);

        // Suspend dark wrought-iron gibbet cages beneath alternating outer arches (y=4.2..5.5m, well above head)
        if (i % 2 == 0) {
            const glm::vec3 mid = 0.5f * (a + b) + glm::vec3(0.0f, 8.2f, 0.0f);
            append_hanging_gibbet_cage(scene.mesh, mid, 2.35f + 0.35f * static_cast<float>(i % 3), iron_color, iron_mat);
        }
    }

    // 4. 4 Heavy Forged-Iron Dark Souls Fire-Braziers (replaces modern round lamp posts)
    const glm::vec3 lantern_coords[4] = {
        {-5.8f, 0.0f, -5.8f},
        { 5.8f, 0.0f, -5.8f},
        { 5.8f, 0.0f,  5.8f},
        {-5.8f, 0.0f,  5.8f}
    };
    const glm::vec4 blue_fire_color{0.12f, 0.46f, 0.74f, 1.0f};
    const glm::vec4 amber_fire_color{0.94f, 0.38f, 0.10f, 1.0f};
    const glm::vec4 brazier_emissive_mat{0.14f, 0.0f, 3.6f, 0.0f};

    for (int li = 0; li < 4; ++li) {
        const auto& base_pos = lantern_coords[li];
        const bool warm_brazier = (li == 1 || li == 3);
        const glm::vec4 flame_col = warm_brazier ? amber_fire_color : blue_fire_color;

        // Cracked octagonal stone pedestal + forged iron stem + flared fire-bowl + spiked iron crown
        append_box(scene.mesh, base_pos + glm::vec3(0.0f, 0.36f, 0.0f), {0.42f, 0.36f, 0.42f}, obsidian_stone, stone_mat);
        append_tapered_cylinder(scene.mesh, base_pos + glm::vec3(0.0f, 0.72f, 0.0f), 0.16f, 0.10f, 1.95f, 8, iron_color, iron_mat);
        append_tapered_cylinder(scene.mesh, base_pos + glm::vec3(0.0f, 2.65f, 0.0f), 0.18f, 0.46f, 0.42f, 8, iron_color, iron_mat);
        for (int sp = 0; sp < 4; ++sp) {
            const float sa = static_cast<float>(sp) * (kPi * 0.5f);
            append_tapered_cylinder(
                scene.mesh,
                base_pos + glm::vec3(std::cos(sa) * 0.40f, 3.04f, std::sin(sa) * 0.40f),
                0.045f, 0.005f, 0.32f, 5, iron_color, iron_mat
            );
        }

        const glm::vec3 orb_pos = base_pos + glm::vec3(0.0f, 3.16f, 0.0f);
        append_sphere(scene.mesh, orb_pos, 0.15f, 10, 14, flame_col, brazier_emissive_mat);

        scene.lanterns.push_back(LanternAnchor{
            .position = orb_pos,
            .color = warm_brazier ? glm::vec3(0.92f, 0.36f, 0.10f) : glm::vec3(0.11f, 0.44f, 0.72f),
            .radius = 12.8f,
            .base_intensity = warm_brazier ? 13.5f : 11.5f
        });
    }

    // 5. Towering Enclosing Gothic Cathedral Perimeter Walls, Flying Buttresses & Spires
    // Creates a claustrophobic Dark Souls courtyard enclosure on East, West, and North horizons
    for (int side : {-1, 1}) {
        const float wx = static_cast<float>(side) * 20.5f;
        // Main 11m curtain wall
        append_box(scene.mesh, {wx, 5.5f, -3.0f}, {1.6f, 5.5f, 21.0f}, obsidian_stone, stone_mat);
        // Crenellated battlements & gothic buttress piers + pointed spires every 6m
        for (float bz = -18.0f; bz <= 14.0f; bz += 6.4f) {
            append_box(scene.mesh, {wx - static_cast<float>(side) * 1.55f, 4.8f, bz}, {0.95f, 4.8f, 0.85f}, dark_stone, stone_mat);
            append_box(scene.mesh, {wx - static_cast<float>(side) * 2.25f, 2.2f, bz}, {0.65f, 2.2f, 0.65f}, obsidian_stone, stone_mat);
            append_tapered_cylinder(scene.mesh, {wx - static_cast<float>(side) * 1.2f, 10.6f, bz}, 0.65f, 0.05f, 4.2f, 6, obsidian_stone, stone_mat);
            // Battlement merlon
            append_box(scene.mesh, {wx, 11.65f, bz + 3.2f}, {1.1f, 0.65f, 1.35f}, dark_stone, stone_mat);
        }
    }

    // Massive North Ruined Cathedral / Bell-Tower Citadel Backdrop (z = -26.5m, looming 21m twin spires)
    append_box(scene.mesh, {0.0f, 7.5f, -26.8f}, {18.5f, 7.5f, 2.2f}, obsidian_stone, stone_mat);
    // Central Gothic gable nave
    append_box(scene.mesh, {0.0f, 14.5f, -26.2f}, {5.2f, 3.5f, 2.0f}, dark_stone, stone_mat);
    append_tapered_cylinder(scene.mesh, {0.0f, 17.8f, -26.2f}, 2.4f, 0.08f, 5.8f, 6, obsidian_stone, stone_mat);
    // Twin towering cathedral belfry spires
    for (float sx : {-11.5f, 11.5f}) {
        append_box(scene.mesh, {sx, 9.5f, -25.8f}, {2.6f, 9.5f, 2.6f}, dark_stone, stone_mat);
        append_tapered_cylinder(scene.mesh, {sx, 19.0f, -25.8f}, 2.1f, 0.08f, 6.5f, 8, obsidian_stone, stone_mat);
    }

    // 6. Outer Wrought-Iron Spiked Fences, Weathered Tombstones & Shattered Fallen Columns
    // Placed outside the active combat lane (x = ±14.8m) so movement and tests stay unobstructed
    append_iron_fence_z(scene.mesh, -14.8f, -10.5f, -3.2f, 0.0f, dark_stone, stone_mat, iron_color, iron_mat);
    append_iron_fence_z(scene.mesh, -14.8f,  3.2f,  10.5f, 0.0f, dark_stone, stone_mat, iron_color, iron_mat);
    append_iron_fence_z(scene.mesh,  14.8f, -10.5f, -3.2f, 0.0f, dark_stone, stone_mat, iron_color, iron_mat);
    append_iron_fence_z(scene.mesh,  14.8f,  3.2f,  10.5f, 0.0f, dark_stone, stone_mat, iron_color, iron_mat);

    const glm::vec3 grave_coords[] = {
        {-13.4f, 0.0f, -8.4f}, {-13.1f, 0.0f, -5.2f}, {-13.5f, 0.0f,  5.6f}, {-13.2f, 0.0f,  8.8f},
        { 13.4f, 0.0f, -8.0f}, { 13.1f, 0.0f, -4.8f}, { 13.5f, 0.0f,  5.2f}, { 13.2f, 0.0f,  8.6f}
    };
    for (int gi = 0; gi < 8; ++gi) {
        append_tombstone(scene.mesh, grave_coords[gi], 1.15f + 0.25f * static_cast<float>(gi % 3), (gi % 2 == 0), carved_stone, stone_mat);
    }

    // Shattered fallen column drums & grimdark rubble mounds in outer corners
    append_box(scene.mesh, {-12.6f, 0.34f, -11.8f}, {0.95f, 0.34f, 0.48f}, dark_stone, stone_mat);
    append_box(scene.mesh, {-11.9f, 0.22f, -11.1f}, {0.42f, 0.22f, 0.38f}, obsidian_stone, stone_mat);
    append_box(scene.mesh, { 12.6f, 0.36f, -11.5f}, {0.88f, 0.36f, 0.52f}, dark_stone, stone_mat);
    append_box(scene.mesh, { 12.2f, 0.24f,  11.4f}, {0.75f, 0.24f, 0.45f}, obsidian_stone, stone_mat);
    append_box(scene.mesh, {-12.4f, 0.28f,  11.2f}, {0.82f, 0.28f, 0.44f}, dark_stone, stone_mat);

    return scene;
}

} // namespace malazan3d
