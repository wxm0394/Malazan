#include "assets/GltfLoader.hpp"

#include "Core/json.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace malazan3d {
namespace {

using json = nlohmann::json;

bool read_file_bytes(const std::filesystem::path& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::ate | std::ios::binary);
    if (!f.is_open()) return false;
    const auto sz = f.tellg();
    if (sz <= 0) return false;
    out.resize(static_cast<size_t>(sz));
    f.seekg(0);
    f.read(reinterpret_cast<char*>(out.data()), sz);
    return f.good();
}

uint32_t read_u32_le(const uint8_t* p) {
    uint32_t v = 0;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

size_t component_byte_size(int component_type) {
    switch (component_type) {
        case 5120: // BYTE
        case 5121: // UNSIGNED_BYTE
            return 1;
        case 5122: // SHORT
        case 5123: // UNSIGNED_SHORT
            return 2;
        case 5125: // UNSIGNED_INT
        case 5126: // FLOAT
            return 4;
        default:
            return 0;
    }
}

size_t type_component_count(const std::string& type_str) {
    if (type_str == "SCALAR") return 1;
    if (type_str == "VEC2") return 2;
    if (type_str == "VEC3") return 3;
    if (type_str == "VEC4") return 4;
    if (type_str == "MAT4") return 16;
    return 0;
}

struct AccessorView {
    const uint8_t* data = nullptr;
    size_t count = 0;
    size_t stride = 0;
    int component_type = 0;
    size_t components = 0;
};

bool resolve_accessor(
    const json& root,
    const std::vector<std::vector<uint8_t>>& buffers,
    int accessor_idx,
    AccessorView& out
) {
    if (!root.contains("accessors") || !root.contains("bufferViews")) return false;
    const auto& accessors = root["accessors"];
    const auto& views = root["bufferViews"];
    if (accessor_idx < 0 || static_cast<size_t>(accessor_idx) >= accessors.size()) return false;

    const auto& acc = accessors[static_cast<size_t>(accessor_idx)];
    if (!acc.contains("bufferView")) return false;
    const int bv_idx = acc["bufferView"].get<int>();
    if (bv_idx < 0 || static_cast<size_t>(bv_idx) >= views.size()) return false;

    const auto& bv = views[static_cast<size_t>(bv_idx)];
    const int buf_idx = bv.value("buffer", 0);
    if (buf_idx < 0 || static_cast<size_t>(buf_idx) >= buffers.size()) return false;

    const size_t comp_size = component_byte_size(acc.value("componentType", 0));
    const size_t comp_count = type_component_count(acc.value("type", ""));
    if (comp_size == 0 || comp_count == 0) return false;

    const size_t bv_offset = bv.value("byteOffset", static_cast<size_t>(0));
    const size_t acc_offset = acc.value("byteOffset", static_cast<size_t>(0));
    const size_t elem_size = comp_size * comp_count;
    const size_t stride = bv.value("byteStride", elem_size);
    const size_t count = acc.value("count", static_cast<size_t>(0));
    const size_t total_offset = bv_offset + acc_offset;

    if (count == 0 || total_offset + (count - 1) * stride + elem_size > buffers[static_cast<size_t>(buf_idx)].size()) {
        return false;
    }

    out.data = buffers[static_cast<size_t>(buf_idx)].data() + total_offset;
    out.count = count;
    out.stride = stride;
    out.component_type = acc.value("componentType", 0);
    out.components = comp_count;
    return true;
}

glm::mat4 node_local_matrix(const json& node) {
    if (node.contains("matrix") && node["matrix"].is_array() && node["matrix"].size() == 16) {
        glm::mat4 m(1.0f);
        for (int c = 0; c < 4; ++c) {
            for (int r = 0; r < 4; ++r) {
                m[c][r] = node["matrix"][static_cast<size_t>(c * 4 + r)].get<float>();
            }
        }
        return m;
    }

    glm::vec3 t(0.0f);
    glm::quat q(1.0f, 0.0f, 0.0f, 0.0f);
    glm::vec3 s(1.0f);
    if (node.contains("translation") && node["translation"].size() == 3) {
        t = {node["translation"][0].get<float>(), node["translation"][1].get<float>(), node["translation"][2].get<float>()};
    }
    if (node.contains("rotation") && node["rotation"].size() == 4) {
        // glTF stores quaternion as [x, y, z, w]
        q = glm::quat(
            node["rotation"][3].get<float>(),
            node["rotation"][0].get<float>(),
            node["rotation"][1].get<float>(),
            node["rotation"][2].get<float>()
        );
    }
    if (node.contains("scale") && node["scale"].size() == 3) {
        s = {node["scale"][0].get<float>(), node["scale"][1].get<float>(), node["scale"][2].get<float>()};
    }
    return glm::translate(glm::mat4(1.0f), t) * glm::mat4_cast(q) * glm::scale(glm::mat4(1.0f), s);
}

void process_mesh(
    const json& root,
    const std::vector<std::vector<uint8_t>>& buffers,
    int mesh_idx,
    const glm::mat4& world_xform,
    GltfLoadResult& out
) {
    if (!root.contains("meshes") || mesh_idx < 0 || static_cast<size_t>(mesh_idx) >= root["meshes"].size()) return;
    const auto& mesh_j = root["meshes"][static_cast<size_t>(mesh_idx)];
    if (!mesh_j.contains("primitives")) return;

    const glm::mat3 normal_mat = glm::transpose(glm::inverse(glm::mat3(world_xform)));

    for (const auto& prim : mesh_j["primitives"]) {
        const int mode = prim.value("mode", 4); // 4 = TRIANGLES
        if (mode != 4 || !prim.contains("attributes") || !prim["attributes"].contains("POSITION")) continue;

        AccessorView pos_v{};
        if (!resolve_accessor(root, buffers, prim["attributes"]["POSITION"].get<int>(), pos_v) ||
            pos_v.component_type != 5126 || pos_v.components != 3) {
            continue;
        }

        AccessorView norm_v{};
        bool has_norm = false;
        if (prim["attributes"].contains("NORMAL")) {
            has_norm = resolve_accessor(root, buffers, prim["attributes"]["NORMAL"].get<int>(), norm_v) &&
                       norm_v.component_type == 5126 && norm_v.components == 3 && norm_v.count == pos_v.count;
        }

        AccessorView uv_v{};
        bool has_uv = false;
        if (prim["attributes"].contains("TEXCOORD_0")) {
            has_uv = resolve_accessor(root, buffers, prim["attributes"]["TEXCOORD_0"].get<int>(), uv_v) &&
                     uv_v.component_type == 5126 && uv_v.components == 2 && uv_v.count == pos_v.count;
        }

        // PBR Material extraction
        glm::vec4 base_color(0.75f, 0.74f, 0.72f, 1.0f);
        float roughness = 0.55f;
        float metallic = 0.08f;
        float emissive_strength = 0.0f;

        if (prim.contains("material") && root.contains("materials")) {
            const int mat_idx = prim["material"].get<int>();
            if (mat_idx >= 0 && static_cast<size_t>(mat_idx) < root["materials"].size()) {
                const auto& mat = root["materials"][static_cast<size_t>(mat_idx)];
                if (mat.contains("pbrMetallicRoughness")) {
                    const auto& pbr = mat["pbrMetallicRoughness"];
                    if (pbr.contains("baseColorFactor") && pbr["baseColorFactor"].size() == 4) {
                        base_color = {
                            pbr["baseColorFactor"][0].get<float>(),
                            pbr["baseColorFactor"][1].get<float>(),
                            pbr["baseColorFactor"][2].get<float>(),
                            pbr["baseColorFactor"][3].get<float>()
                        };
                    }
                    roughness = pbr.value("roughnessFactor", 0.55f);
                    metallic = pbr.value("metallicFactor", 0.08f);
                }
                if (mat.contains("emissiveFactor") && mat["emissiveFactor"].size() == 3) {
                    const float ex = mat["emissiveFactor"][0].get<float>();
                    const float ey = mat["emissiveFactor"][1].get<float>();
                    const float ez = mat["emissiveFactor"][2].get<float>();
                    emissive_strength = std::max({ex, ey, ez}) * 4.0f;
                }
            }
        }

        const uint32_t base_vertex = static_cast<uint32_t>(out.mesh.vertices.size());
        out.mesh.vertices.resize(base_vertex + pos_v.count);

        for (size_t i = 0; i < pos_v.count; ++i) {
            glm::vec3 p(0.0f);
            std::memcpy(&p, pos_v.data + i * pos_v.stride, sizeof(glm::vec3));
            const glm::vec3 wp = glm::vec3(world_xform * glm::vec4(p, 1.0f));

            glm::vec3 wn(0.0f, 1.0f, 0.0f);
            if (has_norm) {
                glm::vec3 n(0.0f, 1.0f, 0.0f);
                std::memcpy(&n, norm_v.data + i * norm_v.stride, sizeof(glm::vec3));
                const float len = glm::length(normal_mat * n);
                wn = (len > 1e-5f) ? (normal_mat * n) / len : glm::vec3(0.0f, 1.0f, 0.0f);
            }

            glm::vec2 uv(0.0f);
            if (has_uv) {
                std::memcpy(&uv, uv_v.data + i * uv_v.stride, sizeof(glm::vec2));
            }

            out.mesh.vertices[base_vertex + i] = Vertex{
                .position = wp,
                .normal = wn,
                .uv = uv,
                .base_color = base_color,
                .material_params = {roughness, metallic, emissive_strength, 2.0f}
            };
        }

        const size_t idx_start = out.mesh.indices.size();
        if (prim.contains("indices")) {
            AccessorView idx_v{};
            if (resolve_accessor(root, buffers, prim["indices"].get<int>(), idx_v) && idx_v.components == 1) {
                out.mesh.indices.reserve(idx_start + idx_v.count);
                for (size_t i = 0; i < idx_v.count; ++i) {
                    const uint8_t* ptr = idx_v.data + i * idx_v.stride;
                    uint32_t idx = 0;
                    if (idx_v.component_type == 5123) {
                        uint16_t v16 = 0;
                        std::memcpy(&v16, ptr, sizeof(v16));
                        idx = v16;
                    } else if (idx_v.component_type == 5125) {
                        std::memcpy(&idx, ptr, sizeof(idx));
                    } else if (idx_v.component_type == 5121) {
                        idx = *ptr;
                    }
                    out.mesh.indices.push_back(base_vertex + idx);
                }
            }
        } else {
            out.mesh.indices.reserve(idx_start + pos_v.count);
            for (size_t i = 0; i < pos_v.count; ++i) {
                out.mesh.indices.push_back(base_vertex + static_cast<uint32_t>(i));
            }
        }

        // Auto-compute smooth vertex normals if model omitted NORMAL attribute
        if (!has_norm && out.mesh.indices.size() >= idx_start + 3) {
            for (size_t i = base_vertex; i < out.mesh.vertices.size(); ++i) {
                out.mesh.vertices[i].normal = glm::vec3(0.0f);
            }
            for (size_t i = idx_start; i + 2 < out.mesh.indices.size(); i += 3) {
                const uint32_t i0 = out.mesh.indices[i + 0];
                const uint32_t i1 = out.mesh.indices[i + 1];
                const uint32_t i2 = out.mesh.indices[i + 2];
                const glm::vec3 e1 = out.mesh.vertices[i1].position - out.mesh.vertices[i0].position;
                const glm::vec3 e2 = out.mesh.vertices[i2].position - out.mesh.vertices[i0].position;
                const glm::vec3 fn = glm::cross(e1, e2);
                out.mesh.vertices[i0].normal += fn;
                out.mesh.vertices[i1].normal += fn;
                out.mesh.vertices[i2].normal += fn;
            }
            for (size_t i = base_vertex; i < out.mesh.vertices.size(); ++i) {
                const float len = glm::length(out.mesh.vertices[i].normal);
                out.mesh.vertices[i].normal = (len > 1e-5f) ? (out.mesh.vertices[i].normal / len) : glm::vec3(0.0f, 1.0f, 0.0f);
            }
        }

        out.primitive_count++;
    }
}

void traverse_node(
    const json& root,
    const std::vector<std::vector<uint8_t>>& buffers,
    int node_idx,
    const glm::mat4& parent_xform,
    GltfLoadResult& out
) {
    if (!root.contains("nodes") || node_idx < 0 || static_cast<size_t>(node_idx) >= root["nodes"].size()) return;
    const auto& node = root["nodes"][static_cast<size_t>(node_idx)];
    const glm::mat4 world = parent_xform * node_local_matrix(node);

    if (node.contains("mesh")) {
        process_mesh(root, buffers, node["mesh"].get<int>(), world, out);
    }
    if (node.contains("children") && node["children"].is_array()) {
        for (const auto& child : node["children"]) {
            traverse_node(root, buffers, child.get<int>(), world, out);
        }
    }
}

} // namespace

GltfLoadResult GltfLoader::load_file(const std::filesystem::path& path) {
    GltfLoadResult res;
    std::vector<uint8_t> raw;
    if (!read_file_bytes(path, raw)) {
        res.error = "Unable to open glTF/GLB file: " + path.string();
        return res;
    }

    json root;
    std::vector<std::vector<uint8_t>> buffers;

    // Detect binary GLB container (magic "glTF" == 0x46546C67)
    if (raw.size() >= 20 && read_u32_le(raw.data()) == 0x46546C67u) {
        const uint32_t version = read_u32_le(raw.data() + 4);
        if (version != 2) {
            res.error = "Unsupported GLB version (expected 2).";
            return res;
        }
        size_t offset = 12;
        bool has_json = false;
        while (offset + 8 <= raw.size()) {
            const uint32_t chunk_len = read_u32_le(raw.data() + offset);
            const uint32_t chunk_type = read_u32_le(raw.data() + offset + 4);
            offset += 8;
            if (offset + chunk_len > raw.size()) break;

            if (chunk_type == 0x4E4F534Au) { // JSON
                try {
                    root = json::parse(raw.data() + offset, raw.data() + offset + chunk_len);
                    has_json = true;
                } catch (const std::exception& ex) {
                    res.error = std::string("GLB JSON parse error: ") + ex.what();
                    return res;
                }
            } else if (chunk_type == 0x004E4942u) { // BIN
                buffers.emplace_back(raw.begin() + static_cast<std::ptrdiff_t>(offset),
                                     raw.begin() + static_cast<std::ptrdiff_t>(offset + chunk_len));
            }
            offset += chunk_len;
        }
        if (!has_json) {
            res.error = "GLB missing JSON chunk.";
            return res;
        }
    } else {
        try {
            root = json::parse(raw.begin(), raw.end());
        } catch (const std::exception& ex) {
            res.error = std::string("glTF JSON parse error: ") + ex.what();
            return res;
        }
        if (root.contains("buffers") && root["buffers"].is_array()) {
            const auto base_dir = path.parent_path();
            for (const auto& b : root["buffers"]) {
                std::vector<uint8_t> bin;
                const std::string uri = b.value("uri", "");
                if (!uri.empty() && uri.rfind("data:", 0) != 0) {
                    read_file_bytes(base_dir / uri, bin);
                }
                buffers.push_back(std::move(bin));
            }
        }
    }

    if (root.contains("scenes") && root["scenes"].is_array() && !root["scenes"].empty()) {
        const size_t scene_idx = static_cast<size_t>(std::max(0, root.value("scene", 0)));
        const auto& sc = root["scenes"][std::min(scene_idx, root["scenes"].size() - 1)];
        if (sc.contains("nodes") && sc["nodes"].is_array()) {
            for (const auto& n : sc["nodes"]) {
                traverse_node(root, buffers, n.get<int>(), glm::mat4(1.0f), res);
            }
        }
    } else if (root.contains("meshes") && root["meshes"].is_array()) {
        for (size_t i = 0; i < root["meshes"].size(); ++i) {
            process_mesh(root, buffers, static_cast<int>(i), glm::mat4(1.0f), res);
        }
    }

    if (res.mesh.vertices.empty() || res.mesh.indices.empty()) {
        res.error = "No triangle geometry found in glTF file.";
        return res;
    }

    res.ok = true;
    return res;
}

void GltfLoader::normalize_and_ground(MeshData& mesh, float target_height, const glm::vec3& ground_anchor) {
    if (mesh.vertices.empty()) return;

    glm::vec3 bmin(std::numeric_limits<float>::max());
    glm::vec3 bmax(std::numeric_limits<float>::lowest());
    for (const auto& v : mesh.vertices) {
        bmin = glm::min(bmin, v.position);
        bmax = glm::max(bmax, v.position);
    }

    const float h = std::max(bmax.y - bmin.y, 1e-4f);
    const float scale = target_height / h;
    const glm::vec3 center_bottom((bmin.x + bmax.x) * 0.5f, bmin.y, (bmin.z + bmax.z) * 0.5f);

    for (auto& v : mesh.vertices) {
        v.position = (v.position - center_bottom) * scale + ground_anchor;
    }
}

void GltfLoader::append_mesh(MeshData& dst, const MeshData& src) {
    const uint32_t base = static_cast<uint32_t>(dst.vertices.size());
    dst.vertices.insert(dst.vertices.end(), src.vertices.begin(), src.vertices.end());
    dst.indices.reserve(dst.indices.size() + src.indices.size());
    for (uint32_t idx : src.indices) {
        dst.indices.push_back(base + idx);
    }
}

} // namespace malazan3d
