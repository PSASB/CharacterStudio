#include "ObjLoader.h"

#include <algorithm>
#include <cfloat>
#include <fstream>
#include <sstream>
#include <vector>

namespace cs {

bool LoadObjMesh(const std::string& path, MeshData& outMesh, std::string& outError) {
    std::ifstream in(path);
    if (!in.is_open()) {
        outError = "Failed to open file: " + path;
        return false;
    }

    std::vector<Vec3> positions;
    std::vector<Vec3> normals;
    outMesh.Clear();

    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ss(line);
        std::string tag;
        ss >> tag;
        if (tag == "v") {
            Vec3 p;
            ss >> p.x >> p.y >> p.z;
            positions.push_back(p);
        } else if (tag == "vn") {
            Vec3 n;
            ss >> n.x >> n.y >> n.z;
            normals.push_back(Normalize(n));
        } else if (tag == "f") {
            std::vector<std::pair<int, int>> face;
            std::string tok;
            while (ss >> tok) {
                int vi = 0, ni = 0;
                const auto s1 = tok.find('/');
                if (s1 == std::string::npos) {
                    vi = std::stoi(tok);
                } else {
                    vi = std::stoi(tok.substr(0, s1));
                    const auto s2 = tok.find('/', s1 + 1);
                    if (s2 != std::string::npos && s2 + 1 < tok.size()) {
                        ni = std::stoi(tok.substr(s2 + 1));
                    }
                }
                if (vi < 0) vi = static_cast<int>(positions.size()) + vi + 1;
                if (ni < 0) ni = static_cast<int>(normals.size()) + ni + 1;
                face.push_back({vi - 1, ni - 1});
            }
            if (face.size() < 3) continue;

            for (size_t i = 1; i + 1 < face.size(); ++i) {
                const auto& a = face[0];
                const auto& b = face[i];
                const auto& c = face[i + 1];
                if (a.first < 0 || b.first < 0 || c.first < 0 ||
                    a.first >= static_cast<int>(positions.size()) ||
                    b.first >= static_cast<int>(positions.size()) ||
                    c.first >= static_cast<int>(positions.size())) {
                    continue;
                }
                const Vec3& p0 = positions[a.first];
                const Vec3& p1 = positions[b.first];
                const Vec3& p2 = positions[c.first];
                const Vec3 fn = Normalize(Cross(p1 - p0, p2 - p0));
                auto makeV = [&](const std::pair<int, int>& ref, const Vec3& p) {
                    Vertex v;
                    v.pos = p;
                    v.normal = (ref.second >= 0 && ref.second < static_cast<int>(normals.size()))
                        ? normals[ref.second] : fn;
                    // Sculptural matte warm-stone studio preview albedo
                    v.color = {0.72f, 0.70f, 0.67f};
                    v.roughness = 0.48f;
                    v.metallic = 0.08f;
                    v.materialId = 0.0f;
                    v.weight = 0.0f;
                    return v;
                };
                const uint32_t base = static_cast<uint32_t>(outMesh.vertices.size());
                outMesh.vertices.push_back(makeV(a, p0));
                outMesh.vertices.push_back(makeV(b, p1));
                outMesh.vertices.push_back(makeV(c, p2));
                outMesh.indices.push_back(base + 0);
                outMesh.indices.push_back(base + 1);
                outMesh.indices.push_back(base + 2);
            }
        }
    }

    if (outMesh.Empty()) {
        outError = "No valid triangles found in OBJ.";
        return false;
    }

    // Normalize scale to ~1.78m tall and rest bottom on Y = 0
    Vec3 mn{FLT_MAX, FLT_MAX, FLT_MAX}, mx{-FLT_MAX, -FLT_MAX, -FLT_MAX};
    for (const auto& v : outMesh.vertices) {
        mn.x = std::min(mn.x, v.pos.x); mn.y = std::min(mn.y, v.pos.y); mn.z = std::min(mn.z, v.pos.z);
        mx.x = std::max(mx.x, v.pos.x); mx.y = std::max(mx.y, v.pos.y); mx.z = std::max(mx.z, v.pos.z);
    }
    const float h = std::max(0.001f, mx.y - mn.y);
    const float scale = 1.78f / h;
    const float cx = (mn.x + mx.x) * 0.5f;
    const float cz = (mn.z + mx.z) * 0.5f;

    for (auto& v : outMesh.vertices) {
        v.pos.x = (v.pos.x - cx) * scale;
        v.pos.y = (v.pos.y - mn.y) * scale;
        v.pos.z = (v.pos.z - cz) * scale;
        // Sample illustrative shoulder weight wash for Rig preview
        const float dist = Length(v.pos - Vec3{0.20f, 1.44f, 0.0f});
        v.weight = Clamp(1.0f - dist / 0.42f, 0.0f, 1.0f);
    }
    return true;
}

} // namespace cs
