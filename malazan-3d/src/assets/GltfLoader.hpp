#pragma once

#include "scene/ProceduralMesh.hpp"

#include <filesystem>
#include <string>

namespace malazan3d {

struct GltfLoadResult {
    bool ok = false;
    std::string error;
    MeshData mesh;
    uint32_t primitive_count = 0;
};

// Lightweight cross-platform glTF 2.0 (.glb binary & .gltf + .bin) loader.
// Extracts scene node transforms, positions, normals (auto-generated if omitted), UVs,
// vertex colors, indices (u8/u16/u32), and PBR metallic-roughness material factors.
class GltfLoader {
public:
    static GltfLoadResult load_file(const std::filesystem::path& path);

    // Uniformly scales a loaded glTF mesh to `target_height` meters and places its bounding-box
    // bottom center at `ground_anchor` so any external model drops cleanly onto the courtyard dais.
    static void normalize_and_ground(MeshData& mesh, float target_height, const glm::vec3& ground_anchor);

    // Appends `src` geometry into `dst` with rebased index offsets.
    static void append_mesh(MeshData& dst, const MeshData& src);
};

} // namespace malazan3d
