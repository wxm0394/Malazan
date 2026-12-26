#include "assets/GltfLoader.hpp"

#include "Core/json.hpp"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#include "stb_image.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace malazan3d {
namespace {

using json = nlohmann::json;

bool decode_base64_data_uri(const std::string& uri, std::vector<uint8_t>& out) {
    const size_t marker = uri.find(";base64,");
    if (marker == std::string::npos) return false;
    const size_t start = marker + 8;
    out.clear();
    out.reserve(((uri.size() - start) * 3) / 4);
    int val = 0;
    int valb = -8;
    for (size_t i = start; i < uri.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(uri[i]);
        int d = -1;
        if (c >= 'A' && c <= 'Z') d = c - 'A';
        else if (c >= 'a' && c <= 'z') d = c - 'a' + 26;
        else if (c >= '0' && c <= '9') d = c - '0' + 52;
        else if (c == '+') d = 62;
        else if (c == '/') d = 63;
        else if (c == '=') break;
        else continue;
        val = (val << 6) + d;
        valb += 6;
        if (valb >= 0) {
            out.push_back(static_cast<uint8_t>((val >> valb) & 0xFF));
            valb -= 8;
        }
    }
    return !out.empty();
}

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

bool decode_gltf_image(
    const json& root,
    const std::vector<std::vector<uint8_t>>& buffers,
    const std::filesystem::path& base_dir,
    int texture_idx,
    TextureImageData& out_tex,
    bool srgb = true
) {
    if (!root.contains("textures") || !root.contains("images")) return false;
    if (texture_idx < 0 || static_cast<size_t>(texture_idx) >= root["textures"].size()) return false;
    const auto& tex_j = root["textures"][static_cast<size_t>(texture_idx)];
    const int img_idx = tex_j.value("source", -1);
    if (img_idx < 0 || static_cast<size_t>(img_idx) >= root["images"].size()) return false;

    const auto& img_j = root["images"][static_cast<size_t>(img_idx)];
    const uint8_t* raw_ptr = nullptr;
    size_t raw_len = 0;
    std::vector<uint8_t> file_bytes;

    if (img_j.contains("bufferView")) {
        const int bv_idx = img_j["bufferView"].get<int>();
        if (!root.contains("bufferViews") || bv_idx < 0 || static_cast<size_t>(bv_idx) >= root["bufferViews"].size()) {
            return false;
        }
        const auto& bv = root["bufferViews"][static_cast<size_t>(bv_idx)];
        const int buf_idx = bv.value("buffer", 0);
        const size_t off = bv.value("byteOffset", static_cast<size_t>(0));
        const size_t len = bv.value("byteLength", static_cast<size_t>(0));
        if (buf_idx < 0 || static_cast<size_t>(buf_idx) >= buffers.size() || off + len > buffers[static_cast<size_t>(buf_idx)].size()) {
            return false;
        }
        raw_ptr = buffers[static_cast<size_t>(buf_idx)].data() + off;
        raw_len = len;
    } else if (img_j.contains("uri") && img_j["uri"].is_string()) {
        const std::string uri = img_j["uri"].get<std::string>();
        if (uri.rfind("data:", 0) == 0) {
            if (!decode_base64_data_uri(uri, file_bytes)) return false;
        } else {
            if (!read_file_bytes(base_dir / uri, file_bytes)) return false;
        }
        raw_ptr = file_bytes.data();
        raw_len = file_bytes.size();
    } else {
        return false;
    }

    int w = 0, h = 0, comp = 0;
    stbi_uc* pixels = stbi_load_from_memory(raw_ptr, static_cast<int>(raw_len), &w, &h, &comp, 4);
    if (!pixels || w <= 0 || h <= 0) {
        if (pixels) stbi_image_free(pixels);
        return false;
    }

    out_tex.width = static_cast<uint32_t>(w);
    out_tex.height = static_cast<uint32_t>(h);
    out_tex.srgb = srgb;
    out_tex.rgba.assign(pixels, pixels + static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
    stbi_image_free(pixels);
    return true;
}

void process_mesh(
    const json& root,
    const std::vector<std::vector<uint8_t>>& buffers,
    const std::filesystem::path& base_dir,
    int mesh_idx,
    const glm::mat4& world_xform,
    bool is_skinned_node,
    GltfLoadResult& out
) {
    if (!root.contains("meshes") || mesh_idx < 0 || static_cast<size_t>(mesh_idx) >= root["meshes"].size()) return;
    const auto& mesh_j = root["meshes"][static_cast<size_t>(mesh_idx)];
    if (!mesh_j.contains("primitives")) return;

    const glm::mat3 normal_mat = glm::transpose(glm::inverse(glm::mat3(world_xform)));

    for (const auto& prim : mesh_j["primitives"]) {
        const int mode = prim.value("mode", 4); // 4 = TRIANGLES
        if (mode != 4 || !prim.contains("attributes") || !prim["attributes"].contains("POSITION")) continue;

        AccessorView pos_view{};
        if (!resolve_accessor(root, buffers, prim["attributes"]["POSITION"].get<int>(), pos_view) ||
            pos_view.component_type != 5126 || pos_view.components != 3) {
            continue;
        }

        AccessorView nrm_view{};
        const bool has_nrm = prim["attributes"].contains("NORMAL") &&
                             resolve_accessor(root, buffers, prim["attributes"]["NORMAL"].get<int>(), nrm_view) &&
                             nrm_view.component_type == 5126 && nrm_view.components == 3 &&
                             nrm_view.count == pos_view.count;

        AccessorView uv_view{};
        const bool has_uv = prim["attributes"].contains("TEXCOORD_0") &&
                            resolve_accessor(root, buffers, prim["attributes"]["TEXCOORD_0"].get<int>(), uv_view) &&
                            uv_view.component_type == 5126 && uv_view.components == 2 &&
                            uv_view.count == pos_view.count;

        AccessorView col_view{};
        const bool has_col = prim["attributes"].contains("COLOR_0") &&
                             resolve_accessor(root, buffers, prim["attributes"]["COLOR_0"].get<int>(), col_view) &&
                             col_view.component_type == 5126 && (col_view.components == 3 || col_view.components == 4) &&
                             col_view.count == pos_view.count;

        AccessorView jnt_view{};
        const bool has_jnt = is_skinned_node && prim["attributes"].contains("JOINTS_0") &&
                             resolve_accessor(root, buffers, prim["attributes"]["JOINTS_0"].get<int>(), jnt_view) &&
                             (jnt_view.component_type == 5121 || jnt_view.component_type == 5123) &&
                             jnt_view.components == 4 && jnt_view.count == pos_view.count;

        AccessorView wgt_view{};
        const bool has_wgt = is_skinned_node && prim["attributes"].contains("WEIGHTS_0") &&
                             resolve_accessor(root, buffers, prim["attributes"]["WEIGHTS_0"].get<int>(), wgt_view) &&
                             (wgt_view.component_type == 5126 || wgt_view.component_type == 5121 || wgt_view.component_type == 5123) &&
                             wgt_view.components == 4 && wgt_view.count == pos_view.count;

        const bool apply_skin = has_jnt && has_wgt;

        // Extract PBR Metallic-Roughness material factors & optional BaseColor texture
        glm::vec4 base_color{0.78f, 0.78f, 0.80f, 1.0f};
        float roughness = 0.55f;
        float metallic = 0.05f;
        float emissive = 0.0f;
        bool prim_textured = false;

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
                    roughness = pbr.value("roughnessFactor", roughness);
                    metallic = pbr.value("metallicFactor", metallic);

                    if (pbr.contains("baseColorTexture") && pbr["baseColorTexture"].contains("index")) {
                        const int tex_idx = pbr["baseColorTexture"]["index"].get<int>();
                        if (!out.has_base_color_texture) {
                            if (decode_gltf_image(root, buffers, base_dir, tex_idx, out.base_color_texture, true)) {
                                out.has_base_color_texture = true;
                            }
                        }
                        if (out.has_base_color_texture) {
                            prim_textured = true;
                        }
                    }
                    if (pbr.contains("metallicRoughnessTexture") && pbr["metallicRoughnessTexture"].contains("index")) {
                        const int mr_idx = pbr["metallicRoughnessTexture"]["index"].get<int>();
                        if (!out.has_metallic_roughness_texture) {
                            if (decode_gltf_image(root, buffers, base_dir, mr_idx, out.metallic_roughness_texture, false)) {
                                out.has_metallic_roughness_texture = true;
                            }
                        }
                    }
                }
                if (mat.contains("normalTexture") && mat["normalTexture"].contains("index")) {
                    const int nrm_idx = mat["normalTexture"]["index"].get<int>();
                    if (!out.has_normal_texture) {
                        if (decode_gltf_image(root, buffers, base_dir, nrm_idx, out.normal_texture, false)) {
                            out.has_normal_texture = true;
                        }
                    }
                }
                if (mat.contains("emissiveFactor") && mat["emissiveFactor"].size() == 3) {
                    const glm::vec3 em{
                        mat["emissiveFactor"][0].get<float>(),
                        mat["emissiveFactor"][1].get<float>(),
                        mat["emissiveFactor"][2].get<float>()
                    };
                    emissive = std::max({em.r, em.g, em.b});
                }
            }
        }

        const uint32_t base_vertex = static_cast<uint32_t>(out.mesh.vertices.size());
        out.mesh.vertices.resize(base_vertex + pos_view.count);

        for (size_t i = 0; i < pos_view.count; ++i) {
            Vertex& v = out.mesh.vertices[base_vertex + i];
            float p3[3]{};
            std::memcpy(p3, pos_view.data + i * pos_view.stride, sizeof(p3));
            const glm::vec3 local_pos{p3[0], p3[1], p3[2]};
            // Per glTF 2.0 spec, skinned mesh vertices remain in bind-pose space (joint matrices transform them).
            v.position = apply_skin ? local_pos : glm::vec3(world_xform * glm::vec4(local_pos, 1.0f));

            if (has_nrm) {
                float n3[3]{};
                std::memcpy(n3, nrm_view.data + i * nrm_view.stride, sizeof(n3));
                const glm::vec3 local_n{n3[0], n3[1], n3[2]};
                const glm::vec3 n = apply_skin ? local_n : (normal_mat * local_n);
                const float nlen = glm::length(n);
                v.normal = (nlen > 1e-5f) ? (n / nlen) : glm::vec3(0.0f, 1.0f, 0.0f);
            } else {
                v.normal = glm::vec3(0.0f);
            }

            if (has_uv) {
                float uv2[2]{};
                std::memcpy(uv2, uv_view.data + i * uv_view.stride, sizeof(uv2));
                v.uv = {uv2[0], uv2[1]};
            }

            v.base_color = base_color;
            if (has_col) {
                float c4[4] = {1.0f, 1.0f, 1.0f, 1.0f};
                std::memcpy(c4, col_view.data + i * col_view.stride, sizeof(float) * col_view.components);
                v.base_color *= glm::vec4(c4[0], c4[1], c4[2], c4[3]);
            }

            const float mat_tag = prim_textured ? 4.0f : 0.0f;
            v.material_params = {roughness, metallic, emissive, mat_tag};

            if (apply_skin) {
                if (jnt_view.component_type == 5121) {
                    const uint8_t* jp = jnt_view.data + i * jnt_view.stride;
                    v.joints = {jp[0], jp[1], jp[2], jp[3]};
                } else {
                    uint16_t j4[4]{};
                    std::memcpy(j4, jnt_view.data + i * jnt_view.stride, sizeof(j4));
                    v.joints = {j4[0], j4[1], j4[2], j4[3]};
                }

                glm::vec4 w{0.0f};
                if (wgt_view.component_type == 5126) {
                    float w4[4]{};
                    std::memcpy(w4, wgt_view.data + i * wgt_view.stride, sizeof(w4));
                    w = {w4[0], w4[1], w4[2], w4[3]};
                } else if (wgt_view.component_type == 5121) {
                    const uint8_t* wp = wgt_view.data + i * wgt_view.stride;
                    w = glm::vec4(wp[0], wp[1], wp[2], wp[3]) / 255.0f;
                } else {
                    uint16_t w4[4]{};
                    std::memcpy(w4, wgt_view.data + i * wgt_view.stride, sizeof(w4));
                    w = glm::vec4(w4[0], w4[1], w4[2], w4[3]) / 65535.0f;
                }
                const float wsum = w.x + w.y + w.z + w.w;
                v.weights = (wsum > 1e-5f) ? (w / wsum) : glm::vec4(1.0f, 0.0f, 0.0f, 0.0f);
            }
        }

        const size_t idx_start = out.mesh.indices.size();
        if (prim.contains("indices")) {
            AccessorView idx_view{};
            if (!resolve_accessor(root, buffers, prim["indices"].get<int>(), idx_view) || idx_view.components != 1) {
                continue;
            }
            out.mesh.indices.reserve(idx_start + idx_view.count);
            for (size_t i = 0; i < idx_view.count; ++i) {
                const uint8_t* ptr = idx_view.data + i * idx_view.stride;
                uint32_t idx = 0;
                if (idx_view.component_type == 5121) {
                    idx = *ptr;
                } else if (idx_view.component_type == 5123) {
                    uint16_t v16 = 0;
                    std::memcpy(&v16, ptr, sizeof(v16));
                    idx = v16;
                } else if (idx_view.component_type == 5125) {
                    std::memcpy(&idx, ptr, sizeof(idx));
                } else {
                    continue;
                }
                if (idx < pos_view.count) {
                    out.mesh.indices.push_back(base_vertex + idx);
                }
            }
        } else {
            out.mesh.indices.reserve(idx_start + pos_view.count);
            for (size_t i = 0; i < pos_view.count; ++i) {
                out.mesh.indices.push_back(base_vertex + static_cast<uint32_t>(i));
            }
        }

        // Auto-generate smooth normals if NORMAL attribute was omitted
        if (!has_nrm) {
            for (size_t i = idx_start; i + 2 < out.mesh.indices.size(); i += 3) {
                auto& a = out.mesh.vertices[out.mesh.indices[i]];
                auto& b = out.mesh.vertices[out.mesh.indices[i + 1]];
                auto& c = out.mesh.vertices[out.mesh.indices[i + 2]];
                const glm::vec3 fn = glm::cross(b.position - a.position, c.position - a.position);
                a.normal += fn;
                b.normal += fn;
                c.normal += fn;
            }
            for (size_t i = 0; i < pos_view.count; ++i) {
                auto& v = out.mesh.vertices[base_vertex + i];
                const float nlen = glm::length(v.normal);
                v.normal = (nlen > 1e-5f) ? (v.normal / nlen) : glm::vec3(0.0f, 1.0f, 0.0f);
            }
        }

        out.primitive_count++;
    }
}

void traverse_node(
    const json& root,
    const std::vector<std::vector<uint8_t>>& buffers,
    const std::filesystem::path& base_dir,
    int node_idx,
    const glm::mat4& parent_xform,
    GltfLoadResult& out
) {
    if (!root.contains("nodes") || node_idx < 0 || static_cast<size_t>(node_idx) >= root["nodes"].size()) return;
    const auto& node = root["nodes"][static_cast<size_t>(node_idx)];
    const glm::mat4 world = parent_xform * node_local_matrix(node);

    if (node.contains("mesh")) {
        const bool is_skinned = node.contains("skin");
        process_mesh(root, buffers, base_dir, node["mesh"].get<int>(), world, is_skinned, out);
    }
    if (node.contains("children") && node["children"].is_array()) {
        for (const auto& ch : node["children"]) {
            traverse_node(root, buffers, base_dir, ch.get<int>(), world, out);
        }
    }
}

void parse_skeleton_and_animations(
    const json& root,
    const std::vector<std::vector<uint8_t>>& buffers,
    GltfSkeleton& skel
) {
    if (!root.contains("nodes") || !root.contains("skins") || root["skins"].empty()) return;

    const auto& nodes_j = root["nodes"];
    skel.nodes.resize(nodes_j.size());
    for (size_t i = 0; i < nodes_j.size(); ++i) {
        const auto& nj = nodes_j[i];
        auto& n = skel.nodes[i];
        if (nj.contains("matrix") && nj["matrix"].size() == 16) {
            n.has_matrix = true;
            n.base_local = node_local_matrix(nj);
        } else {
            if (nj.contains("translation") && nj["translation"].size() == 3) {
                n.translation = {nj["translation"][0].get<float>(), nj["translation"][1].get<float>(), nj["translation"][2].get<float>()};
            }
            if (nj.contains("rotation") && nj["rotation"].size() == 4) {
                n.rotation = glm::normalize(glm::quat(
                    nj["rotation"][3].get<float>(),
                    nj["rotation"][0].get<float>(),
                    nj["rotation"][1].get<float>(),
                    nj["rotation"][2].get<float>()
                ));
            }
            if (nj.contains("scale") && nj["scale"].size() == 3) {
                n.scale = {nj["scale"][0].get<float>(), nj["scale"][1].get<float>(), nj["scale"][2].get<float>()};
            }
        }
        if (nj.contains("children") && nj["children"].is_array()) {
            for (const auto& ch : nj["children"]) {
                const int ci = ch.get<int>();
                if (ci >= 0 && static_cast<size_t>(ci) < skel.nodes.size()) {
                    skel.nodes[static_cast<size_t>(ci)].parent = static_cast<int>(i);
                }
            }
        }
    }

    const auto& skin_j = root["skins"][0];
    if (skin_j.contains("joints") && skin_j["joints"].is_array()) {
        for (const auto& jn : skin_j["joints"]) {
            skel.joint_nodes.push_back(jn.get<int>());
        }
    }
    skel.inverse_bind_matrices.assign(skel.joint_nodes.size(), glm::mat4(1.0f));
    if (skin_j.contains("inverseBindMatrices")) {
        AccessorView ibm_view{};
        if (resolve_accessor(root, buffers, skin_j["inverseBindMatrices"].get<int>(), ibm_view) &&
            ibm_view.component_type == 5126 && ibm_view.components == 16) {
            const size_t n = std::min(ibm_view.count, skel.inverse_bind_matrices.size());
            for (size_t i = 0; i < n; ++i) {
                float m16[16]{};
                std::memcpy(m16, ibm_view.data + i * ibm_view.stride, sizeof(m16));
                glm::mat4 m(1.0f);
                for (int c = 0; c < 4; ++c) {
                    for (int r = 0; r < 4; ++r) {
                        m[c][r] = m16[c * 4 + r];
                    }
                }
                skel.inverse_bind_matrices[i] = m;
            }
        }
    }

    if (!root.contains("animations") || !root["animations"].is_array()) return;
    for (const auto& anim_j : root["animations"]) {
        GltfAnimationClip clip;
        clip.name = anim_j.value("name", "clip");

        if (anim_j.contains("samplers") && anim_j["samplers"].is_array()) {
            clip.samplers.resize(anim_j["samplers"].size());
            for (size_t si = 0; si < anim_j["samplers"].size(); ++si) {
                const auto& sj = anim_j["samplers"][si];
                auto& smp = clip.samplers[si];
                smp.step_interpolation = (sj.value("interpolation", "LINEAR") == "STEP");

                AccessorView in_v{}, out_v{};
                if (sj.contains("input") && resolve_accessor(root, buffers, sj["input"].get<int>(), in_v) &&
                    in_v.component_type == 5126 && in_v.components == 1) {
                    smp.times.resize(in_v.count);
                    for (size_t k = 0; k < in_v.count; ++k) {
                        std::memcpy(&smp.times[k], in_v.data + k * in_v.stride, sizeof(float));
                        clip.duration = std::max(clip.duration, smp.times[k]);
                    }
                }
                if (sj.contains("output") && resolve_accessor(root, buffers, sj["output"].get<int>(), out_v) &&
                    out_v.component_type == 5126 && (out_v.components == 3 || out_v.components == 4)) {
                    smp.values.resize(out_v.count, glm::vec4(0.0f));
                    for (size_t k = 0; k < out_v.count; ++k) {
                        float v4[4] = {0.0f, 0.0f, 0.0f, 1.0f};
                        std::memcpy(v4, out_v.data + k * out_v.stride, sizeof(float) * out_v.components);
                        smp.values[k] = {v4[0], v4[1], v4[2], v4[3]};
                    }
                }
            }
        }

        if (anim_j.contains("channels") && anim_j["channels"].is_array()) {
            for (const auto& cj : anim_j["channels"]) {
                if (!cj.contains("target") || !cj.contains("sampler")) continue;
                const auto& tgt = cj["target"];
                if (!tgt.contains("node") || !tgt.contains("path")) continue;

                GltfAnimationChannel ch;
                ch.target_node = tgt["node"].get<int>();
                ch.sampler_index = static_cast<uint32_t>(cj["sampler"].get<int>());
                const std::string path_s = tgt["path"].get<std::string>();
                if (path_s == "translation") ch.path = GltfAnimationChannel::Path::Translation;
                else if (path_s == "rotation") ch.path = GltfAnimationChannel::Path::Rotation;
                else if (path_s == "scale") ch.path = GltfAnimationChannel::Path::Scale;
                else continue;

                if (ch.target_node >= 0 && static_cast<size_t>(ch.target_node) < skel.nodes.size() &&
                    ch.sampler_index < clip.samplers.size()) {
                    clip.channels.push_back(ch);
                }
            }
        }

        if (!clip.channels.empty()) {
            skel.animations.push_back(std::move(clip));
        }
    }
}

void add_skinned_box(
    MeshData& mesh,
    const glm::vec3& center,
    const glm::vec3& half,
    const glm::vec4& color,
    const glm::vec4& mat,
    uint32_t joint_a,
    uint32_t joint_b,
    float weight_b
) {
    const float wa = 1.0f - weight_b;
    struct Face { glm::vec3 n; glm::vec3 p[4]; };
    const Face faces[6] = {
        {{0, 0, 1},  {{-half.x,-half.y, half.z},{ half.x,-half.y, half.z},{ half.x, half.y, half.z},{-half.x, half.y, half.z}}},
        {{0, 0,-1},  {{ half.x,-half.y,-half.z},{-half.x,-half.y,-half.z},{-half.x, half.y,-half.z},{ half.x, half.y,-half.z}}},
        {{1, 0, 0},  {{ half.x,-half.y, half.z},{ half.x,-half.y,-half.z},{ half.x, half.y,-half.z},{ half.x, half.y, half.z}}},
        {{-1,0, 0},  {{-half.x,-half.y,-half.z},{-half.x,-half.y, half.z},{-half.x, half.y, half.z},{-half.x, half.y,-half.z}}},
        {{0, 1, 0},  {{-half.x, half.y, half.z},{ half.x, half.y, half.z},{ half.x, half.y,-half.z},{-half.x, half.y,-half.z}}},
        {{0,-1, 0},  {{-half.x,-half.y,-half.z},{ half.x,-half.y,-half.z},{ half.x,-half.y, half.z},{-half.x,-half.y, half.z}}}
    };
    const glm::vec2 uvs[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (const auto& f : faces) {
        const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
        for (int i = 0; i < 4; ++i) {
            Vertex v{};
            v.position = center + f.p[i];
            v.normal = f.n;
            v.uv = uvs[i];
            v.base_color = color;
            v.material_params = mat;
            v.joints = {joint_a, joint_b, 0u, 0u};
            v.weights = {wa, weight_b, 0.0f, 0.0f};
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

} // namespace

size_t GltfSkeleton::find_clip_index(const std::vector<std::string>& keywords) const {
    if (animations.empty()) return 0;
    for (const auto& kw : keywords) {
        std::string lkw = kw;
        std::transform(lkw.begin(), lkw.end(), lkw.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        for (size_t i = 0; i < animations.size(); ++i) {
            std::string lname = animations[i].name;
            std::transform(lname.begin(), lname.end(), lname.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (lname.find(lkw) != std::string::npos) {
                return i;
            }
        }
    }
    return 0;
}

uint32_t GltfSkeleton::evaluate_into(
    float time_sec,
    SkinningUBO& out_ubo,
    uint32_t joint_offset,
    uint32_t max_joints,
    const glm::mat4& world_xform,
    size_t clip_index
) const {
    if (nodes.empty() || joint_nodes.empty() || joint_offset >= kMaxSkinJoints || max_joints == 0) {
        return 0;
    }

    std::vector<glm::vec3> T(nodes.size());
    std::vector<glm::quat> R(nodes.size());
    std::vector<glm::vec3> S(nodes.size());
    std::vector<bool> animated(nodes.size(), false);
    for (size_t i = 0; i < nodes.size(); ++i) {
        T[i] = nodes[i].translation;
        R[i] = nodes[i].rotation;
        S[i] = nodes[i].scale;
    }

    if (!animations.empty() && clip_index < animations.size()) {
        const auto& clip = animations[clip_index];
        const float t = (clip.duration > 1e-5f) ? std::fmod(std::max(0.0f, time_sec), clip.duration) : 0.0f;

        for (const auto& ch : clip.channels) {
            const auto& smp = clip.samplers[ch.sampler_index];
            if (smp.times.empty() || smp.values.empty()) continue;

            size_t k0 = 0;
            size_t k1 = 0;
            float alpha = 0.0f;
            if (t <= smp.times.front()) {
                k0 = k1 = 0;
            } else if (t >= smp.times.back()) {
                k0 = k1 = smp.times.size() - 1;
            } else {
                auto it = std::upper_bound(smp.times.begin(), smp.times.end(), t);
                k1 = static_cast<size_t>(std::distance(smp.times.begin(), it));
                k0 = (k1 > 0) ? (k1 - 1) : 0;
                const float span = smp.times[k1] - smp.times[k0];
                alpha = (span > 1e-6f && !smp.step_interpolation) ? ((t - smp.times[k0]) / span) : 0.0f;
            }

            const size_t idx0 = std::min(k0, smp.values.size() - 1);
            const size_t idx1 = std::min(k1, smp.values.size() - 1);
            const size_t ni = static_cast<size_t>(ch.target_node);
            animated[ni] = true;

            if (ch.path == GltfAnimationChannel::Path::Translation) {
                T[ni] = glm::mix(glm::vec3(smp.values[idx0]), glm::vec3(smp.values[idx1]), alpha);
            } else if (ch.path == GltfAnimationChannel::Path::Scale) {
                S[ni] = glm::mix(glm::vec3(smp.values[idx0]), glm::vec3(smp.values[idx1]), alpha);
            } else if (ch.path == GltfAnimationChannel::Path::Rotation) {
                const glm::quat q0 = glm::normalize(glm::quat(smp.values[idx0].w, smp.values[idx0].x, smp.values[idx0].y, smp.values[idx0].z));
                const glm::quat q1 = glm::normalize(glm::quat(smp.values[idx1].w, smp.values[idx1].x, smp.values[idx1].y, smp.values[idx1].z));
                R[ni] = glm::normalize(glm::slerp(q0, q1, alpha));
            }
        }
    }

    std::vector<glm::mat4> local_m(nodes.size(), glm::mat4(1.0f));
    for (size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i].has_matrix && !animated[i]) {
            local_m[i] = nodes[i].base_local;
        } else {
            local_m[i] = glm::translate(glm::mat4(1.0f), T[i]) * glm::mat4_cast(R[i]) * glm::scale(glm::mat4(1.0f), S[i]);
        }
    }

    const glm::mat4 combined_root = world_xform * root_transform;
    std::vector<glm::mat4> global_m(nodes.size(), glm::mat4(1.0f));
    std::vector<uint8_t> visited(nodes.size(), 0);
    auto compute_global = [&](auto&& self, size_t idx) -> const glm::mat4& {
        if (visited[idx]) return global_m[idx];
        visited[idx] = 1;
        if (nodes[idx].parent >= 0 && static_cast<size_t>(nodes[idx].parent) < nodes.size()) {
            global_m[idx] = self(self, static_cast<size_t>(nodes[idx].parent)) * local_m[idx];
        } else {
            global_m[idx] = combined_root * local_m[idx];
        }
        return global_m[idx];
    };

    const uint32_t avail = std::min(max_joints, kMaxSkinJoints - joint_offset);
    const uint32_t count = static_cast<uint32_t>(std::min(joint_nodes.size(), static_cast<size_t>(avail)));
    for (uint32_t j = 0; j < count; ++j) {
        const int ni = joint_nodes[j];
        if (ni < 0 || static_cast<size_t>(ni) >= nodes.size()) {
            out_ubo.joint_matrices[joint_offset + j] = combined_root;
            continue;
        }
        const glm::mat4& gm = compute_global(compute_global, static_cast<size_t>(ni));
        const glm::mat4& ibm = (j < inverse_bind_matrices.size()) ? inverse_bind_matrices[j] : glm::mat4(1.0f);
        out_ubo.joint_matrices[joint_offset + j] = gm * ibm;
    }
    return count;
}

void GltfSkeleton::evaluate(float time_sec, SkinningUBO& out_ubo, size_t clip_index) const {
    for (uint32_t i = 0; i < kMaxSkinJoints; ++i) {
        out_ubo.joint_matrices[i] = glm::mat4(1.0f);
    }
    evaluate_into(time_sec, out_ubo, 0u, kMaxSkinJoints, glm::mat4(1.0f), clip_index);
}

uint32_t GltfSkeleton::evaluate_humanoid_22(
    const Humanoid22PoseInput& pose,
    SkinningUBO& out_ubo,
    uint32_t joint_offset,
    uint32_t max_joints,
    const glm::mat4& world_xform
) const {
    if (nodes.size() < kHumanoid22JointCount || joint_nodes.size() < kHumanoid22JointCount ||
        joint_offset >= kMaxSkinJoints || max_joints == 0) {
        return 0;
    }

    auto euler_xyz = [](float rx, float ry, float rz) -> glm::quat {
        const glm::quat qx = glm::angleAxis(rx, glm::vec3(1.0f, 0.0f, 0.0f));
        const glm::quat qy = glm::angleAxis(ry, glm::vec3(0.0f, 1.0f, 0.0f));
        const glm::quat qz = glm::angleAxis(rz, glm::vec3(0.0f, 0.0f, 1.0f));
        return glm::normalize(qy * qx * qz);
    };

    const float t = pose.time_sec + pose.phase_offset;
    const float breath = std::sin(t * 2.2f);
    const float idle_sway = std::sin(t * 1.15f);
    const float mv = std::clamp(pose.move_blend, 0.0f, 1.0f);
    const float wu = std::clamp(pose.windup_alpha, 0.0f, 1.0f);
    const float sl = std::clamp(pose.slash_alpha, 0.0f, 1.0f);
    const float bl = std::clamp(pose.block_alpha, 0.0f, 1.0f);
    const float st = std::clamp(pose.stagger_alpha, 0.0f, 1.0f);
    const float ex = std::clamp(pose.exposed_alpha, 0.0f, 1.0f);
    const float fl = std::clamp(pose.hit_flinch, 0.0f, 1.0f);
    const float heavy = pose.is_boss ? 1.18f : 1.0f;

    const float s_walk = std::sin(pose.move_phase);
    const float c_walk = std::cos(pose.move_phase);

    std::array<glm::vec3, kHumanoid22JointCount> T_delta{};
    std::array<glm::quat, kHumanoid22JointCount> R{};
    for (uint32_t i = 0; i < kHumanoid22JointCount; ++i) {
        T_delta[i] = glm::vec3(0.0f);
        R[i] = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    }

    // 0. Pelvis: stride bob, hip twist, combat drop & exposed kneeling
    const float bob_y = (std::abs(s_walk) * 0.055f - 0.025f) * mv + breath * 0.010f * (1.0f - mv);
    const float drop_y = -0.06f * wu - 0.05f * bl - 0.34f * ex - 0.04f * st;
    const float pelvis_yaw = s_walk * 0.16f * mv - 0.34f * wu + 0.42f * sl - 0.14f * bl;
    const float pelvis_pitch = 0.10f * mv + 0.14f * ex - 0.12f * st - 0.10f * fl;
    const float pelvis_roll = c_walk * 0.05f * mv + pose.strafe_dir * 0.08f * mv;
    T_delta[H22_Pelvis] = glm::vec3(0.0f, bob_y + drop_y, 0.05f * sl - 0.06f * st);
    R[H22_Pelvis] = euler_xyz(pelvis_pitch, pelvis_yaw, pelvis_roll);

    // 1-2. SpineLower & SpineUpper: counter-twist, breathing, combat coil & cleave follow-through
    const float spine_pitch = 0.08f * mv + 0.03f * breath + (pose.unblockable ? -0.22f : -0.10f) * wu
                            + 0.24f * sl + 0.12f * bl - 0.28f * st - 0.22f * fl + 0.32f * ex;
    const float spine_yaw = -s_walk * 0.14f * mv - 0.45f * wu + 0.62f * sl + 0.18f * bl + 0.14f * fl;
    const float spine_roll = -c_walk * 0.04f * mv + 0.06f * wu - 0.08f * sl;
    R[H22_SpineLower] = euler_xyz(spine_pitch * 0.45f, spine_yaw * 0.45f, spine_roll * 0.5f);
    R[H22_SpineUpper] = euler_xyz(spine_pitch * 0.55f + 0.04f * breath, spine_yaw * 0.55f, spine_roll * 0.5f);

    // 3-4. Neck & Head: target tracking counter-yaw, subtle scan, stagger recoil, exposed slump
    const float neck_pitch = -0.05f * mv + 0.04f * breath - 0.16f * st - 0.15f * fl + 0.28f * ex + 0.06f * bl;
    const float head_yaw = -spine_yaw * 0.55f + idle_sway * 0.07f * (1.0f - mv) * (1.0f - wu);
    R[H22_Neck] = euler_xyz(neck_pitch * 0.45f, head_yaw * 0.4f, 0.0f);
    R[H22_Head] = euler_xyz(neck_pitch * 0.55f, head_yaw * 0.6f, -0.05f * bl + 0.12f * fl);

    // 5-8. Left Arm (off-hand / guard / counterbalance / mage channeling)
    const float l_arm_walk = s_walk * 0.52f * mv;
    const float l_clav_z = 0.06f + 0.04f * breath + 0.14f * bl + 0.18f * st;
    const float l_up_x = -0.18f + l_arm_walk - 0.55f * wu - 0.25f * sl - 0.95f * bl - 0.45f * st + 0.25f * ex
                       - (pose.is_ranged ? (0.85f * wu + 0.55f * sl) : 0.0f);
    const float l_up_y = 0.12f + 0.35f * wu - 0.45f * sl + 0.58f * bl;
    const float l_up_z = 0.14f + 0.12f * heavy + 0.22f * wu + 0.38f * st + 0.10f * ex;
    const float l_fore_x = -0.42f - 0.25f * mv - 0.45f * wu - 0.85f * bl + 0.22f * st;
    const float l_hand_x = -0.12f - 0.20f * bl + 0.18f * wu;
    R[H22_ClavicleL] = euler_xyz(-0.04f * bl, 0.08f * bl, l_clav_z);
    R[H22_UpperArmL] = euler_xyz(l_up_x, l_up_y, l_up_z);
    R[H22_ForearmL]  = euler_xyz(l_fore_x, 0.20f * bl, 0.05f);
    R[H22_HandL]     = euler_xyz(l_hand_x, 0.15f * bl, -0.10f * wu);

    // 9-13. Right Arm & WeaponTip (primary melee sword arm / staff casting arm)
    const float r_arm_walk = -s_walk * 0.52f * mv;
    const float r_wu_pitch = pose.unblockable ? -2.05f : -1.35f;
    const float r_wu_yaw   = pose.unblockable ? -0.20f : -0.78f;
    const float r_wu_roll  = pose.unblockable ? -0.25f : -0.55f;
    const float r_sl_pitch = pose.unblockable ? 0.65f : -0.35f;
    const float r_sl_yaw   = pose.unblockable ? 0.35f : 1.05f;
    const float r_clav_z = -0.06f - 0.04f * breath - 0.22f * wu - 0.14f * bl - 0.18f * st;
    const float r_up_x = -0.22f + r_arm_walk + r_wu_pitch * wu + r_sl_pitch * sl - 0.88f * bl - 0.35f * st + 0.28f * ex
                       - (pose.is_ranged ? (0.45f * wu + 0.40f * sl) : 0.0f);
    const float r_up_y = -0.10f + r_wu_yaw * wu + r_sl_yaw * sl - 0.52f * bl;
    const float r_up_z = -0.14f - 0.12f * heavy + r_wu_roll * wu + 0.15f * sl - 0.35f * st - 0.10f * ex;
    const float r_fore_x = -0.48f - 0.20f * mv - 0.65f * wu + 0.32f * sl - 0.72f * bl + 0.25f * st;
    const float r_hand_x = -0.15f - 0.35f * wu + 0.42f * sl - 0.18f * bl;
    const float r_weap_x = -0.08f - 0.28f * wu + 0.52f * sl;
    R[H22_ClavicleR]  = euler_xyz(-0.18f * wu, -0.18f * wu + 0.18f * sl, r_clav_z);
    R[H22_UpperArmR]  = euler_xyz(r_up_x, r_up_y, r_up_z);
    R[H22_ForearmR]   = euler_xyz(r_fore_x, -0.22f * bl + 0.25f * sl, -0.06f);
    R[H22_HandR]      = euler_xyz(r_hand_x, -0.18f * wu + 0.24f * sl, 0.12f * wu);
    R[H22_WeaponTipR] = euler_xyz(r_weap_x, 0.15f * sl, 0.08f * sl);

    // 14-17. Left Leg (Thigh, Knee/Shin, Ankle/Foot, Toe)
    const float l_thigh_walk = -s_walk * 0.64f * mv;
    const float l_knee_walk  = std::max(0.0f, c_walk) * 0.88f * mv + 0.10f * mv;
    const float l_foot_walk  = -c_walk * 0.28f * mv;
    const float l_toe_walk   = std::max(0.0f, -s_walk) * 0.32f * mv;
    R[H22_ThighL] = euler_xyz(l_thigh_walk - 0.28f * wu - 0.34f * sl - 0.16f * bl - 1.05f * ex, 0.06f * bl, 0.05f * heavy + 0.08f * bl);
    R[H22_ShinL]  = euler_xyz(l_knee_walk  + 0.32f * wu + 0.38f * sl + 0.24f * bl + 1.48f * ex + 0.18f * st, 0.0f, 0.0f);
    R[H22_FootL]  = euler_xyz(l_foot_walk  - 0.12f * wu - 0.14f * sl - 0.10f * bl - 0.38f * ex, 0.0f, 0.0f);
    R[H22_ToeL]   = euler_xyz(l_toe_walk   + 0.12f * sl + 0.22f * ex, 0.0f, 0.0f);

    // 18-21. Right Leg (opposite phase stride, rear combat anchor, kneeling)
    const float r_thigh_walk = s_walk * 0.64f * mv;
    const float r_knee_walk  = std::max(0.0f, -c_walk) * 0.88f * mv + 0.10f * mv;
    const float r_foot_walk  = c_walk * 0.28f * mv;
    const float r_toe_walk   = std::max(0.0f, s_walk) * 0.32f * mv;
    R[H22_ThighR] = euler_xyz(r_thigh_walk + 0.24f * wu + 0.28f * sl + 0.14f * bl - 0.92f * ex, -0.06f * bl, -0.05f * heavy - 0.08f * bl);
    R[H22_ShinR]  = euler_xyz(r_knee_walk  + 0.18f * wu + 0.22f * sl + 0.20f * bl + 1.38f * ex + 0.18f * st, 0.0f, 0.0f);
    R[H22_FootR]  = euler_xyz(r_foot_walk  + 0.14f * wu + 0.16f * sl - 0.10f * bl - 0.35f * ex, 0.0f, 0.0f);
    R[H22_ToeR]   = euler_xyz(r_toe_walk   + 0.18f * wu + 0.20f * ex, 0.0f, 0.0f);

    // Hierarchical forward kinematics (nodes are topologically ordered 0..21)
    const glm::mat4 combined_root = world_xform * root_transform;
    std::array<glm::mat4, kHumanoid22JointCount> global_m{};
    for (uint32_t j = 0; j < kHumanoid22JointCount; ++j) {
        const glm::mat4 local = glm::translate(glm::mat4(1.0f), nodes[j].translation + T_delta[j]) * glm::mat4_cast(R[j]);
        const int p = nodes[j].parent;
        if (p >= 0 && static_cast<uint32_t>(p) < j) {
            global_m[j] = global_m[static_cast<size_t>(p)] * local;
        } else {
            global_m[j] = combined_root * local;
        }
    }

    const uint32_t avail = std::min(max_joints, kMaxSkinJoints - joint_offset);
    const uint32_t count = std::min<uint32_t>(kHumanoid22JointCount, avail);
    for (uint32_t j = 0; j < count; ++j) {
        const glm::mat4& ibm = (j < inverse_bind_matrices.size()) ? inverse_bind_matrices[j] : glm::mat4(1.0f);
        out_ubo.joint_matrices[joint_offset + j] = global_m[j] * ibm;
    }
    return count;
}

GltfLoadResult GltfLoader::load_file(const std::filesystem::path& path) {
    GltfLoadResult res;
    if (!std::filesystem::exists(path)) {
        res.error = "File does not exist: " + path.string();
        return res;
    }

    std::vector<uint8_t> raw;
    if (!read_file_bytes(path, raw)) {
        res.error = "Failed to read file bytes: " + path.string();
        return res;
    }

    json root;
    std::vector<std::vector<uint8_t>> buffers;
    const std::filesystem::path base_dir = path.parent_path();

    // Detect binary glTF (.glb) via magic "glTF" (0x46546C67)
    if (raw.size() >= 20 && read_u32_le(raw.data()) == 0x46546C67u) {
        const uint32_t version = read_u32_le(raw.data() + 4);
        const uint32_t length = read_u32_le(raw.data() + 8);
        if (version != 2 || length > raw.size()) {
            res.error = "Unsupported GLB version or truncated file.";
            return res;
        }

        size_t offset = 12;
        bool found_json = false;
        while (offset + 8 <= length) {
            const uint32_t chunk_len = read_u32_le(raw.data() + offset);
            const uint32_t chunk_type = read_u32_le(raw.data() + offset + 4);
            offset += 8;
            if (offset + chunk_len > length) break;

            if (chunk_type == 0x4E4F534Au) { // "JSON"
                try {
                    root = json::parse(raw.begin() + static_cast<std::ptrdiff_t>(offset),
                                       raw.begin() + static_cast<std::ptrdiff_t>(offset + chunk_len));
                    found_json = true;
                } catch (const std::exception& e) {
                    res.error = std::string("GLB JSON parse error: ") + e.what();
                    return res;
                }
            } else if (chunk_type == 0x004E4942u) { // "BIN\0"
                buffers.emplace_back(raw.begin() + static_cast<std::ptrdiff_t>(offset),
                                     raw.begin() + static_cast<std::ptrdiff_t>(offset + chunk_len));
            }
            offset += chunk_len;
        }
        if (!found_json) {
            res.error = "GLB missing JSON chunk.";
            return res;
        }
    } else {
        try {
            root = json::parse(raw.begin(), raw.end());
        } catch (const std::exception& e) {
            res.error = std::string("glTF JSON parse error: ") + e.what();
            return res;
        }
    }

    if (root.contains("buffers") && root["buffers"].is_array()) {
        const size_t needed = root["buffers"].size();
        if (buffers.size() < needed) buffers.resize(needed);
        for (size_t i = 0; i < needed; ++i) {
            if (!buffers[i].empty()) continue;
            const auto& bj = root["buffers"][i];
            if (bj.contains("uri") && bj["uri"].is_string()) {
                const std::string uri = bj["uri"].get<std::string>();
                if (uri.rfind("data:", 0) == 0) {
                    if (!decode_base64_data_uri(uri, buffers[i])) {
                        res.error = "Failed to decode embedded base64 glTF buffer.";
                        return res;
                    }
                    continue;
                }
                const auto bin_path = base_dir / uri;
                if (!read_file_bytes(bin_path, buffers[i])) {
                    res.error = "Failed to read external glTF buffer: " + bin_path.string();
                    return res;
                }
            }
        }
    }

    parse_skeleton_and_animations(root, buffers, res.skeleton);

    if (root.contains("scenes") && !root["scenes"].empty()) {
        const int scene_idx = root.value("scene", 0);
        const auto& sc = root["scenes"][static_cast<size_t>(std::max(0, scene_idx))];
        if (sc.contains("nodes") && sc["nodes"].is_array()) {
            for (const auto& nid : sc["nodes"]) {
                traverse_node(root, buffers, base_dir, nid.get<int>(), glm::mat4(1.0f), res);
            }
        }
    } else if (root.contains("meshes") && !root["meshes"].empty()) {
        for (size_t mi = 0; mi < root["meshes"].size(); ++mi) {
            process_mesh(root, buffers, base_dir, static_cast<int>(mi), glm::mat4(1.0f), false, res);
        }
    }

    if (res.mesh.vertices.empty() || res.mesh.indices.empty()) {
        res.error = "glTF contained no renderable triangle primitives.";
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

    const float height = std::max(bmax.y - bmin.y, 1e-4f);
    const float scale = target_height / height;
    const glm::vec3 bottom_center{(bmin.x + bmax.x) * 0.5f, bmin.y, (bmin.z + bmax.z) * 0.5f};

    for (auto& v : mesh.vertices) {
        v.position = (v.position - bottom_center) * scale + ground_anchor;
    }
}

void GltfLoader::normalize_and_ground(GltfLoadResult& asset, float target_height, const glm::vec3& ground_anchor) {
    if (!asset.skeleton.has_skin()) {
        normalize_and_ground(asset.mesh, target_height, ground_anchor);
        return;
    }
    if (asset.mesh.vertices.empty()) return;

    // Evaluate rest-pose joint matrices (with identity root_transform) so Mixamo/Blender cm-scale
    // armature node transforms are accounted for accurately when computing character height.
    GltfSkeleton rest_skel = asset.skeleton;
    rest_skel.root_transform = glm::mat4(1.0f);
    rest_skel.animations.clear();
    SkinningUBO rest_ubo{};
    rest_skel.evaluate(0.0f, rest_ubo, 0);

    glm::vec3 bmin(std::numeric_limits<float>::max());
    glm::vec3 bmax(std::numeric_limits<float>::lowest());
    for (const auto& v : asset.mesh.vertices) {
        glm::vec3 p = v.position;
        const float wsum = v.weights.x + v.weights.y + v.weights.z + v.weights.w;
        if (wsum > 1e-4f) {
            const glm::vec4 w = v.weights / wsum;
            const glm::mat4 sm =
                w.x * rest_ubo.joint_matrices[std::min(v.joints.x, kMaxSkinJoints - 1u)] +
                w.y * rest_ubo.joint_matrices[std::min(v.joints.y, kMaxSkinJoints - 1u)] +
                w.z * rest_ubo.joint_matrices[std::min(v.joints.z, kMaxSkinJoints - 1u)] +
                w.w * rest_ubo.joint_matrices[std::min(v.joints.w, kMaxSkinJoints - 1u)];
            p = glm::vec3(sm * glm::vec4(v.position, 1.0f));
        }
        bmin = glm::min(bmin, p);
        bmax = glm::max(bmax, p);
    }

    const float height = std::max(bmax.y - bmin.y, 1e-4f);
    const float scale = target_height / height;
    const glm::vec3 bottom_center{(bmin.x + bmax.x) * 0.5f, bmin.y, (bmin.z + bmax.z) * 0.5f};

    asset.skeleton.root_transform =
        glm::translate(glm::mat4(1.0f), ground_anchor) *
        glm::scale(glm::mat4(1.0f), glm::vec3(scale)) *
        glm::translate(glm::mat4(1.0f), -bottom_center);
}

bool GltfLoader::auto_rig_humanoid_22(GltfLoadResult& asset) {
    if (asset.mesh.vertices.empty()) return false;

    // If mesh had a sparse/partial rig (< 20 joints), bake it to rest pose first before synthesizing 22 joints
    if (asset.skeleton.has_skin()) {
        bake_rest_pose(asset);
    }

    glm::vec3 bmin(std::numeric_limits<float>::max());
    glm::vec3 bmax(std::numeric_limits<float>::lowest());
    for (const auto& v : asset.mesh.vertices) {
        bmin = glm::min(bmin, v.position);
        bmax = glm::max(bmax, v.position);
    }

    const float H = std::max(bmax.y - bmin.y, 0.5f);
    const float cx = 0.5f * (bmin.x + bmax.x);
    const float cz = 0.5f * (bmin.z + bmax.z);
    const float y0 = bmin.y;
    const float half_w = std::max(0.24f * H, 0.5f * (bmax.x - bmin.x));
    const float shoulder_x = std::min(half_w * 0.44f, 0.21f * H);
    const float elbow_x    = std::min(half_w * 0.62f, 0.27f * H);
    const float hand_x     = std::min(half_w * 0.72f, 0.30f * H);
    const float hip_x      = std::min(half_w * 0.24f, 0.105f * H);

    // 22 anatomical joint positions in rest pose (+X = character Left, -X = character Right, +Z = Forward)
    std::array<glm::vec3, kHumanoid22JointCount> jpos{};
    jpos[H22_Pelvis]     = {cx,              y0 + 0.51f * H, cz};
    jpos[H22_SpineLower] = {cx,              y0 + 0.61f * H, cz};
    jpos[H22_SpineUpper] = {cx,              y0 + 0.73f * H, cz};
    jpos[H22_Neck]       = {cx,              y0 + 0.82f * H, cz};
    jpos[H22_Head]       = {cx,              y0 + 0.90f * H, cz};

    jpos[H22_ClavicleL]  = {cx + 0.08f * H,  y0 + 0.78f * H, cz};
    jpos[H22_UpperArmL]  = {cx + shoulder_x, y0 + 0.77f * H, cz};
    jpos[H22_ForearmL]   = {cx + elbow_x,    y0 + 0.62f * H, cz + 0.02f * H};
    jpos[H22_HandL]      = {cx + hand_x,     y0 + 0.49f * H, cz + 0.05f * H};

    jpos[H22_ClavicleR]  = {cx - 0.08f * H,  y0 + 0.78f * H, cz};
    jpos[H22_UpperArmR]  = {cx - shoulder_x, y0 + 0.77f * H, cz};
    jpos[H22_ForearmR]   = {cx - elbow_x,    y0 + 0.62f * H, cz + 0.02f * H};
    jpos[H22_HandR]      = {cx - hand_x,     y0 + 0.49f * H, cz + 0.05f * H};
    jpos[H22_WeaponTipR] = {cx - hand_x,     y0 + 0.48f * H, cz + 0.28f * H};

    jpos[H22_ThighL]     = {cx + hip_x,      y0 + 0.48f * H, cz};
    jpos[H22_ShinL]      = {cx + hip_x,      y0 + 0.26f * H, cz};
    jpos[H22_FootL]      = {cx + hip_x,      y0 + 0.06f * H, cz + 0.02f * H};
    jpos[H22_ToeL]       = {cx + hip_x,      y0 + 0.02f * H, cz + 0.11f * H};

    jpos[H22_ThighR]     = {cx - hip_x,      y0 + 0.48f * H, cz};
    jpos[H22_ShinR]      = {cx - hip_x,      y0 + 0.26f * H, cz};
    jpos[H22_FootR]      = {cx - hip_x,      y0 + 0.06f * H, cz + 0.02f * H};
    jpos[H22_ToeR]       = {cx - hip_x,      y0 + 0.02f * H, cz + 0.11f * H};

    const std::array<int, kHumanoid22JointCount> parents = {
        -1,             // H22_Pelvis
        H22_Pelvis,     // H22_SpineLower
        H22_SpineLower, // H22_SpineUpper
        H22_SpineUpper, // H22_Neck
        H22_Neck,       // H22_Head
        H22_SpineUpper, // H22_ClavicleL
        H22_ClavicleL,  // H22_UpperArmL
        H22_UpperArmL,  // H22_ForearmL
        H22_ForearmL,   // H22_HandL
        H22_SpineUpper, // H22_ClavicleR
        H22_ClavicleR,  // H22_UpperArmR
        H22_UpperArmR,  // H22_ForearmR
        H22_ForearmR,   // H22_HandR
        H22_HandR,      // H22_WeaponTipR
        H22_Pelvis,     // H22_ThighL
        H22_ThighL,     // H22_ShinL
        H22_ShinL,      // H22_FootL
        H22_FootL,      // H22_ToeL
        H22_Pelvis,     // H22_ThighR
        H22_ThighR,     // H22_ShinR
        H22_ShinR,      // H22_FootR
        H22_FootR       // H22_ToeR
    };

    // Capsule segment endpoints for smooth anatomical skinning weights
    struct BoneSeg {
        glm::vec3 a;
        glm::vec3 b;
        float sigma;
        int side;   // 0 = center, +1 = left (+X), -1 = right (-X)
        int region; // 0 = torso/head, 1 = arm, 2 = leg
    };
    std::array<BoneSeg, kHumanoid22JointCount> segs{};
    const float s_core = 0.085f * H;
    const float s_limb = 0.068f * H;
    segs[H22_Pelvis]     = {jpos[H22_Pelvis] - glm::vec3(0, 0.04f * H, 0), jpos[H22_SpineLower], s_core, 0, 0};
    segs[H22_SpineLower] = {jpos[H22_SpineLower], jpos[H22_SpineUpper], s_core, 0, 0};
    segs[H22_SpineUpper] = {jpos[H22_SpineUpper], jpos[H22_Neck], s_core, 0, 0};
    segs[H22_Neck]       = {jpos[H22_Neck], jpos[H22_Head], 0.060f * H, 0, 0};
    segs[H22_Head]       = {jpos[H22_Head], jpos[H22_Head] + glm::vec3(0, 0.11f * H, 0), 0.095f * H, 0, 0};

    segs[H22_ClavicleL]  = {jpos[H22_ClavicleL], jpos[H22_UpperArmL], s_limb, +1, 1};
    segs[H22_UpperArmL]  = {jpos[H22_UpperArmL], jpos[H22_ForearmL], s_limb, +1, 1};
    segs[H22_ForearmL]   = {jpos[H22_ForearmL], jpos[H22_HandL], s_limb, +1, 1};
    segs[H22_HandL]      = {jpos[H22_HandL], jpos[H22_HandL] + glm::vec3(0.03f * H, -0.05f * H, 0.05f * H), s_limb, +1, 1};

    segs[H22_ClavicleR]  = {jpos[H22_ClavicleR], jpos[H22_UpperArmR], s_limb, -1, 1};
    segs[H22_UpperArmR]  = {jpos[H22_UpperArmR], jpos[H22_ForearmR], s_limb, -1, 1};
    segs[H22_ForearmR]   = {jpos[H22_ForearmR], jpos[H22_HandR], s_limb, -1, 1};
    segs[H22_HandR]      = {jpos[H22_HandR], jpos[H22_HandR] + glm::vec3(-0.03f * H, -0.04f * H, 0.08f * H), s_limb, -1, 1};
    segs[H22_WeaponTipR] = {jpos[H22_HandR] + glm::vec3(0, 0, 0.08f * H), jpos[H22_WeaponTipR] + glm::vec3(0, 0, 0.18f * H), 0.085f * H, -1, 1};

    segs[H22_ThighL]     = {jpos[H22_ThighL], jpos[H22_ShinL], s_limb, +1, 2};
    segs[H22_ShinL]      = {jpos[H22_ShinL], jpos[H22_FootL], s_limb, +1, 2};
    segs[H22_FootL]      = {jpos[H22_FootL], jpos[H22_ToeL], 0.055f * H, +1, 2};
    segs[H22_ToeL]       = {jpos[H22_ToeL], jpos[H22_ToeL] + glm::vec3(0, 0, 0.06f * H), 0.050f * H, +1, 2};

    segs[H22_ThighR]     = {jpos[H22_ThighR], jpos[H22_ShinR], s_limb, -1, 2};
    segs[H22_ShinR]      = {jpos[H22_ShinR], jpos[H22_FootR], s_limb, -1, 2};
    segs[H22_FootR]      = {jpos[H22_FootR], jpos[H22_ToeR], 0.055f * H, -1, 2};
    segs[H22_ToeR]       = {jpos[H22_ToeR], jpos[H22_ToeR] + glm::vec3(0, 0, 0.06f * H), 0.050f * H, -1, 2};

    auto point_seg_dist = [](const glm::vec3& p, const glm::vec3& a, const glm::vec3& b) -> float {
        const glm::vec3 ab = b - a;
        const float len2 = glm::dot(ab, ab);
        if (len2 < 1e-8f) return glm::length(p - a);
        const float u = std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f);
        return glm::length(p - (a + ab * u));
    };

    // Populate GltfSkeleton with 22 nodes & inverse bind matrices
    GltfSkeleton skel;
    skel.nodes.resize(kHumanoid22JointCount);
    skel.joint_nodes.resize(kHumanoid22JointCount);
    skel.inverse_bind_matrices.resize(kHumanoid22JointCount);
    skel.root_transform = glm::mat4(1.0f);
    skel.is_procedural_humanoid_22 = true;

    for (uint32_t j = 0; j < kHumanoid22JointCount; ++j) {
        skel.nodes[j].parent = parents[j];
        skel.nodes[j].translation = (parents[j] >= 0) ? (jpos[j] - jpos[static_cast<size_t>(parents[j])]) : jpos[j];
        skel.nodes[j].rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        skel.nodes[j].scale = glm::vec3(1.0f);
        skel.joint_nodes[j] = static_cast<int>(j);
        skel.inverse_bind_matrices[j] = glm::translate(glm::mat4(1.0f), -jpos[j]);
    }
    asset.skeleton = std::move(skel);

    // Assign smooth top-4 linear-blend skinning weights to every vertex
    for (auto& v : asset.mesh.vertices) {
        const float rel_x = v.position.x - cx;
        const float rel_y = (v.position.y - y0) / H;
        const float abs_x = std::abs(rel_x);
        const int v_side = (rel_x >= 0.0f) ? +1 : -1;

        uint32_t top_j[4] = {0u, 0u, 0u, 0u};
        float top_w[4] = {0.0f, 0.0f, 0.0f, 0.0f};

        for (uint32_t j = 0; j < kHumanoid22JointCount; ++j) {
            float d = point_seg_dist(v.position, segs[j].a, segs[j].b);

            // Prevent cross-leg or cross-arm bleeding across the sagittal plane
            if (segs[j].side != 0 && segs[j].side != v_side && abs_x > 0.015f * H) {
                d += 0.45f * H;
            }
            // Keep torso/head clean from arm pull, and outer arms clean from torso/leg pull
            if (segs[j].region == 1 && rel_y > 0.44f && abs_x < shoulder_x * 0.62f) {
                d += 0.24f * H;
            }
            if (segs[j].region == 0 && rel_y > 0.44f && abs_x > shoulder_x * 0.92f) {
                d += 0.22f * H;
            }
            if (segs[j].region == 2 && rel_y > 0.56f) {
                d += 0.35f * H;
            }
            if (segs[j].region == 1 && rel_y < 0.36f) {
                d += 0.32f * H;
            }

            const float inv_s = 1.0f / std::max(segs[j].sigma, 1e-4f);
            const float w = std::exp(-(d * inv_s) * (d * inv_s));

            // Insert into sorted top-4
            if (w > top_w[3]) {
                top_w[3] = w;
                top_j[3] = j;
                for (int k = 3; k > 0 && top_w[k] > top_w[k - 1]; --k) {
                    std::swap(top_w[k], top_w[k - 1]);
                    std::swap(top_j[k], top_j[k - 1]);
                }
            }
        }

        const float wsum = top_w[0] + top_w[1] + top_w[2] + top_w[3];
        if (wsum > 1e-6f) {
            v.joints = {top_j[0], top_j[1], top_j[2], top_j[3]};
            v.weights = {top_w[0] / wsum, top_w[1] / wsum, top_w[2] / wsum, top_w[3] / wsum};
        } else {
            v.joints = {H22_Pelvis, 0u, 0u, 0u};
            v.weights = {1.0f, 0.0f, 0.0f, 0.0f};
        }
    }

    return true;
}

void GltfLoader::bake_rest_pose(GltfLoadResult& asset) {
    if (!asset.skeleton.has_skin() || asset.mesh.vertices.empty()) return;

    GltfSkeleton rest_skel = asset.skeleton;
    rest_skel.animations.clear();
    SkinningUBO rest_ubo{};
    rest_skel.evaluate(0.0f, rest_ubo, 0);

    for (auto& v : asset.mesh.vertices) {
        const float wsum = v.weights.x + v.weights.y + v.weights.z + v.weights.w;
        if (wsum > 1e-4f) {
            const glm::vec4 w = v.weights / wsum;
            const glm::mat4 sm =
                w.x * rest_ubo.joint_matrices[std::min(v.joints.x, kMaxSkinJoints - 1u)] +
                w.y * rest_ubo.joint_matrices[std::min(v.joints.y, kMaxSkinJoints - 1u)] +
                w.z * rest_ubo.joint_matrices[std::min(v.joints.z, kMaxSkinJoints - 1u)] +
                w.w * rest_ubo.joint_matrices[std::min(v.joints.w, kMaxSkinJoints - 1u)];
            v.position = glm::vec3(sm * glm::vec4(v.position, 1.0f));
            const glm::vec3 n = glm::mat3(sm) * v.normal;
            const float nlen = glm::length(n);
            v.normal = (nlen > 1e-5f) ? (n / nlen) : glm::vec3(0.0f, 1.0f, 0.0f);
        }
        v.joints = {0u, 0u, 0u, 0u};
        v.weights = {0.0f, 0.0f, 0.0f, 0.0f};
    }
}

void GltfLoader::append_mesh(MeshData& dst, const MeshData& src) {
    const uint32_t offset = static_cast<uint32_t>(dst.vertices.size());
    dst.vertices.insert(dst.vertices.end(), src.vertices.begin(), src.vertices.end());
    dst.indices.reserve(dst.indices.size() + src.indices.size());
    for (uint32_t idx : src.indices) {
        dst.indices.push_back(offset + idx);
    }
}

GltfLoadResult GltfLoader::build_demo_arcane_sentinel(const glm::vec3& ground_anchor) {
    GltfLoadResult res;
    res.ok = true;
    res.primitive_count = 3;

    // 64x64 procedural obsidian & azure rune texture (tests uGltfAlbedo sampling path end-to-end)
    res.has_base_color_texture = true;
    res.base_color_texture.width = 64;
    res.base_color_texture.height = 64;
    res.base_color_texture.srgb = true;
    res.base_color_texture.rgba.resize(64u * 64u * 4u);
    for (uint32_t y = 0; y < 64; ++y) {
        for (uint32_t x = 0; x < 64; ++x) {
            const bool border = (x < 4 || x >= 60 || y < 4 || y >= 60);
            const bool rune = ((x == 31 || x == 32) && y > 12 && y < 52) ||
                              ((y == 24 || y == 40) && x > 18 && x < 46);
            const size_t idx = (static_cast<size_t>(y) * 64u + x) * 4u;
            if (rune) {
                res.base_color_texture.rgba[idx + 0] = 68;
                res.base_color_texture.rgba[idx + 1] = 205;
                res.base_color_texture.rgba[idx + 2] = 255;
            } else if (border) {
                res.base_color_texture.rgba[idx + 0] = 155;
                res.base_color_texture.rgba[idx + 1] = 140;
                res.base_color_texture.rgba[idx + 2] = 110;
            } else {
                const uint8_t shade = static_cast<uint8_t>(42 + ((x ^ y) & 15));
                res.base_color_texture.rgba[idx + 0] = shade;
                res.base_color_texture.rgba[idx + 1] = static_cast<uint8_t>(shade + 6);
                res.base_color_texture.rgba[idx + 2] = static_cast<uint8_t>(shade + 16);
            }
            res.base_color_texture.rgba[idx + 3] = 255;
        }
    }

    // 3-bone hierarchy: 0=root plinth, 1=torso/obelisk (sways), 2=floating arcane crown (orbits/bobs)
    const glm::vec4 textured_pbr{0.32f, 0.45f, 0.0f, 4.0f};
    const glm::vec4 emissive_rune{0.18f, 0.60f, 2.2f, 4.0f};
    add_skinned_box(res.mesh, {0.0f, 0.35f, 0.0f}, {0.36f, 0.35f, 0.36f}, {1.0f, 1.0f, 1.0f, 1.0f}, textured_pbr, 0, 1, 0.15f);
    add_skinned_box(res.mesh, {0.0f, 1.25f, 0.0f}, {0.26f, 0.58f, 0.22f}, {1.0f, 1.0f, 1.0f, 1.0f}, textured_pbr, 1, 2, 0.25f);
    add_skinned_box(res.mesh, {0.0f, 2.15f, 0.0f}, {0.22f, 0.22f, 0.22f}, {0.75f, 0.95f, 1.0f, 1.0f}, emissive_rune, 2, 2, 0.0f);

    auto& skel = res.skeleton;
    skel.nodes.resize(3);
    skel.nodes[0].parent = -1;
    skel.nodes[0].translation = {0.0f, 0.0f, 0.0f};
    skel.nodes[1].parent = 0;
    skel.nodes[1].translation = {0.0f, 0.70f, 0.0f};
    skel.nodes[2].parent = 1;
    skel.nodes[2].translation = {0.0f, 1.25f, 0.0f};

    skel.joint_nodes = {0, 1, 2};
    skel.inverse_bind_matrices = {
        glm::mat4(1.0f),
        glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.70f, 0.0f)),
        glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -1.95f, 0.0f))
    };
    skel.root_transform = glm::translate(glm::mat4(1.0f), ground_anchor);

    GltfAnimationClip clip;
    clip.name = "arcane_sentinel_idle";
    clip.duration = 4.0f;

    // Sampler 0: Torso slow arcane sway rotation (Z + Y)
    GltfAnimationSampler s0;
    s0.times = {0.0f, 1.0f, 2.0f, 3.0f, 4.0f};
    auto q_to_v4 = [](const glm::quat& q) { return glm::vec4(q.x, q.y, q.z, q.w); };
    s0.values = {
        q_to_v4(glm::quat(glm::vec3(0.0f, 0.0f, 0.0f))),
        q_to_v4(glm::quat(glm::vec3(0.06f, 0.28f, 0.12f))),
        q_to_v4(glm::quat(glm::vec3(0.0f, 0.0f, 0.0f))),
        q_to_v4(glm::quat(glm::vec3(-0.06f, -0.28f, -0.12f))),
        q_to_v4(glm::quat(glm::vec3(0.0f, 0.0f, 0.0f)))
    };

    // Sampler 1: Crown continuous spin
    GltfAnimationSampler s1;
    s1.times = {0.0f, 1.0f, 2.0f, 3.0f, 4.0f};
    s1.values = {
        q_to_v4(glm::angleAxis(0.0f, glm::vec3(0, 1, 0))),
        q_to_v4(glm::angleAxis(1.5707963f, glm::vec3(0, 1, 0))),
        q_to_v4(glm::angleAxis(3.1415926f, glm::vec3(0, 1, 0))),
        q_to_v4(glm::angleAxis(4.7123889f, glm::vec3(0, 1, 0))),
        q_to_v4(glm::angleAxis(0.0f, glm::vec3(0, 1, 0)))
    };

    // Sampler 2: Crown vertical levitation bob
    GltfAnimationSampler s2;
    s2.times = {0.0f, 1.0f, 2.0f, 3.0f, 4.0f};
    s2.values = {
        {0.0f, 1.25f, 0.0f, 0.0f},
        {0.0f, 1.48f, 0.0f, 0.0f},
        {0.0f, 1.25f, 0.0f, 0.0f},
        {0.0f, 1.48f, 0.0f, 0.0f},
        {0.0f, 1.25f, 0.0f, 0.0f}
    };

    clip.samplers = {std::move(s0), std::move(s1), std::move(s2)};
    clip.channels = {
        {1, GltfAnimationChannel::Path::Rotation, 0},
        {2, GltfAnimationChannel::Path::Rotation, 1},
        {2, GltfAnimationChannel::Path::Translation, 2}
    };
    skel.animations.push_back(std::move(clip));
    return res;
}

} // namespace malazan3d
