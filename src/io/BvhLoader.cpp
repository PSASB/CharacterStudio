#include "BvhLoader.h"
#include "BoneMapDetector.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace cs {
namespace {

constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;

enum class ChannelType : uint8_t {
    XPos,
    YPos,
    ZPos,
    XRot,
    YRot,
    ZRot
};

struct BvhJoint {
    std::string name;
    int parent = -1;
    Vec3 offset{};
    std::vector<ChannelType> channels;
};

std::string ToLower(const std::string& s) {
    std::string out = s;
    for (char& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

std::string Trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

Mat4 RotX(float rad) {
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    Mat4 r = Mat4::Identity();
    r.m[1][1] = c;  r.m[1][2] = -s;
    r.m[2][1] = s;  r.m[2][2] = c;
    return r;
}

Mat4 RotY(float rad) {
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    Mat4 r = Mat4::Identity();
    r.m[0][0] = c;  r.m[0][2] = s;
    r.m[2][0] = -s; r.m[2][2] = c;
    return r;
}

Mat4 RotZ(float rad) {
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    Mat4 r = Mat4::Identity();
    r.m[0][0] = c;  r.m[0][1] = -s;
    r.m[1][0] = s;  r.m[1][1] = c;
    return r;
}

bool ParseChannelToken(const std::string& tok, ChannelType& outType) {
    const std::string low = ToLower(tok);
    if (low == "xposition") { outType = ChannelType::XPos; return true; }
    if (low == "yposition") { outType = ChannelType::YPos; return true; }
    if (low == "zposition") { outType = ChannelType::ZPos; return true; }
    if (low == "xrotation") { outType = ChannelType::XRot; return true; }
    if (low == "yrotation") { outType = ChannelType::YRot; return true; }
    if (low == "zrotation") { outType = ChannelType::ZRot; return true; }
    return false;
}

bool ParseBvhInternal(
    const std::string& path,
    std::vector<BvhJoint>& outJoints,
    ImportedClip& outClip,
    std::string& outError) {
    std::ifstream in(path);
    if (!in.is_open()) {
        outError = "Failed to open BVH file: " + path;
        return false;
    }

    outJoints.clear();
    outClip = ImportedClip{};
    outClip.name = std::filesystem::path(path).stem().string();

    std::vector<int> stack;
    int endSiteDepth = 0;
    bool inMotion = false;
    int expectedFrames = 0;
    float frameTime = 1.0f / 30.0f;

    std::string rawLine;
    while (std::getline(in, rawLine)) {
        const std::string line = Trim(rawLine);
        if (line.empty()) {
            continue;
        }

        if (!inMotion) {
            std::istringstream ss(line);
            std::string tag;
            ss >> tag;
            const std::string tagLow = ToLower(tag);

            if (tagLow == "hierarchy") {
                continue;
            }
            if (tagLow == "root" || tagLow == "joint") {
                std::string name;
                std::getline(ss, name);
                name = Trim(name);
                if (name.empty()) {
                    name = "Joint_" + std::to_string(outJoints.size());
                }
                BvhJoint j;
                j.name = std::move(name);
                j.parent = stack.empty() ? -1 : stack.back();
                const int newIdx = static_cast<int>(outJoints.size());
                outJoints.push_back(std::move(j));
                stack.push_back(newIdx);
            } else if (tagLow == "end") {
                // "End Site" block: ignore its OFFSET/braces for channel indexing
                ++endSiteDepth;
            } else if (tagLow == "{") {
                continue;
            } else if (tagLow == "}") {
                if (endSiteDepth > 0) {
                    --endSiteDepth;
                } else if (!stack.empty()) {
                    stack.pop_back();
                }
            } else if (tagLow == "offset") {
                if (endSiteDepth == 0 && !stack.empty()) {
                    BvhJoint& cur = outJoints[static_cast<size_t>(stack.back())];
                    ss >> cur.offset.x >> cur.offset.y >> cur.offset.z;
                }
            } else if (tagLow == "channels") {
                if (endSiteDepth == 0 && !stack.empty()) {
                    int count = 0;
                    ss >> count;
                    if (count < 0) {
                        outError = "Negative channel count in BVH: " + path;
                        return false;
                    }
                    BvhJoint& cur = outJoints[static_cast<size_t>(stack.back())];
                    cur.channels.reserve(static_cast<size_t>(count));
                    for (int ci = 0; ci < count; ++ci) {
                        std::string chTok;
                        if (!(ss >> chTok)) {
                            outError = "Truncated CHANNELS line in BVH: " + path;
                            return false;
                        }
                        ChannelType ct{};
                        if (!ParseChannelToken(chTok, ct)) {
                            outError = "Unknown BVH channel '" + chTok + "' in: " + path;
                            return false;
                        }
                        cur.channels.push_back(ct);
                    }
                }
            } else if (tagLow == "motion") {
                inMotion = true;
            }
        } else {
            const std::string low = ToLower(line);
            if (low.rfind("frames:", 0) == 0) {
                expectedFrames = std::stoi(Trim(line.substr(7)));
            } else if (low.rfind("frame time:", 0) == 0) {
                frameTime = std::stof(Trim(line.substr(11)));
                break;
            }
        }
    }

    if (outJoints.empty()) {
        outError = "No joints parsed from BVH file: " + path;
        return false;
    }

    size_t totalChannels = 0;
    outClip.jointNames.reserve(outJoints.size());
    for (const auto& j : outJoints) {
        outClip.jointNames.push_back(j.name);
        totalChannels += j.channels.size();
    }

    outClip.fps = (frameTime > 1e-6f) ? (1.0f / frameTime) : 30.0f;

    std::vector<float> frameValues;
    frameValues.reserve(totalChannels);
    std::vector<Mat4> worldMats(outJoints.size());

    if (expectedFrames > 0) {
        outClip.jointPositions.reserve(static_cast<size_t>(expectedFrames) * outJoints.size());
    }

    int framesParsed = 0;
    while (std::getline(in, rawLine)) {
        const std::string line = Trim(rawLine);
        if (line.empty()) {
            continue;
        }
        frameValues.clear();
        std::istringstream ss(line);
        float val = 0.0f;
        while (ss >> val) {
            frameValues.push_back(val);
        }
        if (frameValues.size() < totalChannels) {
            // Skip trailing partial/comment lines cleanly if we already got expected frames.
            if (expectedFrames > 0 && framesParsed >= expectedFrames) {
                break;
            }
            outError = "BVH frame " + std::to_string(framesParsed) + " has " +
                       std::to_string(frameValues.size()) + " values, expected " +
                       std::to_string(totalChannels) + ".";
            return false;
        }

        size_t chCursor = 0;
        for (size_t ji = 0; ji < outJoints.size(); ++ji) {
            const BvhJoint& j = outJoints[ji];
            Vec3 pos = j.offset;
            Mat4 rot = Mat4::Identity();

            for (ChannelType ct : j.channels) {
                const float v = frameValues[chCursor++];
                switch (ct) {
                    case ChannelType::XPos: pos.x = (j.parent < 0) ? v : (j.offset.x + v); break;
                    case ChannelType::YPos: pos.y = (j.parent < 0) ? v : (j.offset.y + v); break;
                    case ChannelType::ZPos: pos.z = (j.parent < 0) ? v : (j.offset.z + v); break;
                    case ChannelType::XRot: rot = Mat4::Mul(rot, RotX(v * kDegToRad)); break;
                    case ChannelType::YRot: rot = Mat4::Mul(rot, RotY(v * kDegToRad)); break;
                    case ChannelType::ZRot: rot = Mat4::Mul(rot, RotZ(v * kDegToRad)); break;
                }
            }

            const Mat4 localMat = Mat4::Mul(Mat4::Translation(pos), rot);
            if (j.parent >= 0) {
                worldMats[ji] = Mat4::Mul(worldMats[static_cast<size_t>(j.parent)], localMat);
            } else {
                worldMats[ji] = localMat;
            }

            outClip.jointPositions.push_back({
                worldMats[ji].m[0][3],
                worldMats[ji].m[1][3],
                worldMats[ji].m[2][3]
            });
        }

        ++framesParsed;
        if (expectedFrames > 0 && framesParsed >= expectedFrames) {
            break;
        }
    }

    outClip.frameCount = framesParsed;
    if (outClip.frameCount == 0) {
        outError = "No motion frames found in BVH file: " + path;
        return false;
    }
    return true;
}

} // namespace

bool LoadBvhClip(const std::string& path, ImportedClip& outClip, std::string& outError) {
    std::vector<BvhJoint> joints;
    return ParseBvhInternal(path, joints, outClip, outError);
}

bool LoadBvhCharacter(const std::string& path, ImportedCharacter& outChar, std::string& outError) {
    outChar.Clear();
    outChar.sourcePath = path;

    std::vector<BvhJoint> joints;
    ImportedClip clip;
    if (!ParseBvhInternal(path, joints, clip, outError)) {
        return false;
    }

    outChar.bones.reserve(joints.size());
    for (size_t i = 0; i < joints.size(); ++i) {
        ImportedBone bone;
        bone.name = joints[i].name;
        bone.parentIndex = joints[i].parent;
        bone.localBindPos = joints[i].offset;
        if (i < clip.jointPositions.size()) {
            bone.worldBindPos = clip.jointPositions[i];
        }
        outChar.bones.push_back(std::move(bone));
    }

    outChar.detectedPreset = DetectBoneMapPreset(clip.jointNames);
    outChar.isMetaHuman = IsMetaHumanSkeleton(clip.jointNames);
    outChar.boneMap = BuildCanonicalBoneMapping(clip.jointNames, outChar.detectedPreset);
    outChar.clips.push_back(std::move(clip));
    return true;
}

} // namespace cs
