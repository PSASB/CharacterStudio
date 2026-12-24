#include "FbxLoader.h"
#include "BoneMapDetector.h"
#include "BvhLoader.h"
#include "GltfLoader.h"

#include <ufbx.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace cs {
namespace {

std::string UfbxStr(ufbx_string s) {
    if (!s.data || s.length == 0) {
        return {};
    }
    return std::string(s.data, s.length);
}

std::string ExtractTexturePath(const ufbx_texture* tex) {
    if (!tex) {
        return {};
    }
    if (tex->filename.length > 0) {
        return UfbxStr(tex->filename);
    }
    if (tex->relative_filename.length > 0) {
        return UfbxStr(tex->relative_filename);
    }
    if (tex->absolute_filename.length > 0) {
        return UfbxStr(tex->absolute_filename);
    }
    return {};
}

Vec3 ToVec3(ufbx_vec3 v) {
    return {static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)};
}

std::string LowerExtension(const std::string& path) {
    std::string ext = std::filesystem::path(path).extension().string();
    for (char& c : ext) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return ext;
}

} // namespace

bool LoadFbxCharacter(const std::string& path, ImportedCharacter& outChar, std::string& outError) {
    outChar.Clear();
    outChar.sourcePath = path;

    ufbx_load_opts opts{};
    opts.target_axes = ufbx_axes_right_handed_y_up;
    opts.target_unit_meters = 1.0f;
    opts.generate_missing_normals = true;
    opts.normalize_normals = true;
    opts.clean_skin_weights = true;
    opts.use_blender_pbr_material = true;
    opts.ignore_missing_external_files = true;

    ufbx_error error{};
    ufbx_scene* scene = ufbx_load_file(path.c_str(), &opts, &error);
    if (!scene) {
        if (error.description.length > 0) {
            outError = "ufbx failed to load '" + path + "': " + UfbxStr(error.description);
        } else {
            outError = "ufbx failed to load '" + path + "'.";
        }
        return false;
    }

    // 1. Extract materials and texture paths
    std::unordered_map<const ufbx_material*, int> materialToIndex;
    outChar.materials.reserve(scene->materials.count);
    for (size_t mi = 0; mi < scene->materials.count; ++mi) {
        const ufbx_material* mat = scene->materials.data[mi];
        if (!mat) {
            continue;
        }
        MaterialSlot slot;
        slot.name = UfbxStr(mat->name);
        if (slot.name.empty()) {
            slot.name = "Material_" + std::to_string(mi);
        }

        if (mat->pbr.base_color.has_value) {
            slot.baseColor = {
                Clamp(static_cast<float>(mat->pbr.base_color.value_vec4.x), 0.0f, 1.0f),
                Clamp(static_cast<float>(mat->pbr.base_color.value_vec4.y), 0.0f, 1.0f),
                Clamp(static_cast<float>(mat->pbr.base_color.value_vec4.z), 0.0f, 1.0f)
            };
        } else if (mat->fbx.diffuse_color.has_value) {
            const float factor = mat->fbx.diffuse_factor.has_value
                ? static_cast<float>(mat->fbx.diffuse_factor.value_real)
                : 1.0f;
            slot.baseColor = {
                Clamp(static_cast<float>(mat->fbx.diffuse_color.value_vec4.x) * factor, 0.0f, 1.0f),
                Clamp(static_cast<float>(mat->fbx.diffuse_color.value_vec4.y) * factor, 0.0f, 1.0f),
                Clamp(static_cast<float>(mat->fbx.diffuse_color.value_vec4.z) * factor, 0.0f, 1.0f)
            };
        }

        if (mat->pbr.roughness.has_value) {
            slot.roughness = Clamp(static_cast<float>(mat->pbr.roughness.value_real), 0.04f, 1.0f);
        }
        if (mat->pbr.metalness.has_value) {
            slot.metallic = Clamp(static_cast<float>(mat->pbr.metalness.value_real), 0.0f, 1.0f);
        }

        if (mat->pbr.base_color.texture) {
            slot.albedoPath = ExtractTexturePath(mat->pbr.base_color.texture);
        } else if (mat->fbx.diffuse_color.texture) {
            slot.albedoPath = ExtractTexturePath(mat->fbx.diffuse_color.texture);
        }

        if (mat->pbr.normal_map.texture) {
            slot.normalPath = ExtractTexturePath(mat->pbr.normal_map.texture);
        } else if (mat->fbx.normal_map.texture) {
            slot.normalPath = ExtractTexturePath(mat->fbx.normal_map.texture);
        } else if (mat->fbx.bump.texture) {
            slot.normalPath = ExtractTexturePath(mat->fbx.bump.texture);
        }

        if (mat->pbr.roughness.texture) {
            slot.roughnessPath = ExtractTexturePath(mat->pbr.roughness.texture);
        }
        if (mat->pbr.metalness.texture) {
            slot.metallicPath = ExtractTexturePath(mat->pbr.metalness.texture);
        }

        // Resolve relative texture paths next to the FBX file
        const auto baseDir = std::filesystem::path(path).parent_path();
        auto resolveTex = [&](std::string& tp) {
            if (tp.empty()) return;
            std::filesystem::path p(tp);
            if (!std::filesystem::exists(p) && !baseDir.empty()) {
                const auto rel = baseDir / p.filename();
                if (std::filesystem::exists(rel)) tp = rel.string();
            }
        };
        resolveTex(slot.albedoPath);
        resolveTex(slot.normalPath);
        resolveTex(slot.roughnessPath);
        resolveTex(slot.metallicPath);

        if (IsLikelyHairMaterialName(slot.name) || mat->features.opacity.enabled) {
            slot.alphaCutoff = 0.35f;
        }

        materialToIndex[mat] = static_cast<int>(outChar.materials.size());
        outChar.materials.push_back(std::move(slot));
    }

    // 2. Collect bone nodes (explicit bones + skin cluster bone nodes)
    std::unordered_set<const ufbx_node*> boneNodeSet;
    for (size_t ni = 0; ni < scene->nodes.count; ++ni) {
        const ufbx_node* node = scene->nodes.data[ni];
        if (!node) {
            continue;
        }
        if (node->bone) {
            boneNodeSet.insert(node);
        }
        if (node->mesh) {
            for (size_t si = 0; si < node->mesh->skin_deformers.count; ++si) {
                const ufbx_skin_deformer* skin = node->mesh->skin_deformers.data[si];
                if (!skin) {
                    continue;
                }
                for (size_t ci = 0; ci < skin->clusters.count; ++ci) {
                    const ufbx_skin_cluster* cluster = skin->clusters.data[ci];
                    if (cluster && cluster->bone_node) {
                        boneNodeSet.insert(cluster->bone_node);
                    }
                }
            }
        }
    }

    std::vector<const ufbx_node*> boneNodes;
    std::unordered_map<const ufbx_node*, int> boneToIndex;
    boneNodes.reserve(boneNodeSet.size());
    for (size_t ni = 0; ni < scene->nodes.count; ++ni) {
        const ufbx_node* node = scene->nodes.data[ni];
        if (node && boneNodeSet.find(node) != boneNodeSet.end()) {
            boneToIndex[node] = static_cast<int>(boneNodes.size());
            boneNodes.push_back(node);
        }
    }

    outChar.bones.reserve(boneNodes.size());
    std::vector<std::string> boneNames;
    boneNames.reserve(boneNodes.size());
    for (const ufbx_node* node : boneNodes) {
        ImportedBone bone;
        bone.name = UfbxStr(node->name);
        bone.localBindPos = ToVec3(node->local_transform.translation);
        bone.worldBindPos = ToVec3(node->node_to_world.cols[3]);
        bone.parentIndex = -1;
        const ufbx_node* p = node->parent;
        while (p) {
            const auto it = boneToIndex.find(p);
            if (it != boneToIndex.end()) {
                bone.parentIndex = it->second;
                break;
            }
            p = p->parent;
        }
        boneNames.push_back(bone.name);
        outChar.bones.push_back(std::move(bone));
    }

    // 3. Collect blendshape names
    std::unordered_set<std::string> seenBlendShapes;
    for (size_t bi = 0; bi < scene->blend_channels.count; ++bi) {
        const ufbx_blend_channel* ch = scene->blend_channels.data[bi];
        if (!ch) {
            continue;
        }
        std::string name = UfbxStr(ch->name);
        if (name.empty() && ch->target_shape) {
            name = UfbxStr(ch->target_shape->name);
        }
        if (!name.empty() && seenBlendShapes.insert(name).second) {
            outChar.blendShapeNames.push_back(std::move(name));
        }
    }
    for (size_t bi = 0; bi < scene->blend_shapes.count; ++bi) {
        const ufbx_blend_shape* shape = scene->blend_shapes.data[bi];
        if (!shape) {
            continue;
        }
        std::string name = UfbxStr(shape->name);
        if (!name.empty() && seenBlendShapes.insert(name).second) {
            outChar.blendShapeNames.push_back(std::move(name));
        }
    }

    // 4. Extract triangulated meshes
    std::vector<uint32_t> triIndices;
    for (size_t ni = 0; ni < scene->nodes.count; ++ni) {
        const ufbx_node* node = scene->nodes.data[ni];
        if (!node || !node->mesh) {
            continue;
        }
        const ufbx_mesh* mesh = node->mesh;
        if (!mesh->vertex_position.exists || mesh->num_faces == 0) {
            continue;
        }

        // Precompute top bone influence weight per logical vertex for Rig preview
        std::vector<float> topVertexWeight(mesh->num_vertices, 0.0f);
        if (mesh->skin_deformers.count > 0 && mesh->skin_deformers.data[0]) {
            const ufbx_skin_deformer* skin = mesh->skin_deformers.data[0];
            const size_t vCount = std::min(mesh->num_vertices, skin->vertices.count);
            for (size_t lv = 0; lv < vCount; ++lv) {
                const ufbx_skin_vertex sv = skin->vertices.data[lv];
                float maxW = 0.0f;
                for (uint32_t wi = 0; wi < sv.num_weights; ++wi) {
                    const size_t wIdx = static_cast<size_t>(sv.weight_begin) + wi;
                    if (wIdx < skin->weights.count) {
                        maxW = std::max(maxW, static_cast<float>(skin->weights.data[wIdx].weight));
                    }
                }
                topVertexWeight[lv] = Clamp(maxW, 0.0f, 1.0f);
            }
        }

        SubMesh sub;
        sub.name = UfbxStr(node->name);
        if (sub.name.empty()) {
            sub.name = UfbxStr(mesh->name);
        }
        if (sub.name.empty()) {
            sub.name = "Mesh_" + std::to_string(ni);
        }

        // Resolve default material index for the node
        int defaultMatIdx = -1;
        if (node->materials.count > 0 && node->materials.data[0]) {
            const auto it = materialToIndex.find(node->materials.data[0]);
            if (it != materialToIndex.end()) {
                defaultMatIdx = it->second;
            }
        } else if (mesh->materials.count > 0 && mesh->materials.data[0]) {
            const auto it = materialToIndex.find(mesh->materials.data[0]);
            if (it != materialToIndex.end()) {
                defaultMatIdx = it->second;
            }
        }
        sub.materialIndex = defaultMatIdx;

        const size_t maxTriIdx = std::max<size_t>(3, mesh->max_face_triangles * 3);
        if (triIndices.size() < maxTriIdx) {
            triIndices.resize(maxTriIdx);
        }

        const ufbx_matrix geomToWorld = node->geometry_to_world;
        const bool hasNormals = mesh->vertex_normal.exists;
        const bool hasColors = mesh->vertex_color.exists;
        const bool hasUvs = mesh->vertex_uv.exists;

        sub.mesh.vertices.reserve(mesh->num_triangles * 3);
        sub.mesh.indices.reserve(mesh->num_triangles * 3);

        for (size_t fi = 0; fi < mesh->faces.count; ++fi) {
            if (fi < mesh->face_hole.count && mesh->face_hole.data[fi]) {
                continue;
            }
            const ufbx_face face = mesh->faces.data[fi];
            const uint32_t numTris = ufbx_triangulate_face(triIndices.data(), triIndices.size(), mesh, face);
            if (numTris == 0) {
                continue;
            }

            int matIdx = defaultMatIdx;
            if (fi < mesh->face_material.count) {
                const uint32_t localMat = mesh->face_material.data[fi];
                const ufbx_material* matPtr = nullptr;
                if (localMat < node->materials.count) {
                    matPtr = node->materials.data[localMat];
                } else if (localMat < mesh->materials.count) {
                    matPtr = mesh->materials.data[localMat];
                }
                if (matPtr) {
                    const auto it = materialToIndex.find(matPtr);
                    if (it != materialToIndex.end()) {
                        matIdx = it->second;
                    }
                }
            }

            Vec3 matColor{0.72f, 0.70f, 0.67f};
            float matRough = 0.48f;
            float matMetal = 0.08f;
            if (matIdx >= 0 && static_cast<size_t>(matIdx) < outChar.materials.size()) {
                matColor = outChar.materials[static_cast<size_t>(matIdx)].baseColor;
                matRough = outChar.materials[static_cast<size_t>(matIdx)].roughness;
                matMetal = outChar.materials[static_cast<size_t>(matIdx)].metallic;
            }

            for (uint32_t ti = 0; ti < numTris; ++ti) {
                Vertex triVerts[3];
                for (uint32_t corner = 0; corner < 3; ++corner) {
                    const uint32_t meshIdx = triIndices[static_cast<size_t>(ti) * 3 + corner];
                    const ufbx_vec3 pLocal = ufbx_get_vertex_vec3(&mesh->vertex_position, meshIdx);
                    const ufbx_vec3 pWorld = ufbx_transform_position(&geomToWorld, pLocal);

                    Vertex v;
                    v.pos = ToVec3(pWorld);
                    if (hasNormals) {
                        const ufbx_vec3 nLocal = ufbx_get_vertex_vec3(&mesh->vertex_normal, meshIdx);
                        const ufbx_vec3 nWorld = ufbx_transform_direction(&geomToWorld, nLocal);
                        v.normal = Normalize(ToVec3(nWorld));
                    }
                    if (hasColors) {
                        const ufbx_vec4 c = ufbx_get_vertex_vec4(&mesh->vertex_color, meshIdx);
                        v.color = {
                            Clamp(static_cast<float>(c.x), 0.0f, 1.0f),
                            Clamp(static_cast<float>(c.y), 0.0f, 1.0f),
                            Clamp(static_cast<float>(c.z), 0.0f, 1.0f)
                        };
                    } else {
                        v.color = matColor;
                    }
                    if (hasUvs) {
                        const ufbx_vec2 u = ufbx_get_vertex_vec2(&mesh->vertex_uv, meshIdx);
                        v.uv = {static_cast<float>(u.x), 1.0f - static_cast<float>(u.y)};
                    }
                    v.roughness = matRough;
                    v.metallic = matMetal;
                    v.materialId = matIdx >= 0 ? static_cast<float>(matIdx) : 0.0f;

                    if (meshIdx < mesh->vertex_indices.count) {
                        const uint32_t lv = mesh->vertex_indices.data[meshIdx];
                        if (lv < topVertexWeight.size()) {
                            v.weight = topVertexWeight[lv];
                        }
                    }
                    triVerts[corner] = v;
                }

                if (!hasNormals) {
                    const Vec3 fn = Normalize(Cross(triVerts[1].pos - triVerts[0].pos,
                                                    triVerts[2].pos - triVerts[0].pos));
                    triVerts[0].normal = fn;
                    triVerts[1].normal = fn;
                    triVerts[2].normal = fn;
                }

                const uint32_t base = static_cast<uint32_t>(sub.mesh.vertices.size());
                sub.mesh.vertices.push_back(triVerts[0]);
                sub.mesh.vertices.push_back(triVerts[1]);
                sub.mesh.vertices.push_back(triVerts[2]);
                sub.mesh.indices.push_back(base + 0);
                sub.mesh.indices.push_back(base + 1);
                sub.mesh.indices.push_back(base + 2);
            }
        }

        if (!sub.mesh.Empty()) {
            outChar.submeshes.push_back(std::move(sub));
        }
    }

    ufbx_free_scene(scene);

    if (outChar.submeshes.empty() && outChar.bones.empty()) {
        outError = "No meshes or bones found in FBX: " + path;
        return false;
    }

    outChar.detectedPreset = DetectBoneMapPreset(boneNames);
    outChar.isMetaHuman = IsMetaHumanSkeleton(boneNames);
    outChar.boneMap = BuildCanonicalBoneMapping(boneNames, outChar.detectedPreset);
    NormalizeImportedCharacter(outChar, 1.78f);
    return true;
}

bool LoadCharacterAsset(const std::string& path, ImportedCharacter& outChar, std::string& outError) {
    const std::string ext = LowerExtension(path);
    if (ext == ".fbx") {
        return LoadFbxCharacter(path, outChar, outError);
    }
    if (ext == ".glb" || ext == ".gltf") {
        return LoadGltfCharacter(path, outChar, outError);
    }
    if (ext == ".bvh") {
        return LoadBvhCharacter(path, outChar, outError);
    }
    outError = "Unsupported character asset extension '" + ext + "' for file: " + path;
    return false;
}

} // namespace cs
