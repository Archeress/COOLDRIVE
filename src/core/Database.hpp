#pragma once

#include "Common.hpp"
#include <fstream>
#include <string>
#include <vector>
#include <unordered_map>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cstring>

namespace aio {

class DatabaseManager {
public:
    static void SaveOffsets(const std::string& gameName, const std::unordered_map<std::string, aio::OffsetInfo>& offsets) {
        auto all = LoadAllOffsets();
        for (const auto& [label, info] : offsets) {
            all[gameName][label] = info;
        }
        SaveAllOffsets(all);
    }

    static std::unordered_map<std::string, OffsetInfo> LoadOffsets(const std::string& gameName) {
        auto all = LoadAllOffsets();
        auto it = all.find(gameName);
        if (it == all.end()) return {};
        return it->second;
    }

    static void SaveVisionProfiles(const std::string& gameName, const std::unordered_map<std::string, VisionProfile>& profiles) {
        auto all = LoadAllVisionProfiles();
        for (const auto& [label, profile] : profiles) {
            all[gameName][label] = profile;
        }
        SaveAllVisionProfiles(all);
    }

    static std::unordered_map<std::string, VisionProfile> LoadVisionProfiles(const std::string& gameName) {
        auto all = LoadAllVisionProfiles();
        auto it = all.find(gameName);
        if (it == all.end()) return {};
        return it->second;
    }

private:
    static std::string GetOffsetDBPath() { return "autonomous_offsets.db"; }
    static std::string GetVisionDBPath() { return "autonomous_vision_profiles.db"; }

    static std::vector<std::string> Split(const std::string& s, char delimiter) {
        std::vector<std::string> tokens;
        std::string token;
        std::istringstream tokenStream(s);
        while (std::getline(tokenStream, token, delimiter)) {
            tokens.push_back(token);
        }
        return tokens;
    }

    static std::unordered_map<std::string, std::unordered_map<std::string, OffsetInfo>> LoadAllOffsets() {
        std::unordered_map<std::string, std::unordered_map<std::string, OffsetInfo>> all;
        std::ifstream file(GetOffsetDBPath());
        if (!file.is_open()) return all;

        std::string line;
        while (std::getline(file, line)) {
            auto parts = Split(line, '|');
            if (parts.size() != 4) continue;
            OffsetInfo info{};
            std::strncpy(info.moduleName, parts[2].c_str(), sizeof(info.moduleName) - 1);
            info.moduleName[sizeof(info.moduleName) - 1] = '\0';
            try {
                info.offset = std::stoull(parts[3], nullptr, 16);
            } catch (...) {
                continue;
            }
            info.label = parts[1];
            all[parts[0]][parts[1]] = info;
        }
        return all;
    }

    static void SaveAllOffsets(const std::unordered_map<std::string, std::unordered_map<std::string, OffsetInfo>>& all) {
        std::ofstream file(GetOffsetDBPath(), std::ios::trunc);
        if (!file.is_open()) return;

        for (const auto& [game, labels] : all) {
            for (const auto& [label, info] : labels) {
                file << game << "|" << label << "|" << info.moduleName << "|"
                     << std::hex << info.offset << std::dec << "\n";
            }
        }
    }

    static std::unordered_map<std::string, std::unordered_map<std::string, VisionProfile>> LoadAllVisionProfiles() {
        std::unordered_map<std::string, std::unordered_map<std::string, VisionProfile>> all;
        std::ifstream file(GetVisionDBPath());
        if (!file.is_open()) return all;

        std::string line;
        while (std::getline(file, line)) {
            auto parts = Split(line, '|');
            // game|label|x|y|w|h|numeric|preferYellow
            if (parts.size() != 8) continue;
            VisionProfile p{};
            try {
                p.x = std::stof(parts[2]);
                p.y = std::stof(parts[3]);
                p.w = std::stof(parts[4]);
                p.h = std::stof(parts[5]);
                p.numeric = (parts[6] == "1");
                p.preferYellow = (parts[7] == "1");
            } catch (...) {
                continue;
            }
            all[parts[0]][parts[1]] = p;
        }
        return all;
    }

    static void SaveAllVisionProfiles(const std::unordered_map<std::string, std::unordered_map<std::string, VisionProfile>>& all) {
        std::ofstream file(GetVisionDBPath(), std::ios::trunc);
        if (!file.is_open()) return;

        file << std::fixed << std::setprecision(6);
        for (const auto& [game, profiles] : all) {
            for (const auto& [label, p] : profiles) {
                file << game << "|" << label << "|" << p.x << "|" << p.y << "|"
                     << p.w << "|" << p.h << "|" << (p.numeric ? 1 : 0) << "|"
                     << (p.preferYellow ? 1 : 0) << "\n";
            }
        }
    }
};

} // namespace aio
