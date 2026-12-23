#pragma once

#include "core/Types.hpp"

#include <cstdint>
#include <vector>

namespace malazan3d {

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
};

struct LanternAnchor {
    glm::vec3 position{0.0f};
    glm::vec3 color{0.18f, 0.72f, 1.0f};
    float radius = 14.0f;
    float base_intensity = 18.0f;
};

struct CourtyardScene {
    MeshData mesh;
    std::vector<LanternAnchor> lanterns;
    glm::vec3 rift_origin{0.0f, 1.55f, 0.0f};
};

// Procedurally generates the Darujhistan Night Courtyard PBR benchmark scene:
// wet cobblestones, stone pillars, Gothic lintels, 4 blue-fire gas lanterns, and the central Warren Rift altar.
CourtyardScene build_darujhistan_courtyard();

} // namespace malazan3d
