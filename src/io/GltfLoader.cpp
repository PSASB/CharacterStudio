#include "GltfLoader.h"
#include "BoneMapDetector.h"

#ifdef _MSC_VER
    #pragma warning(push, 0)
    #ifndef _CRT_SECURE_NO_WARNINGS
        #define _CRT_SECURE_NO_WARNINGS
    #endif
#endif

#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

#ifdef _MSC_VER
    #pragma warning(pop)
#endif

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace cs {
namespace {

struct CgltfGuard {
    cgltf_data* data = nullptr;
    ~CgltfGuard() {
        if (data) {
            cgltf_free(data);
        }
    }
};

std::string SafeStr(const char* s) {
    return s ? std::string(s) : std::string();
}

std::string TextureUri(const cgltf_texture_view& view, const std::filesystem::path& baseDir) {
    if (!view.texture || !view.texture->image || !view.texture->image->uri) {
        return {};
    }
    std::string uri = view.texture->image->uri;
    if (uri.rfind("data:", 0) == 0) {
        return {};
    }
    std::filesystem::path p(uri);
    if (p.is_relative() && !baseDir.empty()) {
        p = baseDir / p;
    }
    return p.string();
}

void ExtractTextureBytes(const cgltf_texture_view& view, std::vector<uint8_t>& outBytes) {
    outBytes.clear();
    if (!view.texture || !view.texture->image || !view.texture->image->buffer_view) {
        return;
    }
    const cgltf_buffer_view* bv = view.texture->image->buffer_view;
    if (!bv->buffer || !bv->buffer->data || bv->size == 0) {
        return;
    }
    const auto* ptr = static_cast<const uint8_t*>(bv->buffer->data) + bv->offset;
    outBytes.assign(ptr, ptr + bv->size);
}

Vec3 TransformPointColMajor(const cgltf_float m[16], const Vec3& p) {
    return {
        m[0] * p.x + m[4] * p.y + m[8]  * p.z + m[12],
        m[1] * p.x + m[5] * p.y + m[9]  * p.z + m[13],
        m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]
    };
}

Vec3 TransformNormalColMajor(const cgltf_float m[16], const Vec3& n) {
    // Upper-left 3x3 cofactor matrix (= transpose of inverse up to determinant sign)
    const float a00 = m[0], a01 = m[4], a02 = m[8];
    const float a10 = m[1], a11 = m[5], a12 = m[9];
    const float a20 = m[2], a21 = m[6], a22 = m[10];

    const float c00 =  (a11 * a22 - a12 * a21);
    const float c01 = -(a10 * a22 - a12 * a20);
    const float c02 =  (a10 * a21 - a11 * a20);
    const float c10 = -(a01 * a22 - a02 * a21);
    const float c11 =  (a00 * a22 - a02 * a20);
    const float c12 = -(a00 * a21 - a01 * a20);
    const float c20 =  (a01 * a12 - a02 * a11);
    const float c21 = -(a00 * a12 - a02 * a10);
    const float c22 =  (a00 * a11 - a01 * a10);

    const float det = a00 * c00 + a01 * c01 + a02 * c02;
    const Vec3 out{
        c00 * n.x + c01 * n.y + c02 * n.z,
        c10 * n.x + c11 * n.y + c12 * n.z,
        c20 * n.x + c21 * n.y + c22 * n.z
    };
    if (det < 0.0f) {
        return Normalize({-out.x, -out.y, -out.z});
    }
    return Normalize(out);
}

const cgltf_accessor* FindAttribute(const cgltf_primitive& prim, cgltf_attribute_type type, cgltf_int index = 0) {
    for (cgltf_size i = 0; i < prim.attributes_count; ++i) {
        if (prim.attributes[i].type == type && prim.attributes[i].index == index) {
            return prim.attributes[i].data;
        }
    }
    return nullptr;
}

} // namespace

bool LoadGltfCharacter(const std::string& path, ImportedCharacter& outChar, std::string& outError) {
    outChar.Clear();
    outChar.sourcePath = path;

    cgltf_options options{};
    CgltfGuard guard;
    cgltf_result res = cgltf_parse_file(&options, path.c_str(), &guard.data);
    if (res != cgltf_result_success || !guard.data) {
        outError = "cgltf failed to parse file: " + path;
        return false;
    }

    res = cgltf_load_buffers(&options, guard.data, path.c_str());
    if (res != cgltf_result_success) {
        outError = "cgltf failed to load buffers for file: " + path;
        return false;
    }

    const cgltf_data* data = guard.data;

    // 1. Extract PBR materials (with resolved file paths + embedded GLB image bytes)
    const std::filesystem::path gltfDir = std::filesystem::path(path).parent_path();
    std::unordered_map<const cgltf_material*, int> matToIdx;
    outChar.materials.reserve(data->materials_count);
    for (cgltf_size mi = 0; mi < data->materials_count; ++mi) {
        const cgltf_material& m = data->materials[mi];
        MaterialSlot slot;
        slot.name = SafeStr(m.name);
        if (slot.name.empty()) {
            slot.name = "Material_" + std::to_string(mi);
        }
        if (m.has_pbr_metallic_roughness) {
            const auto& pbr = m.pbr_metallic_roughness;
            slot.baseColor = {
                Clamp(pbr.base_color_factor[0], 0.0f, 1.0f),
                Clamp(pbr.base_color_factor[1], 0.0f, 1.0f),
                Clamp(pbr.base_color_factor[2], 0.0f, 1.0f)
            };
            slot.metallic = Clamp(pbr.metallic_factor, 0.0f, 1.0f);
            slot.roughness = Clamp(pbr.roughness_factor, 0.04f, 1.0f);
            slot.albedoPath = TextureUri(pbr.base_color_texture, gltfDir);
            ExtractTextureBytes(pbr.base_color_texture, slot.albedoBytes);
            slot.roughnessPath = TextureUri(pbr.metallic_roughness_texture, gltfDir);
            ExtractTextureBytes(pbr.metallic_roughness_texture, slot.roughnessBytes);
            slot.metallicPath = slot.roughnessPath;
            slot.metallicBytes = slot.roughnessBytes;
        }
        slot.normalPath = TextureUri(m.normal_texture, gltfDir);
        ExtractTextureBytes(m.normal_texture, slot.normalBytes);
        if (m.alpha_mode == cgltf_alpha_mode_mask) {
            slot.alphaCutoff = m.alpha_cutoff > 0.0f ? m.alpha_cutoff : 0.35f;
        } else if (IsLikelyHairMaterialName(slot.name)) {
            slot.alphaCutoff = 0.35f;
        }
        matToIdx[&m] = static_cast<int>(outChar.materials.size());
        outChar.materials.push_back(std::move(slot));
    }

    // 2. Collect skin bones (or fallback to all named nodes when no skin exists)
    std::vector<const cgltf_node*> boneNodes;
    std::unordered_map<const cgltf_node*, int> boneToIdx;
    std::unordered_set<const cgltf_node*> seenBones;
    for (cgltf_size si = 0; si < data->skins_count; ++si) {
        const cgltf_skin& skin = data->skins[si];
        for (cgltf_size ji = 0; ji < skin.joints_count; ++ji) {
            const cgltf_node* jn = skin.joints[ji];
            if (jn && seenBones.insert(jn).second) {
                boneToIdx[jn] = static_cast<int>(boneNodes.size());
                boneNodes.push_back(jn);
            }
        }
    }
    if (boneNodes.empty()) {
        for (cgltf_size ni = 0; ni < data->nodes_count; ++ni) {
            const cgltf_node* n = &data->nodes[ni];
            if (!n->mesh && n->name && n->name[0] != '\0') {
                boneToIdx[n] = static_cast<int>(boneNodes.size());
                boneNodes.push_back(n);
            }
        }
    }

    std::vector<std::string> boneNames;
    boneNames.reserve(boneNodes.size());
    outChar.bones.reserve(boneNodes.size());
    for (const cgltf_node* n : boneNodes) {
        ImportedBone bone;
        bone.name = SafeStr(n->name);

        cgltf_float localMat[16]{};
        cgltf_float worldMat[16]{};
        cgltf_node_transform_local(n, localMat);
        cgltf_node_transform_world(n, worldMat);
        bone.localBindPos = {localMat[12], localMat[13], localMat[14]};
        bone.worldBindPos = {worldMat[12], worldMat[13], worldMat[14]};

        bone.parentIndex = -1;
        const cgltf_node* p = n->parent;
        while (p) {
            const auto it = boneToIdx.find(p);
            if (it != boneToIdx.end()) {
                bone.parentIndex = it->second;
                break;
            }
            p = p->parent;
        }
        boneNames.push_back(bone.name);
        outChar.bones.push_back(std::move(bone));
    }

    // 3. Extract primitives from all mesh nodes
    for (cgltf_size ni = 0; ni < data->nodes_count; ++ni) {
        const cgltf_node& node = data->nodes[ni];
        if (!node.mesh) {
            continue;
        }
        cgltf_float worldMat[16]{};
        cgltf_node_transform_world(&node, worldMat);

        const cgltf_mesh& mesh = *node.mesh;
        for (cgltf_size pi = 0; pi < mesh.primitives_count; ++pi) {
            const cgltf_primitive& prim = mesh.primitives[pi];
            if (prim.type != cgltf_primitive_type_triangles &&
                prim.type != cgltf_primitive_type_triangle_strip &&
                prim.type != cgltf_primitive_type_triangle_fan) {
                continue;
            }

            const cgltf_accessor* posAcc = FindAttribute(prim, cgltf_attribute_type_position);
            if (!posAcc || posAcc->count == 0) {
                continue;
            }
            const cgltf_accessor* normAcc = FindAttribute(prim, cgltf_attribute_type_normal);
            const cgltf_accessor* uvAcc = FindAttribute(prim, cgltf_attribute_type_texcoord, 0);
            const cgltf_accessor* colAcc = FindAttribute(prim, cgltf_attribute_type_color, 0);
            const cgltf_accessor* wtAcc = FindAttribute(prim, cgltf_attribute_type_weights, 0);

            int matIdx = -1;
            Vec3 matColor{0.72f, 0.70f, 0.67f};
            float matRough = 0.48f;
            float matMetal = 0.08f;
            if (prim.material) {
                const auto it = matToIdx.find(prim.material);
                if (it != matToIdx.end()) {
                    matIdx = it->second;
                    const MaterialSlot& ms = outChar.materials[static_cast<size_t>(matIdx)];
                    matColor = ms.baseColor;
                    matRough = ms.roughness;
                    matMetal = ms.metallic;
                }
            }

            std::vector<Vertex> primVerts(posAcc->count);
            for (cgltf_size vi = 0; vi < posAcc->count; ++vi) {
                float p[3] = {0.0f, 0.0f, 0.0f};
                cgltf_accessor_read_float(posAcc, vi, p, 3);

                Vertex v;
                v.pos = TransformPointColMajor(worldMat, {p[0], p[1], p[2]});
                if (normAcc && vi < normAcc->count) {
                    float n[3] = {0.0f, 1.0f, 0.0f};
                    cgltf_accessor_read_float(normAcc, vi, n, 3);
                    v.normal = TransformNormalColMajor(worldMat, {n[0], n[1], n[2]});
                } else {
                    v.normal = {0.0f, 1.0f, 0.0f};
                }
                if (colAcc && vi < colAcc->count) {
                    float c[4] = {1.0f, 1.0f, 1.0f, 1.0f};
                    cgltf_accessor_read_float(colAcc, vi, c, 4);
                    v.color = {
                        Clamp(c[0] * matColor.x, 0.0f, 1.0f),
                        Clamp(c[1] * matColor.y, 0.0f, 1.0f),
                        Clamp(c[2] * matColor.z, 0.0f, 1.0f)
                    };
                } else {
                    v.color = matColor;
                }
                if (wtAcc && vi < wtAcc->count) {
                    float w[4] = {0.0f, 0.0f, 0.0f, 0.0f};
                    cgltf_accessor_read_float(wtAcc, vi, w, 4);
                    v.weight = Clamp(std::max({w[0], w[1], w[2], w[3]}), 0.0f, 1.0f);
                }
                if (uvAcc && vi < uvAcc->count) {
                    float uv[2] = {0.0f, 0.0f};
                    cgltf_accessor_read_float(uvAcc, vi, uv, 2);
                    v.uv = {uv[0], uv[1]};
                }
                v.roughness = matRough;
                v.metallic = matMetal;
                v.materialId = matIdx >= 0 ? static_cast<float>(matIdx) : 0.0f;
                primVerts[vi] = v;
            }

            std::vector<uint32_t> rawIndices;
            if (prim.indices) {
                rawIndices.reserve(prim.indices->count);
                for (cgltf_size ii = 0; ii < prim.indices->count; ++ii) {
                    const cgltf_size idx = cgltf_accessor_read_index(prim.indices, ii);
                    rawIndices.push_back(static_cast<uint32_t>(idx));
                }
            } else {
                rawIndices.reserve(posAcc->count);
                for (cgltf_size vi = 0; vi < posAcc->count; ++vi) {
                    rawIndices.push_back(static_cast<uint32_t>(vi));
                }
            }

            SubMesh sub;
            sub.name = SafeStr(mesh.name);
            if (sub.name.empty()) {
                sub.name = SafeStr(node.name);
            }
            if (sub.name.empty()) {
                sub.name = "Primitive_" + std::to_string(ni) + "_" + std::to_string(pi);
            }
            sub.materialIndex = matIdx;

            auto emitTri = [&](uint32_t i0, uint32_t i1, uint32_t i2) {
                if (i0 >= primVerts.size() || i1 >= primVerts.size() || i2 >= primVerts.size()) {
                    return;
                }
                Vertex v0 = primVerts[i0];
                Vertex v1 = primVerts[i1];
                Vertex v2 = primVerts[i2];
                if (!normAcc) {
                    const Vec3 fn = Normalize(Cross(v1.pos - v0.pos, v2.pos - v0.pos));
                    v0.normal = fn;
                    v1.normal = fn;
                    v2.normal = fn;
                }
                const uint32_t base = static_cast<uint32_t>(sub.mesh.vertices.size());
                sub.mesh.vertices.push_back(v0);
                sub.mesh.vertices.push_back(v1);
                sub.mesh.vertices.push_back(v2);
                sub.mesh.indices.push_back(base + 0);
                sub.mesh.indices.push_back(base + 1);
                sub.mesh.indices.push_back(base + 2);
            };

            if (prim.type == cgltf_primitive_type_triangles) {
                for (size_t i = 0; i + 2 < rawIndices.size(); i += 3) {
                    emitTri(rawIndices[i + 0], rawIndices[i + 1], rawIndices[i + 2]);
                }
            } else if (prim.type == cgltf_primitive_type_triangle_strip) {
                for (size_t i = 0; i + 2 < rawIndices.size(); ++i) {
                    if ((i & 1u) == 0u) {
                        emitTri(rawIndices[i + 0], rawIndices[i + 1], rawIndices[i + 2]);
                    } else {
                        emitTri(rawIndices[i + 1], rawIndices[i + 0], rawIndices[i + 2]);
                    }
                }
            } else if (prim.type == cgltf_primitive_type_triangle_fan) {
                for (size_t i = 1; i + 1 < rawIndices.size(); ++i) {
                    emitTri(rawIndices[0], rawIndices[i], rawIndices[i + 1]);
                }
            }

            if (!sub.mesh.Empty()) {
                outChar.submeshes.push_back(std::move(sub));
            }
        }
    }

    if (outChar.submeshes.empty() && outChar.bones.empty()) {
        outError = "No valid triangle primitives or bones found in glTF: " + path;
        return false;
    }

    outChar.detectedPreset = DetectBoneMapPreset(boneNames);
    outChar.isMetaHuman = IsMetaHumanSkeleton(boneNames);
    outChar.boneMap = BuildCanonicalBoneMapping(boneNames, outChar.detectedPreset);
    NormalizeImportedCharacter(outChar, 1.78f);
    return true;
}

} // namespace cs
