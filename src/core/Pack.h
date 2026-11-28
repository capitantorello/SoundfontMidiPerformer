#pragma once

#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "Types.h"

namespace sint {

struct ExportOptions {
    bool all = true;
    std::set<std::string> registrationIds;
    bool includeScores = true;
    bool includeSoundFonts = false;
};

struct PackPreview {
    int formatVersion = 0;
    int registrations = 0;
    int playlists = 0;
    int scores = 0;
    int soundFonts = 0;
    std::uint64_t bytes = 0;
    std::string appVersion;
    std::vector<std::string> warnings;
};

enum class ImportMode { Merge, Replace };
enum class ConflictPolicy { CreateCopy, Replace, KeepExisting };

bool exportPack(const std::string& path, const AppSettings& settings,
                const ExportOptions& options, std::vector<std::string>* warnings,
                std::string* error);

bool inspectPack(const std::string& path, PackPreview* preview, std::string* error);

bool importPack(const std::string& path, AppSettings& settings, ImportMode mode,
                ConflictPolicy policy, std::vector<std::string>* warnings,
                std::string* error);

}  // namespace sint
