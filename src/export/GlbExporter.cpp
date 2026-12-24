#include "GlbExporter.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <sstream>
#include <vector>

namespace cs {

namespace {

constexpr uint32_t kGlbMagic = 0x46546C67u;     // "glTF"
constexpr uint32_t kGlbVersion = 2u;
constexpr uint32_t kChunkTypeJson = 0x4E4F534Au; // "JSON"
constexpr uint32_t kChunkTypeBin  = 0x004E4942u; // "BIN\0"

std::string EscapeJson(const std::string& input) {
    std::string out;
    out.reserve(input.size() + 8);
    for (char ch : input) {
        switch (ch) {
            case '\"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out.push_back(ch); break;
        }
    }
    return out;
}

void AppendBytes(std::vector<uint8_t>& buf, const void* data, size_t size) {
    const auto* bytes = static_cast<const uint8_t*>(data);
    buf.insert(buf.end(), bytes, bytes + size);
}

void AlignBuffer(std::vector<uint8_t>& buf, uint8_t padByte) {
    const size_t rem = buf.size() % 4u;
    if (rem != 0u) {
        buf.insert(buf.end(), 4u - rem, padByte);
    }
}

void WriteU32(std::ofstream& out, uint32_t value) {
    out.write(reinterpret_cast<const char*>(&value), sizeof(value));
}

} // namespace

bool ExportGlb(
    const std::string& path,
    const MeshData& mesh,
    const Pose* optionalSkeleton,
    const std::string& assetName) {
    if (path.empty() || mesh.Empty()) {
        return false;
    }

    const size_t vertCount = mesh.vertices.size();
    const size_t idxCount = mesh.indices.size();

    // Separate interleaved mesh attributes into tightly packed glTF buffers.
    std::vector<float> positions;
    std::vector<float> normals;
    std::vector<float> colors;
    positions.reserve(vertCount * 3);
    normals.reserve(vertCount * 3);
    colors.reserve(vertCount * 3);

    float minX = std::numeric_limits<float>::max();
    float minY = std::numeric_limits<float>::max();
    float minZ = std::numeric_limits<float>::max();
    float maxX = std::numeric_limits<float>::lowest();
    float maxY = std::numeric_limits<float>::lowest();
    float maxZ = std::numeric_limits<float>::lowest();

    for (const Vertex& v : mesh.vertices) {
        positions.push_back(v.pos.x);
        positions.push_back(v.pos.y);
        positions.push_back(v.pos.z);

        minX = std::min(minX, v.pos.x);
        minY = std::min(minY, v.pos.y);
        minZ = std::min(minZ, v.pos.z);
        maxX = std::max(maxX, v.pos.x);
        maxY = std::max(maxY, v.pos.y);
        maxZ = std::max(maxZ, v.pos.z);

        const Vec3 n = Normalize(v.normal);
        normals.push_back(n.x);
        normals.push_back(n.y);
        normals.push_back(n.z);

        colors.push_back(Clamp(v.color.x, 0.0f, 1.0f));
        colors.push_back(Clamp(v.color.y, 0.0f, 1.0f));
        colors.push_back(Clamp(v.color.z, 0.0f, 1.0f));
    }

    std::vector<uint8_t> bin;
    const size_t posOffset = 0;
    const size_t posBytes = positions.size() * sizeof(float);
    AppendBytes(bin, positions.data(), posBytes);
    AlignBuffer(bin, 0x00);

    const size_t nrmOffset = bin.size();
    const size_t nrmBytes = normals.size() * sizeof(float);
    AppendBytes(bin, normals.data(), nrmBytes);
    AlignBuffer(bin, 0x00);

    const size_t colOffset = bin.size();
    const size_t colBytes = colors.size() * sizeof(float);
    AppendBytes(bin, colors.data(), colBytes);
    AlignBuffer(bin, 0x00);

    const size_t idxOffset = bin.size();
    const size_t idxBytes = idxCount * sizeof(uint32_t);
    AppendBytes(bin, mesh.indices.data(), idxBytes);
    AlignBuffer(bin, 0x00);

    // Build glTF 2.0 JSON payload.
    const std::string safeName = EscapeJson(assetName.empty() ? "CharacterStudio_Asset" : assetName);

    std::ostringstream json;
    json.precision(6);
    json << std::fixed;
    json << "{";
    json << "\"asset\":{\"version\":\"2.0\",\"generator\":\"CharacterStudio\"},";
    json << "\"scene\":0,";

    if (optionalSkeleton != nullptr) {
        // Node 0 = Mesh, Node 1..J_Count = Skeleton joints (Hips at node 1 is root).
        json << "\"scenes\":[{\"name\":\"" << safeName << "\",\"nodes\":[0,1]}],";
        json << "\"nodes\":[";
        json << "{\"name\":\"" << safeName << "_Mesh\",\"mesh\":0},";

        const auto& hierarchy = GetSkeletonHierarchy();
        for (int j = 0; j < J_Count; ++j) {
            const int parent = hierarchy[j].parent;
            const Vec3 localT = (parent >= 0)
                ? (optionalSkeleton->positions[j] - optionalSkeleton->positions[parent])
                : optionalSkeleton->positions[j];

            json << "{\"name\":\"" << EscapeJson(hierarchy[j].name) << "\"";
            json << ",\"translation\":[" << localT.x << "," << localT.y << "," << localT.z << "]";

            // Collect direct children.
            std::vector<int> children;
            for (int c = 0; c < J_Count; ++c) {
                if (hierarchy[c].parent == j) {
                    children.push_back(c + 1); // +1 because node 0 is the mesh
                }
            }
            if (!children.empty()) {
                json << ",\"children\":[";
                for (size_t k = 0; k < children.size(); ++k) {
                    if (k > 0) json << ",";
                    json << children[k];
                }
                json << "]";
            }
            json << "}";
            if (j + 1 < J_Count) json << ",";
        }
        json << "],";
    } else {
        json << "\"scenes\":[{\"name\":\"" << safeName << "\",\"nodes\":[0]}],";
        json << "\"nodes\":[{\"name\":\"" << safeName << "_Mesh\",\"mesh\":0}],";
    }

    json << "\"materials\":[{\"name\":\"DefaultPBR\",\"pbrMetallicRoughness\":{"
         << "\"baseColorFactor\":[1.0,1.0,1.0,1.0],\"metallicFactor\":0.2,\"roughnessFactor\":0.6}}],";

    json << "\"meshes\":[{\"name\":\"" << safeName << "_Mesh\",\"primitives\":[{"
         << "\"attributes\":{\"POSITION\":0,\"NORMAL\":1,\"COLOR_0\":2},"
         << "\"indices\":3,\"material\":0,\"mode\":4}]}],";

    json << "\"accessors\":[";
    json << "{\"bufferView\":0,\"componentType\":5126,\"count\":" << vertCount
         << ",\"type\":\"VEC3\",\"min\":[" << minX << "," << minY << "," << minZ
         << "],\"max\":[" << maxX << "," << maxY << "," << maxZ << "]},";
    json << "{\"bufferView\":1,\"componentType\":5126,\"count\":" << vertCount << ",\"type\":\"VEC3\"},";
    json << "{\"bufferView\":2,\"componentType\":5126,\"count\":" << vertCount << ",\"type\":\"VEC3\"},";
    json << "{\"bufferView\":3,\"componentType\":5125,\"count\":" << idxCount << ",\"type\":\"SCALAR\"}";
    json << "],";

    json << "\"bufferViews\":[";
    json << "{\"buffer\":0,\"byteOffset\":" << posOffset << ",\"byteLength\":" << posBytes << ",\"target\":34962},";
    json << "{\"buffer\":0,\"byteOffset\":" << nrmOffset << ",\"byteLength\":" << nrmBytes << ",\"target\":34962},";
    json << "{\"buffer\":0,\"byteOffset\":" << colOffset << ",\"byteLength\":" << colBytes << ",\"target\":34962},";
    json << "{\"buffer\":0,\"byteOffset\":" << idxOffset << ",\"byteLength\":" << idxBytes << ",\"target\":34963}";
    json << "],";

    json << "\"buffers\":[{\"byteLength\":" << bin.size() << "}]";
    json << "}";

    const std::string jsonStr = json.str();
    std::vector<uint8_t> jsonChunk(jsonStr.begin(), jsonStr.end());
    AlignBuffer(jsonChunk, 0x20); // glTF 2.0 spec requires space padding for JSON chunk

    const uint32_t totalLength =
        12u +
        8u + static_cast<uint32_t>(jsonChunk.size()) +
        8u + static_cast<uint32_t>(bin.size());

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }

    // 12-byte GLB header.
    WriteU32(out, kGlbMagic);
    WriteU32(out, kGlbVersion);
    WriteU32(out, totalLength);

    // JSON chunk.
    WriteU32(out, static_cast<uint32_t>(jsonChunk.size()));
    WriteU32(out, kChunkTypeJson);
    out.write(reinterpret_cast<const char*>(jsonChunk.data()), static_cast<std::streamsize>(jsonChunk.size()));

    // BIN chunk.
    WriteU32(out, static_cast<uint32_t>(bin.size()));
    WriteU32(out, kChunkTypeBin);
    out.write(reinterpret_cast<const char*>(bin.data()), static_cast<std::streamsize>(bin.size()));

    return out.good();
}

} // namespace cs
