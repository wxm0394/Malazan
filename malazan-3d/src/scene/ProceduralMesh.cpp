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

void append_cylinder(
    MeshData& out,
    const glm::vec3& base_center,
    float radius,
    float height,
    uint32_t segments,
    const glm::vec4& color,
    const glm::vec4& mat_params
) {
    const uint32_t start_idx = static_cast<uint32_t>(out.vertices.size());
    for (uint32_t i = 0; i <= segments; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(segments);
        const float angle = t * 2.0f * kPi;
        const float cx = std::cos(angle);
        const float sz = std::sin(angle);
        const glm::vec3 n = glm::normalize(glm::vec3(cx, 0.0f, sz));

        out.vertices.push_back(Vertex{
            .position = base_center + glm::vec3(cx * radius, 0.0f, sz * radius),
            .normal = n,
            .uv = {t * 2.0f, 0.0f},
            .base_color = color,
            .material_params = mat_params
        });
        out.vertices.push_back(Vertex{
            .position = base_center + glm::vec3(cx * radius, height, sz * radius),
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

    // Top cap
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
            .position = base_center + glm::vec3(std::cos(angle) * radius, height, std::sin(angle) * radius),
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
            // Subtle cobblestone micro-undulation
            const float h = 0.012f * std::sin(wx * 1.4f) * std::cos(wz * 1.4f);
            out.vertices.push_back(Vertex{
                .position = {wx, h, wz},
                .normal = {0.0f, 1.0f, 0.0f},
                .uv = {wx * 0.5f, wz * 0.5f},
                .base_color = {0.14f, 0.16f, 0.20f, 1.0f},
                // Low roughness wet Darujhistan flagstones (material_tag = 1.0 triggers procedural cobblestone PBR in frag shader)
                .material_params = {0.28f, 0.06f, 0.0f, 1.0f}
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

} // namespace

CourtyardScene build_darujhistan_courtyard() {
    CourtyardScene scene;
    scene.rift_origin = {0.0f, 1.75f, 0.0f};

    // 1. Wet cobblestone plaza (44m x 44m)
    append_ground_plaza(scene.mesh, 22.0f, 36);

    // 2. Central stepped Azath / Warren Rift dais (weathered basalt & tarnished dark bronze)
    const glm::vec4 dark_stone{0.12f, 0.13f, 0.16f, 1.0f};
    const glm::vec4 carved_stone{0.17f, 0.17f, 0.20f, 1.0f};
    const glm::vec4 bronze_metal{0.36f, 0.27f, 0.16f, 1.0f};
    const glm::vec4 stone_mat{0.72f, 0.04f, 0.0f, 2.0f};
    const glm::vec4 bronze_mat{0.34f, 0.84f, 0.0f, 0.0f};

    append_cylinder(scene.mesh, {0.0f, 0.0f, 0.0f}, 3.6f, 0.28f, 24, dark_stone, stone_mat);
    append_cylinder(scene.mesh, {0.0f, 0.28f, 0.0f}, 2.4f, 0.26f, 24, carved_stone, stone_mat);
    append_cylinder(scene.mesh, {0.0f, 0.54f, 0.0f}, 0.72f, 0.85f, 16, bronze_metal, bronze_mat);

    // Restrained arcane rift core sphere (emissive tag = 3.0 tints dynamically without blinding bloom)
    append_sphere(scene.mesh, scene.rift_origin, 0.26f, 12, 18,
                  {0.22f, 0.72f, 0.90f, 1.0f}, {0.14f, 0.0f, 4.2f, 3.0f});

    // 3. 8 Darujhistan Gothic colonnade pillars + overhead stone lintels
    const float colonnade_r = 10.5f;
    for (int i = 0; i < 8; ++i) {
        const float angle = static_cast<float>(i) * (2.0f * kPi / 8.0f) + kPi / 8.0f;
        const float px = std::cos(angle) * colonnade_r;
        const float pz = std::sin(angle) * colonnade_r;

        // Plinth + fluted shaft + capital
        append_box(scene.mesh, {px, 0.35f, pz}, {0.72f, 0.35f, 0.72f}, dark_stone, stone_mat);
        append_cylinder(scene.mesh, {px, 0.70f, pz}, 0.46f, 5.4f, 14, carved_stone, stone_mat);
        append_box(scene.mesh, {px, 6.25f, pz}, {0.75f, 0.25f, 0.75f}, dark_stone, stone_mat);

        // Low courtyard parapet wall segments between outer pillars
        const float next_angle = static_cast<float>(i + 1) * (2.0f * kPi / 8.0f) + kPi / 8.0f;
        if (i % 2 == 0) {
            const float nx = std::cos(next_angle) * colonnade_r;
            const float nz = std::sin(next_angle) * colonnade_r;
            const glm::vec3 mid{(px + nx) * 0.5f, 6.45f, (pz + nz) * 0.5f};
            const glm::vec3 span = glm::abs(glm::vec3(nx - px, 0.0f, nz - pz)) * 0.5f + glm::vec3(0.45f, 0.32f, 0.45f);
            append_box(scene.mesh, mid, span, dark_stone, stone_mat);
        }
    }

    // 4. 4 Iconic Darujhistan Blue-Fire Gas Lanterns
    const glm::vec3 lantern_coords[4] = {
        {-5.8f, 0.0f, -5.8f},
        { 5.8f, 0.0f, -5.8f},
        { 5.8f, 0.0f,  5.8f},
        {-5.8f, 0.0f,  5.8f}
    };
    const glm::vec4 iron_color{0.09f, 0.10f, 0.12f, 1.0f};
    const glm::vec4 iron_mat{0.38f, 0.84f, 0.0f, 0.0f};
    const glm::vec4 blue_fire_color{0.14f, 0.62f, 0.88f, 1.0f};
    const glm::vec4 amber_fire_color{0.96f, 0.54f, 0.18f, 1.0f};
    const glm::vec4 lantern_emissive_mat{0.14f, 0.0f, 4.0f, 0.0f};

    for (int li = 0; li < 4; ++li) {
        const auto& base_pos = lantern_coords[li];
        const bool warm_brazier = (li == 1 || li == 3);
        const glm::vec4 flame_col = warm_brazier ? amber_fire_color : blue_fire_color;

        append_box(scene.mesh, base_pos + glm::vec3(0.0f, 0.35f, 0.0f), {0.36f, 0.35f, 0.36f}, dark_stone, stone_mat);
        append_cylinder(scene.mesh, base_pos + glm::vec3(0.0f, 0.70f, 0.0f), 0.11f, 2.75f, 10, iron_color, iron_mat);
        append_box(scene.mesh, base_pos + glm::vec3(0.0f, 3.55f, 0.0f), {0.34f, 0.08f, 0.34f}, iron_color, iron_mat);
        append_box(scene.mesh, base_pos + glm::vec3(0.0f, 4.18f, 0.0f), {0.38f, 0.08f, 0.38f}, iron_color, iron_mat);

        const glm::vec3 orb_pos = base_pos + glm::vec3(0.0f, 3.86f, 0.0f);
        append_sphere(scene.mesh, orb_pos, 0.18f, 10, 14, flame_col, lantern_emissive_mat);

        scene.lanterns.push_back(LanternAnchor{
            .position = orb_pos,
            .color = warm_brazier ? glm::vec3(0.95f, 0.50f, 0.16f) : glm::vec3(0.14f, 0.58f, 0.86f),
            .radius = 13.5f,
            .base_intensity = warm_brazier ? 15.0f : 13.5f
        });
    }

    // 5. Distant Phoenix Inn & Darujhistan rooftops silhouette blocks for horizon depth
    const glm::vec4 roof_color{0.07f, 0.08f, 0.11f, 1.0f};
    append_box(scene.mesh, { 0.0f, 4.5f, -19.0f}, {9.0f, 4.5f, 3.2f}, roof_color, stone_mat);
    append_box(scene.mesh, {-17.5f, 3.8f, -6.0f}, {3.0f, 3.8f, 8.0f}, roof_color, stone_mat);
    append_box(scene.mesh, { 17.5f, 4.2f, -4.0f}, {3.2f, 4.2f, 9.0f}, roof_color, stone_mat);

    return scene;
}

} // namespace malazan3d
