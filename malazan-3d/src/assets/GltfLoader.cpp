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
    const glm::mat4& world_xform,
    Humanoid22BlendState* blend_state
) const {
    if (nodes.size() < kHumanoid22JointCount || joint_nodes.size() < kHumanoid22JointCount ||
        joint_offset >= kMaxSkinJoints || max_joints == 0) {
        return 0;
    }

    struct KeyPose {
        glm::vec3 pelvis{0.0f};
        std::array<glm::vec3, kHumanoid22JointCount> e{}; // local Euler (rx, ry, rz) radians
    };

    auto smooth01 = [](float x) -> float {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    };

    auto mix_pose = [](const KeyPose& a, const KeyPose& b, float u) -> KeyPose {
        KeyPose out;
        out.pelvis = glm::mix(a.pelvis, b.pelvis, u);
        for (uint32_t i = 0; i < kHumanoid22JointCount; ++i) {
            out.e[i] = glm::mix(a.e[i], b.e[i], u);
        }
        return out;
    };

    auto euler_to_quat = [](const glm::vec3& e) -> glm::quat {
        const glm::quat qx = glm::angleAxis(e.x, glm::vec3(1.0f, 0.0f, 0.0f));
        const glm::quat qy = glm::angleAxis(e.y, glm::vec3(0.0f, 1.0f, 0.0f));
        const glm::quat qz = glm::angleAxis(e.z, glm::vec3(0.0f, 0.0f, 1.0f));
        return glm::normalize(qy * qx * qz);
    };

    const float t = pose.time_sec + pose.phase_offset;
    const float breath = std::sin(t * 2.1f);
    const float sway = std::sin(t * 1.05f);
    const float heavy = pose.is_boss ? 1.15f : 1.0f;

    // 1. Athletic Swordsman Idle Stance (angled combat guard, knees slightly bent, weapon ready)
    KeyPose idle{};
    idle.pelvis = {0.0f, -0.025f + 0.008f * breath, 0.0f};
    idle.e[H22_Pelvis]     = {0.05f, -0.22f, 0.0f};
    idle.e[H22_SpineLower] = {0.05f + 0.015f * breath, 0.08f, 0.0f};
    idle.e[H22_SpineUpper] = {0.06f + 0.025f * breath, 0.14f, 0.0f};
    idle.e[H22_Neck]       = {-0.04f, 0.04f * sway, 0.0f};
    idle.e[H22_Head]       = {-0.03f + 0.015f * breath, 0.06f * sway, 0.0f};
    idle.e[H22_ClavicleL]  = {0.0f, 0.05f, 0.05f + 0.02f * breath};
    idle.e[H22_UpperArmL]  = {-0.38f, 0.18f, 0.16f * heavy};
    idle.e[H22_ForearmL]   = {-0.62f, 0.12f, 0.04f};
    idle.e[H22_HandL]      = {-0.10f, 0.08f, 0.0f};
    idle.e[H22_ClavicleR]  = {0.0f, -0.06f, -0.05f - 0.02f * breath};
    idle.e[H22_UpperArmR]  = {-0.44f, -0.16f, -0.18f * heavy};
    idle.e[H22_ForearmR]   = {-0.72f, -0.10f, -0.04f};
    idle.e[H22_HandR]      = {-0.14f, 0.0f, 0.05f};
    idle.e[H22_WeaponTipR] = {-0.08f, 0.0f, 0.0f};
    // Athletic ready stance: left foot slightly forward, right foot anchored back
    idle.e[H22_ThighL]     = {-0.20f, 0.08f, 0.06f};
    idle.e[H22_ShinL]      = {0.26f, 0.0f, 0.0f};
    idle.e[H22_FootL]      = {-0.08f, 0.0f, 0.0f};
    idle.e[H22_ThighR]     = {0.16f, -0.10f, -0.06f};
    idle.e[H22_ShinR]      = {0.22f, 0.0f, 0.0f};
    idle.e[H22_FootR]      = {0.06f, 0.0f, 0.0f};

    // 2. 4-Keyframe Locomotion Cycle (L-Contact -> L-Passing -> R-Contact -> R-Passing)
    KeyPose run_k[4]{};
    // Key 0: Left Foot Contact (Left leg extended forward, Right leg pushing off back)
    run_k[0] = idle;
    run_k[0].pelvis = {0.0f, -0.015f, 0.0f};
    run_k[0].e[H22_Pelvis]     = {0.14f, 0.20f, -0.04f};
    run_k[0].e[H22_SpineLower] = {0.10f, -0.10f, 0.02f};
    run_k[0].e[H22_SpineUpper] = {0.10f, -0.16f, 0.02f};
    run_k[0].e[H22_Head]       = {-0.12f, 0.06f, 0.0f};
    run_k[0].e[H22_ThighL]     = {-0.72f, 0.0f, 0.04f};
    run_k[0].e[H22_ShinL]      = {0.16f, 0.0f, 0.0f};
    run_k[0].e[H22_FootL]      = {-0.22f, 0.0f, 0.0f};
    run_k[0].e[H22_ThighR]     = {0.54f, 0.0f, -0.04f};
    run_k[0].e[H22_ShinR]      = {0.42f, 0.0f, 0.0f};
    run_k[0].e[H22_FootR]      = {0.30f, 0.0f, 0.0f};
    run_k[0].e[H22_ToeR]       = {-0.35f, 0.0f, 0.0f};
    run_k[0].e[H22_UpperArmL]  = {0.38f, 0.08f, 0.16f};
    run_k[0].e[H22_ForearmL]   = {-0.75f, 0.0f, 0.0f};
    run_k[0].e[H22_UpperArmR]  = {-0.62f, -0.12f, -0.18f};
    run_k[0].e[H22_ForearmR]   = {-0.88f, 0.0f, 0.0f};

    // Key 1: Left Passing / Weight Absorption (Pelvis drops, Right knee drives high forward)
    run_k[1] = idle;
    run_k[1].pelvis = {0.0f, -0.065f, 0.0f};
    run_k[1].e[H22_Pelvis]     = {0.16f, 0.02f, 0.03f};
    run_k[1].e[H22_SpineLower] = {0.12f, 0.0f, -0.02f};
    run_k[1].e[H22_SpineUpper] = {0.12f, 0.0f, -0.02f};
    run_k[1].e[H22_Head]       = {-0.14f, 0.0f, 0.0f};
    run_k[1].e[H22_ThighL]     = {-0.18f, 0.0f, 0.04f};
    run_k[1].e[H22_ShinL]      = {0.36f, 0.0f, 0.0f};
    run_k[1].e[H22_FootL]      = {-0.12f, 0.0f, 0.0f};
    run_k[1].e[H22_ThighR]     = {-0.32f, 0.0f, -0.04f};
    run_k[1].e[H22_ShinR]      = {1.18f, 0.0f, 0.0f};
    run_k[1].e[H22_FootR]      = {0.18f, 0.0f, 0.0f};
    run_k[1].e[H22_UpperArmL]  = {-0.10f, 0.08f, 0.16f};
    run_k[1].e[H22_ForearmL]   = {-0.82f, 0.0f, 0.0f};
    run_k[1].e[H22_UpperArmR]  = {-0.28f, -0.10f, -0.18f};
    run_k[1].e[H22_ForearmR]   = {-0.82f, 0.0f, 0.0f};

    // Key 2: Right Foot Contact (Mirror of Key 0)
    run_k[2] = idle;
    run_k[2].pelvis = {0.0f, -0.015f, 0.0f};
    run_k[2].e[H22_Pelvis]     = {0.14f, -0.20f, 0.04f};
    run_k[2].e[H22_SpineLower] = {0.10f, 0.10f, -0.02f};
    run_k[2].e[H22_SpineUpper] = {0.10f, 0.16f, -0.02f};
    run_k[2].e[H22_Head]       = {-0.12f, -0.06f, 0.0f};
    run_k[2].e[H22_ThighR]     = {-0.72f, 0.0f, -0.04f};
    run_k[2].e[H22_ShinR]      = {0.16f, 0.0f, 0.0f};
    run_k[2].e[H22_FootR]      = {-0.22f, 0.0f, 0.0f};
    run_k[2].e[H22_ThighL]     = {0.54f, 0.0f, 0.04f};
    run_k[2].e[H22_ShinL]      = {0.42f, 0.0f, 0.0f};
    run_k[2].e[H22_FootL]      = {0.30f, 0.0f, 0.0f};
    run_k[2].e[H22_ToeL]       = {-0.35f, 0.0f, 0.0f};
    run_k[2].e[H22_UpperArmR]  = {0.26f, -0.10f, -0.18f};
    run_k[2].e[H22_ForearmR]   = {-0.78f, 0.0f, 0.0f};
    run_k[2].e[H22_UpperArmL]  = {-0.62f, 0.12f, 0.16f};
    run_k[2].e[H22_ForearmL]   = {-0.88f, 0.0f, 0.0f};

    // Key 3: Right Passing / Weight Absorption (Left knee drives high forward)
    run_k[3] = idle;
    run_k[3].pelvis = {0.0f, -0.065f, 0.0f};
    run_k[3].e[H22_Pelvis]     = {0.16f, -0.02f, -0.03f};
    run_k[3].e[H22_SpineLower] = {0.12f, 0.0f, 0.02f};
    run_k[3].e[H22_SpineUpper] = {0.12f, 0.0f, 0.02f};
    run_k[3].e[H22_Head]       = {-0.14f, 0.0f, 0.0f};
    run_k[3].e[H22_ThighR]     = {-0.18f, 0.0f, -0.04f};
    run_k[3].e[H22_ShinR]      = {0.36f, 0.0f, 0.0f};
    run_k[3].e[H22_FootR]      = {-0.12f, 0.0f, 0.0f};
    run_k[3].e[H22_ThighL]     = {-0.32f, 0.0f, 0.04f};
    run_k[3].e[H22_ShinL]      = {1.18f, 0.0f, 0.0f};
    run_k[3].e[H22_FootL]      = {0.18f, 0.0f, 0.0f};
    run_k[3].e[H22_UpperArmR]  = {-0.24f, -0.10f, -0.18f};
    run_k[3].e[H22_ForearmR]   = {-0.82f, 0.0f, 0.0f};
    run_k[3].e[H22_UpperArmL]  = {-0.10f, 0.08f, 0.16f};
    run_k[3].e[H22_ForearmL]   = {-0.82f, 0.0f, 0.0f};

    constexpr float kTwoPi = 6.283185307f;
    float norm_phase = std::fmod(pose.move_phase, kTwoPi);
    if (norm_phase < 0.0f) norm_phase += kTwoPi;
    const float cycle_pos = (norm_phase / kTwoPi) * 4.0f;
    const int k0 = static_cast<int>(cycle_pos) & 3;
    const int k1 = (k0 + 1) & 3;
    const float ku = smooth01(cycle_pos - std::floor(cycle_pos));
    KeyPose loco = mix_pose(idle, mix_pose(run_k[k0], run_k[k1], ku), std::clamp(pose.move_blend, 0.0f, 1.0f));
    if (std::abs(pose.strafe_dir) > 0.05f) {
        loco.e[H22_Pelvis].z += pose.strafe_dir * 0.09f * pose.move_blend;
        loco.e[H22_SpineUpper].y -= pose.strafe_dir * 0.22f * pose.move_blend;
    }

    // 3. Combat Attack Keyframes (Windup Coil -> ActiveSwing Mid-Cleave -> ActiveSwing Follow-Through)
    KeyPose windup_peak = idle;
    KeyPose swing_mid = idle;
    KeyPose swing_end = idle;
    if (pose.is_ranged) {
        windup_peak.pelvis = {0.0f, -0.04f, -0.04f};
        windup_peak.e[H22_SpineUpper] = {-0.14f, -0.18f, 0.0f};
        windup_peak.e[H22_UpperArmL]  = {-1.35f, 0.20f, 0.35f};
        windup_peak.e[H22_ForearmL]   = {-0.55f, 0.0f, 0.0f};
        windup_peak.e[H22_UpperArmR]  = {-1.65f, -0.18f, -0.28f};
        windup_peak.e[H22_ForearmR]   = {-0.45f, 0.0f, 0.0f};

        swing_mid = idle;
        swing_mid.pelvis = {0.0f, -0.03f, 0.08f};
        swing_mid.e[H22_SpineUpper] = {0.20f, 0.14f, 0.0f};
        swing_mid.e[H22_UpperArmR]  = {-0.95f, 0.12f, -0.10f};
        swing_mid.e[H22_ForearmR]   = {-0.12f, 0.0f, 0.0f};
        swing_mid.e[H22_UpperArmL]  = {-0.75f, -0.10f, 0.20f};
        swing_end = swing_mid;
    } else if (pose.unblockable) {
        // Dark Souls Heavy Overhead Execution Slam
        windup_peak.pelvis = {0.0f, -0.06f, -0.08f};
        windup_peak.e[H22_Pelvis]     = {-0.08f, -0.30f, 0.0f};
        windup_peak.e[H22_SpineLower] = {-0.12f, -0.18f, 0.0f};
        windup_peak.e[H22_SpineUpper] = {-0.16f, -0.22f, 0.0f};
        windup_peak.e[H22_ClavicleR]  = {-0.22f, -0.16f, -0.30f};
        windup_peak.e[H22_UpperArmR]  = {-2.35f, -0.18f, -0.26f};
        windup_peak.e[H22_ForearmR]   = {-0.95f, 0.0f, 0.0f};
        windup_peak.e[H22_HandR]      = {-0.35f, 0.0f, 0.0f};
        windup_peak.e[H22_WeaponTipR] = {-0.25f, 0.0f, 0.0f};
        windup_peak.e[H22_UpperArmL]  = {-1.45f, 0.35f, 0.25f};
        windup_peak.e[H22_ForearmL]   = {-0.85f, 0.0f, 0.0f};
        windup_peak.e[H22_ThighL]     = {-0.45f, 0.0f, 0.06f};
        windup_peak.e[H22_ShinL]      = {0.52f, 0.0f, 0.0f};
        windup_peak.e[H22_ThighR]     = {0.38f, 0.0f, -0.06f};
        windup_peak.e[H22_ShinR]      = {0.30f, 0.0f, 0.0f};

        swing_mid = idle;
        swing_mid.pelvis = {0.0f, -0.09f, 0.14f};
        swing_mid.e[H22_Pelvis]     = {0.16f, 0.18f, 0.0f};
        swing_mid.e[H22_SpineLower] = {0.18f, 0.15f, 0.0f};
        swing_mid.e[H22_SpineUpper] = {0.24f, 0.22f, 0.0f};
        swing_mid.e[H22_UpperArmR]  = {-0.65f, 0.15f, -0.06f};
        swing_mid.e[H22_ForearmR]   = {-0.10f, 0.0f, 0.0f};
        swing_mid.e[H22_HandR]      = {0.35f, 0.0f, 0.0f};
        swing_mid.e[H22_WeaponTipR] = {0.42f, 0.0f, 0.0f};
        swing_mid.e[H22_UpperArmL]  = {0.25f, -0.30f, 0.35f};
        swing_mid.e[H22_ThighL]     = {-0.68f, 0.0f, 0.06f};
        swing_mid.e[H22_ShinL]      = {0.72f, 0.0f, 0.0f};
        swing_mid.e[H22_ThighR]     = {0.52f, 0.0f, -0.06f};

        swing_end = swing_mid;
        swing_end.pelvis = {0.0f, -0.14f, 0.20f};
        swing_end.e[H22_SpineUpper] = {0.34f, 0.32f, 0.0f};
        swing_end.e[H22_UpperArmR]  = {0.38f, 0.35f, 0.10f};
        swing_end.e[H22_ForearmR]   = {-0.18f, 0.0f, 0.0f};
        swing_end.e[H22_HandR]      = {0.45f, 0.0f, 0.0f};
    } else {
        // Crisp Horizontal / Diagonal Cleave (Right-to-Left whip across centerline)
        windup_peak.pelvis = {0.0f, -0.07f, -0.05f};
        windup_peak.e[H22_Pelvis]     = {0.08f, -0.42f, 0.0f};
        windup_peak.e[H22_SpineLower] = {0.04f, -0.32f, 0.05f};
        windup_peak.e[H22_SpineUpper] = {0.02f, -0.44f, 0.06f};
        windup_peak.e[H22_Head]       = {0.0f, 0.65f, 0.0f}; // Eyes stay locked on target
        windup_peak.e[H22_ClavicleR]  = {-0.10f, -0.26f, -0.24f};
        windup_peak.e[H22_UpperArmR]  = {-1.15f, -0.92f, -0.62f};
        windup_peak.e[H22_ForearmR]   = {-0.88f, -0.18f, 0.0f};
        windup_peak.e[H22_HandR]      = {-0.28f, -0.22f, 0.15f};
        windup_peak.e[H22_UpperArmL]  = {-0.75f, 0.45f, 0.32f};
        windup_peak.e[H22_ForearmL]   = {-0.78f, 0.15f, 0.0f};
        windup_peak.e[H22_ThighL]     = {-0.40f, 0.12f, 0.08f};
        windup_peak.e[H22_ShinL]      = {0.46f, 0.0f, 0.0f};
        windup_peak.e[H22_ThighR]     = {0.34f, -0.14f, -0.08f};
        windup_peak.e[H22_ShinR]      = {0.28f, 0.0f, 0.0f};

        swing_mid = idle;
        swing_mid.pelvis = {0.0f, -0.09f, 0.14f};
        swing_mid.e[H22_Pelvis]     = {0.14f, 0.28f, -0.04f};
        swing_mid.e[H22_SpineLower] = {0.12f, 0.28f, -0.05f};
        swing_mid.e[H22_SpineUpper] = {0.16f, 0.40f, -0.06f};
        swing_mid.e[H22_Head]       = {-0.06f, -0.45f, 0.0f};
        swing_mid.e[H22_ClavicleR]  = {0.05f, 0.28f, -0.08f};
        swing_mid.e[H22_UpperArmR]  = {-0.92f, 0.35f, -0.12f};
        swing_mid.e[H22_ForearmR]   = {-0.14f, 0.20f, 0.0f};
        swing_mid.e[H22_HandR]      = {0.22f, 0.30f, 0.0f};
        swing_mid.e[H22_WeaponTipR] = {0.30f, 0.25f, 0.0f};
        swing_mid.e[H22_UpperArmL]  = {0.28f, -0.42f, 0.36f};
        swing_mid.e[H22_ForearmL]   = {-0.65f, 0.0f, 0.0f};
        swing_mid.e[H22_ThighL]     = {-0.64f, 0.08f, 0.06f};
        swing_mid.e[H22_ShinL]      = {0.66f, 0.0f, 0.0f};
        swing_mid.e[H22_ThighR]     = {0.48f, -0.10f, -0.06f};

        swing_end = swing_mid;
        swing_end.pelvis = {0.0f, -0.08f, 0.16f};
        swing_end.e[H22_Pelvis]     = {0.14f, 0.44f, -0.05f};
        swing_end.e[H22_SpineUpper] = {0.20f, 0.54f, -0.08f};
        swing_end.e[H22_UpperArmR]  = {-0.42f, 0.92f, 0.18f};
        swing_end.e[H22_ForearmR]   = {-0.48f, 0.25f, 0.0f};
        swing_end.e[H22_HandR]      = {0.28f, 0.35f, 0.0f};
    }

    // 4. Defensive / Reaction Poses (Block, Stagger, Exposed Kneel)
    KeyPose block_pose = idle;
    block_pose.pelvis = {0.0f, -0.07f, -0.03f};
    block_pose.e[H22_SpineUpper] = {0.14f, 0.18f, 0.0f};
    block_pose.e[H22_Head]       = {0.10f, -0.10f, 0.0f};
    block_pose.e[H22_UpperArmL]  = {-1.15f, 0.62f, 0.25f};
    block_pose.e[H22_ForearmL]   = {-1.25f, 0.28f, 0.0f};
    block_pose.e[H22_UpperArmR]  = {-1.08f, -0.55f, -0.22f};
    block_pose.e[H22_ForearmR]   = {-1.18f, -0.26f, 0.0f};
    block_pose.e[H22_ThighL]     = {-0.38f, 0.12f, 0.12f};
    block_pose.e[H22_ShinL]      = {0.48f, 0.0f, 0.0f};
    block_pose.e[H22_ThighR]     = {0.28f, -0.12f, -0.12f};
    block_pose.e[H22_ShinR]      = {0.38f, 0.0f, 0.0f};

    KeyPose stagger_pose = idle;
    stagger_pose.pelvis = {0.0f, -0.06f, -0.12f};
    stagger_pose.e[H22_Pelvis]     = {-0.16f, 0.12f, 0.06f};
    stagger_pose.e[H22_SpineLower] = {-0.18f, 0.08f, 0.04f};
    stagger_pose.e[H22_SpineUpper] = {-0.24f, 0.12f, 0.06f};
    stagger_pose.e[H22_Neck]       = {-0.22f, 0.0f, 0.0f};
    stagger_pose.e[H22_Head]       = {-0.24f, 0.14f, 0.10f};
    stagger_pose.e[H22_UpperArmL]  = {-0.62f, -0.35f, 0.58f};
    stagger_pose.e[H22_ForearmL]   = {-0.25f, 0.0f, 0.0f};
    stagger_pose.e[H22_UpperArmR]  = {-0.55f, 0.30f, -0.55f};
    stagger_pose.e[H22_ForearmR]   = {-0.22f, 0.0f, 0.0f};
    stagger_pose.e[H22_ThighL]     = {-0.26f, 0.0f, 0.08f};
    stagger_pose.e[H22_ShinL]      = {0.44f, 0.0f, 0.0f};

    KeyPose exposed_pose = idle;
    exposed_pose.pelvis = {0.0f, -0.38f, 0.04f};
    exposed_pose.e[H22_Pelvis]     = {0.18f, 0.0f, 0.0f};
    exposed_pose.e[H22_SpineLower] = {0.22f, 0.0f, 0.0f};
    exposed_pose.e[H22_SpineUpper] = {0.28f, 0.0f, 0.0f};
    exposed_pose.e[H22_Neck]       = {0.24f, 0.0f, 0.0f};
    exposed_pose.e[H22_Head]       = {0.28f, 0.0f, 0.0f};
    exposed_pose.e[H22_UpperArmL]  = {0.22f, 0.10f, 0.24f};
    exposed_pose.e[H22_ForearmL]   = {-0.20f, 0.0f, 0.0f};
    exposed_pose.e[H22_UpperArmR]  = {0.26f, -0.10f, -0.24f};
    exposed_pose.e[H22_ForearmR]   = {-0.18f, 0.0f, 0.0f};
    exposed_pose.e[H22_ThighL]     = {-1.15f, 0.0f, 0.08f};
    exposed_pose.e[H22_ShinL]      = {1.58f, 0.0f, 0.0f};
    exposed_pose.e[H22_FootL]      = {-0.38f, 0.0f, 0.0f};
    exposed_pose.e[H22_ThighR]     = {-0.92f, 0.0f, -0.08f};
    exposed_pose.e[H22_ShinR]      = {1.42f, 0.0f, 0.0f};
    exposed_pose.e[H22_FootR]      = {-0.32f, 0.0f, 0.0f};

    // 5. Select Target Pose by Priority State Machine
    KeyPose target = loco;
    float blend_rate = 11.0f;

    if (pose.exposed_alpha > 0.05f) {
        target = mix_pose(target, exposed_pose, std::clamp(pose.exposed_alpha, 0.0f, 1.0f));
        blend_rate = 14.0f;
    } else if (pose.stagger_alpha > 0.05f) {
        target = mix_pose(target, stagger_pose, std::clamp(pose.stagger_alpha, 0.0f, 1.0f));
        blend_rate = 22.0f;
    } else if (pose.active_swing_u >= 0.0f) {
        const float u = std::clamp(pose.active_swing_u, 0.0f, 1.0f);
        if (u < 0.45f) {
            target = mix_pose(windup_peak, swing_mid, smooth01(u / 0.45f));
        } else {
            target = mix_pose(swing_mid, swing_end, smooth01((u - 0.45f) / 0.55f));
        }
        blend_rate = 34.0f; // Crisp explosive strike velocity
    } else if (pose.windup_alpha > 0.02f) {
        target = mix_pose(target, windup_peak, smooth01(pose.windup_alpha));
        blend_rate = 14.0f;
    } else if (pose.recover_alpha > 0.02f) {
        target = mix_pose(target, swing_end, smooth01(pose.recover_alpha));
        blend_rate = 10.0f;
    } else if (pose.block_alpha > 0.02f) {
        target = mix_pose(target, block_pose, std::clamp(pose.block_alpha, 0.0f, 1.0f));
        blend_rate = 18.0f;
    }

    // Additive directional hit-flinch on upper torso/head/shoulders (never overrides leg stance)
    const float fl = std::clamp(pose.hit_flinch, 0.0f, 1.0f);
    if (fl > 0.01f) {
        target.e[H22_SpineLower].x -= 0.14f * fl;
        target.e[H22_SpineUpper].x -= 0.22f * fl;
        target.e[H22_SpineUpper].y += 0.18f * fl;
        target.e[H22_Neck].x       -= 0.18f * fl;
        target.e[H22_Head].x       -= 0.20f * fl;
        target.e[H22_Head].z       += 0.14f * fl;
        blend_rate = std::max(blend_rate, 28.0f);
    }

    // 6. Exponential Quaternion Slerp Crossfade (zero single-frame teleport snapping!)
    std::array<glm::quat, kHumanoid22JointCount> final_rot{};
    glm::vec3 final_pelvis = target.pelvis;
    const float dt_clamped = std::clamp(pose.dt, 0.001f, 0.08f);
    const float alpha = 1.0f - std::exp(-dt_clamped * blend_rate);

    for (uint32_t j = 0; j < kHumanoid22JointCount; ++j) {
        const glm::quat tq = euler_to_quat(target.e[j]);
        if (blend_state && blend_state->initialized) {
            final_rot[j] = glm::normalize(glm::slerp(blend_state->joint_rot[j], tq, alpha));
        } else {
            final_rot[j] = tq;
        }
    }
    if (blend_state) {
        if (blend_state->initialized) {
            final_pelvis = glm::mix(blend_state->pelvis_delta, target.pelvis, alpha);
        }
        blend_state->pelvis_delta = final_pelvis;
        blend_state->joint_rot = final_rot;
        blend_state->initialized = true;
    }

    // 7. Hierarchical Forward Kinematics (nodes 0..21 topologically sorted)
    const glm::mat4 combined_root = world_xform * root_transform;
    std::array<glm::mat4, kHumanoid22JointCount> global_m{};
    for (uint32_t j = 0; j < kHumanoid22JointCount; ++j) {
        const glm::vec3 t_loc = nodes[j].translation + ((j == H22_Pelvis) ? final_pelvis : glm::vec3(0.0f));
        const glm::mat4 local = glm::translate(glm::mat4(1.0f), t_loc) * glm::mat4_cast(final_rot[j]);
        const int p = nodes[j].parent;
        if (p >= 0 && static_cast<uint32_t>(p) < j) {
            global_m[j] = global_m[static_cast<size_t>(p)] * local;
        } else {
            global_m[j] = combined_root * local;
        }
    }

    if (blend_state) {
        blend_state->world_hand_r       = glm::vec3(global_m[H22_HandR][3]);
        blend_state->world_weapon_tip_r = glm::vec3(global_m[H22_WeaponTipR][3]);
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

    // 1. Measure actual mesh silhouette in anatomical Y-bands so joints fit THIS specific .glb
    float leg_l_sum = 0.0f, leg_r_sum = 0.0f;
    int leg_l_cnt = 0, leg_r_cnt = 0;
    float arm_l_max = 0.0f, arm_r_max = 0.0f;
    std::vector<float> waist_xs;
    waist_xs.reserve(asset.mesh.vertices.size() / 6 + 16);

    for (const auto& v : asset.mesh.vertices) {
        const float ry = (v.position.y - y0) / H;
        const float dx = v.position.x - cx;
        if (ry >= 0.06f && ry <= 0.42f) {
            if (dx > 0.01f * H) { leg_l_sum += dx; leg_l_cnt++; }
            else if (dx < -0.01f * H) { leg_r_sum += -dx; leg_r_cnt++; }
        }
        if (ry >= 0.48f && ry <= 0.60f) {
            waist_xs.push_back(std::abs(dx));
        }
        if (ry >= 0.46f && ry <= 0.80f) {
            if (dx > 0.0f) arm_l_max = std::max(arm_l_max, dx);
            else           arm_r_max = std::max(arm_r_max, -dx);
        }
    }

    float torso_half_w = 0.145f * H;
    if (!waist_xs.empty()) {
        std::sort(waist_xs.begin(), waist_xs.end());
        const float p70 = waist_xs[static_cast<size_t>(waist_xs.size() * 0.70)];
        torso_half_w = std::clamp(p70, 0.115f * H, 0.175f * H);
    }

    const float hip_lx = (leg_l_cnt > 4) ? std::clamp(leg_l_sum / static_cast<float>(leg_l_cnt), 0.065f * H, 0.145f * H) : (0.095f * H);
    const float hip_rx = (leg_r_cnt > 4) ? std::clamp(leg_r_sum / static_cast<float>(leg_r_cnt), 0.065f * H, 0.145f * H) : (0.095f * H);
    const float sh_lx  = std::clamp(torso_half_w * 1.15f, 0.14f * H, 0.21f * H);
    const float sh_rx  = std::clamp(torso_half_w * 1.15f, 0.14f * H, 0.21f * H);
    const float hand_lx = std::clamp(std::max(sh_lx + 0.06f * H, arm_l_max * 0.82f), 0.20f * H, 0.34f * H);
    const float hand_rx = std::clamp(std::max(sh_rx + 0.06f * H, arm_r_max * 0.82f), 0.20f * H, 0.34f * H);

    // 22 anatomical joint positions in rest pose (+X = character Left, -X = character Right, +Z = Forward)
    std::array<glm::vec3, kHumanoid22JointCount> jpos{};
    jpos[H22_Pelvis]     = {cx,                     y0 + 0.50f * H, cz};
    jpos[H22_SpineLower] = {cx,                     y0 + 0.60f * H, cz};
    jpos[H22_SpineUpper] = {cx,                     y0 + 0.73f * H, cz};
    jpos[H22_Neck]       = {cx,                     y0 + 0.82f * H, cz};
    jpos[H22_Head]       = {cx,                     y0 + 0.89f * H, cz};

    jpos[H22_ClavicleL]  = {cx + sh_lx * 0.45f,     y0 + 0.78f * H, cz};
    jpos[H22_UpperArmL]  = {cx + sh_lx,             y0 + 0.76f * H, cz};
    jpos[H22_ForearmL]   = {cx + 0.5f * (sh_lx + hand_lx), y0 + 0.61f * H, cz + 0.02f * H};
    jpos[H22_HandL]      = {cx + hand_lx,           y0 + 0.48f * H, cz + 0.05f * H};

    jpos[H22_ClavicleR]  = {cx - sh_rx * 0.45f,     y0 + 0.78f * H, cz};
    jpos[H22_UpperArmR]  = {cx - sh_rx,             y0 + 0.76f * H, cz};
    jpos[H22_ForearmR]   = {cx - 0.5f * (sh_rx + hand_rx), y0 + 0.61f * H, cz + 0.02f * H};
    jpos[H22_HandR]      = {cx - hand_rx,           y0 + 0.48f * H, cz + 0.05f * H};
    jpos[H22_WeaponTipR] = {cx - hand_rx,           y0 + 0.48f * H, cz + 0.52f * H};

    jpos[H22_ThighL]     = {cx + hip_lx,            y0 + 0.48f * H, cz};
    jpos[H22_ShinL]      = {cx + hip_lx,            y0 + 0.26f * H, cz};
    jpos[H22_FootL]      = {cx + hip_lx,            y0 + 0.07f * H, cz + 0.02f * H};
    jpos[H22_ToeL]       = {cx + hip_lx,            y0 + 0.02f * H, cz + 0.11f * H};

    jpos[H22_ThighR]     = {cx - hip_rx,            y0 + 0.48f * H, cz};
    jpos[H22_ShinR]      = {cx - hip_rx,            y0 + 0.26f * H, cz};
    jpos[H22_FootR]      = {cx - hip_rx,            y0 + 0.07f * H, cz + 0.02f * H};
    jpos[H22_ToeR]       = {cx - hip_rx,            y0 + 0.02f * H, cz + 0.11f * H};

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

    // 2. Strict Anatomical Region-Isolated 2-Bone Hinge Skinning (zero rubber-taffy cross-part stretching!)
    auto smoothstep_f = [](float e0, float e1, float x) -> float {
        const float u = std::clamp((x - e0) / std::max(e1 - e0, 1e-5f), 0.0f, 1.0f);
        return u * u * (3.0f - 2.0f * u);
    };

    auto set_2bone = [](Vertex& v, uint32_t ja, uint32_t jb, float wb) {
        wb = std::clamp(wb, 0.0f, 1.0f);
        v.joints = {ja, jb, 0u, 0u};
        v.weights = {1.0f - wb, wb, 0.0f, 0.0f};
    };

    for (auto& v : asset.mesh.vertices) {
        const float dx = v.position.x - cx;
        const float dz = v.position.z - cz;
        const float ry = (v.position.y - y0) / H;
        const float ax = std::abs(dx);

        // Tapered torso boundary: narrower at waist (0.50), wider at chest/shoulders (0.76)
        const float torso_edge = torso_half_w * glm::mix(0.95f, 1.12f, std::clamp((ry - 0.50f) / 0.28f, 0.0f, 1.0f));

        if (ry >= 0.815f && ax <= torso_half_w * 0.96f) {
            // Head & Neck chain (strictly isolated from arms/pauldrons)
            if (ry < 0.875f) {
                set_2bone(v, H22_Neck, H22_Head, smoothstep_f(0.835f, 0.875f, ry));
            } else {
                set_2bone(v, H22_Head, H22_Head, 0.0f);
            }
        } else if (ry >= 0.36f && ax > torso_edge) {
            // Left (+X) or Right (-X) Arm chain — strictly isolated from torso & legs!
            const bool is_left = (dx >= 0.0f);
            const uint32_t j_clav  = is_left ? H22_ClavicleL : H22_ClavicleR;
            const uint32_t j_up    = is_left ? H22_UpperArmL : H22_UpperArmR;
            const uint32_t j_fore  = is_left ? H22_ForearmL  : H22_ForearmR;
            const uint32_t j_hand  = is_left ? H22_HandL     : H22_HandR;

            // Project vertex along the arm direction (downward from shoulder + outward)
            const float arm_drop = (0.77f - ry); // 0 at shoulder, ~0.16 at elbow, ~0.29 at hand
            if (!is_left && dz > 0.16f * H) {
                // Extended sword/blade geometry in right hand -> bind cleanly to HandR / WeaponTipR
                set_2bone(v, H22_HandR, H22_WeaponTipR, smoothstep_f(0.16f * H, 0.34f * H, dz));
            } else if (ax < torso_edge + 0.045f * H && ry > 0.70f) {
                // Shoulder / Clavicle seam: smooth hinge from SpineUpper -> Clavicle -> UpperArm
                const float su = smoothstep_f(torso_edge, torso_edge + 0.045f * H, ax);
                set_2bone(v, j_clav, j_up, su);
            } else if (arm_drop < 0.135f) {
                set_2bone(v, j_up, j_fore, smoothstep_f(0.105f, 0.165f, arm_drop));
            } else if (arm_drop < 0.265f) {
                set_2bone(v, j_fore, j_hand, smoothstep_f(0.235f, 0.285f, arm_drop));
            } else {
                set_2bone(v, j_hand, j_hand, 0.0f);
            }
        } else if (ry < 0.485f) {
            // Left (+X) or Right (-X) Leg chain — strict sagittal split, zero cross-leg web stretching!
            const bool is_left = (dx >= 0.0f);
            const uint32_t j_thigh = is_left ? H22_ThighL : H22_ThighR;
            const uint32_t j_shin  = is_left ? H22_ShinL  : H22_ShinR;
            const uint32_t j_foot  = is_left ? H22_FootL  : H22_FootR;
            const uint32_t j_toe   = is_left ? H22_ToeL   : H22_ToeR;

            if (ry >= 0.44f) {
                // Hip hinge transition from Pelvis -> Thigh
                set_2bone(v, H22_Pelvis, j_thigh, smoothstep_f(0.485f, 0.435f, ry));
            } else if (ry >= 0.235f) {
                // Thigh -> Knee/Shin hinge
                set_2bone(v, j_thigh, j_shin, smoothstep_f(0.295f, 0.225f, ry));
            } else if (ry >= 0.065f) {
                // Shin -> Ankle/Foot hinge
                set_2bone(v, j_shin, j_foot, smoothstep_f(0.105f, 0.055f, ry));
            } else {
                // Foot -> Toe hinge along forward Z
                set_2bone(v, j_foot, j_toe, smoothstep_f(0.03f * H, 0.09f * H, dz));
            }
        } else {
            // Core Torso chain (Pelvis -> SpineLower -> SpineUpper -> Neck) — rigid cuirass, clean waist bend
            if (ry < 0.56f) {
                set_2bone(v, H22_Pelvis, H22_SpineLower, smoothstep_f(0.50f, 0.56f, ry));
            } else if (ry < 0.69f) {
                set_2bone(v, H22_SpineLower, H22_SpineUpper, smoothstep_f(0.59f, 0.69f, ry));
            } else if (ry < 0.795f) {
                set_2bone(v, H22_SpineUpper, H22_SpineUpper, 0.0f);
            } else {
                set_2bone(v, H22_SpineUpper, H22_Neck, smoothstep_f(0.79f, 0.825f, ry));
            }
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
