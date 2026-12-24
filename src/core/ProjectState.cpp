#include "ProjectState.h"

#include <fstream>
#include <sstream>
#include <string>

namespace cs {

bool SaveProjectFile(const std::string& path, const StudioState& state) {
    std::ofstream out(path, std::ios::trunc);
    if (!out.is_open()) return false;

    out << "{\n";
    out << "  \"format\": \"CharacterStudio.mmproj\",\n";
    out << "  \"version\": 1,\n";
    out << "  \"assetName\": \"" << state.loadedAssetName << "\",\n";
    out << "  \"focalLengthMm\": " << state.focalLengthMm << ",\n";
    out << "  \"apertureFStop\": " << state.apertureFStop << ",\n";
    out << "  \"skyRotationDeg\": " << state.skyRotationDeg << ",\n";
    out << "  \"exposureEv\": " << state.exposureEv << ",\n";
    out << "  \"matMetallic\": " << state.matMetallic << ",\n";
    out << "  \"matRoughness\": " << state.matRoughness << ",\n";
    out << "  \"matClearcoat\": " << state.matClearcoat << ",\n";
    out << "  \"matSheen\": " << state.matSheen << ",\n";
    out << "  \"matSkinSSS\": " << state.matSkinSSS << ",\n";
    out << "  \"toneMapper\": " << static_cast<int>(state.toneMapper) << ",\n";
    out << "  \"boneMapPreset\": " << static_cast<int>(state.boneMapPreset) << ",\n";
    out << "  \"dqsEnabled\": " << (state.dqsEnabled ? "true" : "false") << ",\n";
    out << "  \"weightTrajPos\": " << state.weightTrajPos << ",\n";
    out << "  \"weightTrajDir\": " << state.weightTrajDir << ",\n";
    out << "  \"weightFootPos\": " << state.weightFootPos << ",\n";
    out << "  \"inertializeBlendSec\": " << state.inertializeBlendSec << "\n";
    out << "}\n";
    return out.good();
}

static void ParseFloat(const std::string& line, const char* key, float& target) {
    const auto pos = line.find(key);
    if (pos == std::string::npos) return;
    const auto colon = line.find(':', pos);
    if (colon == std::string::npos) return;
    try { target = std::stof(line.substr(colon + 1)); } catch (...) {}
}

static void ParseInt(const std::string& line, const char* key, int& target) {
    const auto pos = line.find(key);
    if (pos == std::string::npos) return;
    const auto colon = line.find(':', pos);
    if (colon == std::string::npos) return;
    try { target = std::stoi(line.substr(colon + 1)); } catch (...) {}
}

bool LoadProjectFile(const std::string& path, StudioState& state) {
    std::ifstream in(path);
    if (!in.is_open()) return false;

    std::string line;
    while (std::getline(in, line)) {
        ParseFloat(line, "\"focalLengthMm\"", state.focalLengthMm);
        ParseFloat(line, "\"apertureFStop\"", state.apertureFStop);
        ParseFloat(line, "\"skyRotationDeg\"", state.skyRotationDeg);
        ParseFloat(line, "\"exposureEv\"", state.exposureEv);
        ParseFloat(line, "\"matMetallic\"", state.matMetallic);
        ParseFloat(line, "\"matRoughness\"", state.matRoughness);
        ParseFloat(line, "\"matClearcoat\"", state.matClearcoat);
        ParseFloat(line, "\"matSheen\"", state.matSheen);
        ParseFloat(line, "\"matSkinSSS\"", state.matSkinSSS);
        ParseFloat(line, "\"weightTrajPos\"", state.weightTrajPos);
        ParseFloat(line, "\"weightTrajDir\"", state.weightTrajDir);
        ParseFloat(line, "\"weightFootPos\"", state.weightFootPos);
        ParseFloat(line, "\"inertializeBlendSec\"", state.inertializeBlendSec);

        int tm = static_cast<int>(state.toneMapper);
        ParseInt(line, "\"toneMapper\"", tm);
        if (tm >= 0 && tm <= 2) state.toneMapper = static_cast<ToneMapper>(tm);

        int bp = static_cast<int>(state.boneMapPreset);
        ParseInt(line, "\"boneMapPreset\"", bp);
        if (bp >= 0 && bp <= 5) state.boneMapPreset = static_cast<BoneMapPreset>(bp);

        if (line.find("\"dqsEnabled\"") != std::string::npos) {
            state.dqsEnabled = (line.find("true") != std::string::npos);
        }
    }
    return true;
}

} // namespace cs
