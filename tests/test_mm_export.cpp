#include "../src/export/GlbExporter.h"
#include "../src/export/MmdbExporter.h"
#include "../src/motion_matching/MotionDatabase.h"
#include "../src/physics/CharacterPhysics.h"
#include "../runtime_sdk/motion_matching_rt.h"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

namespace {

bool IsFiniteVec3(const cs::Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

uint32_t ReadU32(const std::vector<uint8_t>& buf, size_t offset) {
    uint32_t value = 0;
    assert(offset + 4 <= buf.size());
    std::memcpy(&value, buf.data() + offset, 4);
    return value;
}

cs::MeshData MakeTestTriangleMesh() {
    cs::MeshData mesh;
    mesh.vertices = {
        {{-0.5f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.8f, 0.3f, 0.2f}},
        {{ 0.5f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.2f, 0.8f, 0.3f}},
        {{ 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.2f, 0.4f, 0.9f}},
    };
    mesh.indices = {0, 1, 2};
    return mesh;
}

void TestMotionDatabase() {
    const auto clips = cs::GenerateProceduralLocomotionLibrary();
    assert(clips.size() == 8);

    cs::MotionDatabase db;
    db.BuildDatabase(clips);
    assert(db.IsBuilt());
    assert(db.FrameCount() > 100);

    // Query forward run: future positions along +Z at ~4.2 m/s, facing +Z.
    std::array<float, cs::kFeatureDim> runQuery = {{
        0.0f, 0.84f,   // +0.2s
        0.0f, 1.68f,   // +0.4s
        0.0f, 2.52f,   // +0.6s
        0.0f, 4.20f,   // +1.0s
        0.0f, 1.00f,   // dir +0.4s
        0.0f, 1.00f,   // dir +1.0s
        0.12f, 0.0f,   // foot L
        -0.12f, 0.0f,  // foot R
        0.0f, 4.20f    // hip vel
    }};

    const cs::MotionSearchResult res = db.Search(runQuery, cs::FeatureWeights{}, cs::MotionTag::All);
    assert(res.valid);
    assert(res.searchTimeMs < 2.0f);
    assert(res.clipIdx < clips.size());
    assert((clips[res.clipIdx].tag & cs::MotionTag::Run) != 0u);
    assert(clips[res.clipIdx].name.find("Run") != std::string::npos);
    assert(std::isfinite(res.totalCost) && res.totalCost >= 0.0f);

    // Tag filtering should restrict search to Idle clip only.
    const cs::MotionSearchResult idleRes = db.Search(runQuery, cs::FeatureWeights{}, cs::MotionTag::Idle);
    assert(idleRes.valid);
    assert(clips[idleRes.clipIdx].name == "Idle_Loop");

    // Verify trajectory warping rotates joints around hips without NaN.
    const cs::Pose* basePose = db.GetPose(res.clipIdx, res.frameIdx);
    assert(basePose != nullptr);
    cs::Pose warped = *basePose;
    cs::ApplyTrajectoryWarping(warped, 0.6f, 0.75f);
    for (int j = 0; j < cs::J_Count; ++j) {
        assert(IsFiniteVec3(warped.positions[j]));
    }
    assert(std::abs(warped.positions[cs::J_Hips].x - basePose->positions[cs::J_Hips].x) < 1e-5f);
    assert(std::abs(warped.positions[cs::J_Hips].z - basePose->positions[cs::J_Hips].z) < 1e-5f);
}

void TestInertializer() {
    const auto clips = cs::GenerateProceduralLocomotionLibrary();
    const cs::Pose& poseA = clips[0].frames.front(); // Idle
    const cs::Pose& poseB = clips[2].frames.front(); // Run

    cs::Inertializer init(0.12f);
    init.TriggerTransition(poseA, poseB);
    const float initialOffset = init.MaxOffsetMagnitude();
    assert(initialOffset > 0.01f);

    float prevMaxErr = initialOffset;
    cs::Pose blended = poseA;
    for (int i = 0; i < 60; ++i) {
        blended = init.Update(1.0f / 60.0f, poseB);
        for (int j = 0; j < cs::J_Count; ++j) {
            assert(IsFiniteVec3(blended.positions[j]));
        }
        const float err = init.MaxOffsetMagnitude();
        assert(err <= prevMaxErr + 1e-4f);
        prevMaxErr = err;
    }

    assert(init.MaxOffsetMagnitude() < 0.01f);
}

void TestCharacterController() {
    cs::TestCourseGeometry course;
    cs::CharacterController cc;

    // 1. Fall under gravity and land on flat ground.
    cc.Reset({0.0f, 3.0f, 0.0f});
    assert(!cc.IsGrounded());
    for (int i = 0; i < 120; ++i) {
        cc.Step(1.0f / 60.0f, {0.0f, 0.0f, 0.0f}, false, &course);
    }
    assert(cc.IsGrounded());
    assert(std::abs(cc.Position().y - course.groundY) < 1e-3f);

    // 2. Walk up ramp/slope and remain grounded above groundY.
    cc.Reset({3.0f, 0.0f, 0.5f});
    cc.Step(1.0f / 60.0f, {0.0f, 0.0f, 0.0f}, false, &course);
    assert(cc.IsGrounded());
    for (int i = 0; i < 45; ++i) {
        cc.Step(1.0f / 60.0f, {0.0f, 0.0f, 1.0f}, false, &course);
    }
    assert(cc.IsGrounded());
    assert(cc.Position().z > course.rampMinZ && cc.Position().z < course.rampMaxZ);
    assert(cc.Position().y > 0.25f);

    // 3. Climb staircase steps (0.18m rise <= 0.25m stepOffset).
    cc.Reset({-3.0f, 0.0f, 0.6f});
    cc.Step(1.0f / 60.0f, {0.0f, 0.0f, 0.0f}, false, &course);
    assert(cc.IsGrounded());
    for (int i = 0; i < 30; ++i) {
        cc.Step(1.0f / 60.0f, {0.0f, 0.0f, 1.0f}, false, &course);
    }
    assert(cc.IsGrounded());
    assert(cc.Position().y >= course.stairStepRise * 2.0f - 1e-3f);

    // 4. Steep ramp (> slopeLimitDeg) blocks climbing.
    cc.Reset({7.0f, 0.0f, 0.7f});
    cc.Step(1.0f / 60.0f, {0.0f, 0.0f, 0.0f}, false, &course);
    assert(cc.IsGrounded());
    for (int i = 0; i < 30; ++i) {
        cc.Step(1.0f / 60.0f, {0.0f, 0.0f, 1.0f}, false, &course);
    }
    assert(cc.Position().z <= course.steepMinZ + 0.1f);
    assert(cc.Position().y < 0.1f);

    // 5. Jump leaves the ground.
    cc.Reset({0.0f, 0.0f, 0.0f});
    cc.Step(1.0f / 60.0f, {0.0f, 0.0f, 0.0f}, false, &course);
    assert(cc.IsGrounded());
    const float yBeforeJump = cc.Position().y;
    cc.Step(1.0f / 60.0f, {0.0f, 0.0f, 0.0f}, true, &course);
    assert(!cc.IsGrounded());
    assert(cc.Position().y > yBeforeJump);
}

void TestMmdbRoundTrip(const std::filesystem::path& tempDir) {
    const auto clips = cs::GenerateProceduralLocomotionLibrary();
    cs::MotionDatabase db;
    db.BuildDatabase(clips);

    const std::filesystem::path binPath = tempDir / "test_db.mmdb";
    const std::filesystem::path schemaPath = tempDir / "test_db_schema.json";

    const bool saved = cs::SaveMmdbFile(binPath.string(), schemaPath.string(), db);
    assert(saved);
    assert(std::filesystem::exists(binPath));
    assert(std::filesystem::exists(schemaPath));
    assert(std::filesystem::file_size(schemaPath) > 64);

    cs::rt::MotionDatabase rtDb;
    const bool loaded = rtDb.LoadFromFile(binPath.string());
    assert(loaded);
    assert(rtDb.IsLoaded());
    assert(rtDb.Header().magic == cs::rt::kMmdbMagic);
    assert(rtDb.Header().version == cs::rt::kMmdbVersion);
    assert(rtDb.FrameCount() == static_cast<uint32_t>(db.FrameCount()));
    assert(rtDb.FeatureDim() == static_cast<uint32_t>(cs::kFeatureDim));
    assert(std::abs(rtDb.SampleRateHz() - db.SampleRateHz()) < 1e-4f);

    // Exact round-trip query on a sampled database frame.
    const size_t testIdx = db.FrameCount() / 2;
    const auto& raw = db.RawFeatures()[testIdx];
    const auto& expectedEntry = db.Entries()[testIdx];

    const cs::rt::QueryResult rtRes = rtDb.SearchRaw(raw.data(), cs::MotionTag::All);
    assert(rtRes.valid);
    assert(rtRes.clipIndex == expectedEntry.clipIdx);
    assert(rtRes.frameIndex == expectedEntry.frameIdx);
    assert(rtRes.totalCost < 1e-6f);

    // Verify QueryInput search API also returns a valid match for forward run.
    cs::rt::QueryInput q{};
    q.desiredPosZ[0] = 0.84f;
    q.desiredPosZ[1] = 1.68f;
    q.desiredPosZ[2] = 2.52f;
    q.desiredPosZ[3] = 4.20f;
    q.desiredDirZ[0] = 1.0f;
    q.desiredDirZ[1] = 1.0f;
    const cs::rt::QueryResult qRes = rtDb.Search(q);
    assert(qRes.valid);
}

void TestGlbExporter(const std::filesystem::path& tempDir) {
    const cs::MeshData mesh = MakeTestTriangleMesh();
    const auto clips = cs::GenerateProceduralLocomotionLibrary();
    const cs::Pose& skelPose = clips.front().frames.front();

    const std::filesystem::path glbPath = tempDir / "test_asset.glb";
    const bool ok = cs::ExportGlb(glbPath.string(), mesh, &skelPose, "UnitTestHero");
    assert(ok);
    assert(std::filesystem::exists(glbPath));

    std::ifstream in(glbPath, std::ios::binary);
    assert(in.is_open());
    std::vector<uint8_t> bytes(
        (std::istreambuf_iterator<char>(in)),
        std::istreambuf_iterator<char>());

    assert(bytes.size() >= 28);
    const uint32_t magic = ReadU32(bytes, 0);
    const uint32_t version = ReadU32(bytes, 4);
    const uint32_t length = ReadU32(bytes, 8);
    assert(magic == 0x46546C67u);
    assert(version == 2u);
    assert(length == static_cast<uint32_t>(bytes.size()));

    const uint32_t jsonChunkLen = ReadU32(bytes, 12);
    const uint32_t jsonChunkType = ReadU32(bytes, 16);
    assert(jsonChunkType == 0x4E4F534Au);
    assert((jsonChunkLen % 4u) == 0u);

    const size_t binHeaderOffset = 20u + jsonChunkLen;
    assert(binHeaderOffset + 8u <= bytes.size());
    const uint32_t binChunkLen = ReadU32(bytes, binHeaderOffset);
    const uint32_t binChunkType = ReadU32(bytes, binHeaderOffset + 4u);
    assert(binChunkType == 0x004E4942u);
    assert((binChunkLen % 4u) == 0u);
    assert(binHeaderOffset + 8u + binChunkLen == bytes.size());
}

} // namespace

int main() {
    const std::filesystem::path tempDir =
        std::filesystem::temp_directory_path() / "cs_mm_export_tests";
    std::filesystem::create_directories(tempDir);

    TestMotionDatabase();
    TestInertializer();
    TestCharacterController();
    TestMmdbRoundTrip(tempDir);
    TestGlbExporter(tempDir);

    std::filesystem::remove_all(tempDir);

    std::cout << "[mm_export_tests] All tests passed.\n";
    return 0;
}
