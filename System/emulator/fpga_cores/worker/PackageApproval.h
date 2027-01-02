#pragma once

#include <filesystem>
#include <memory>
#include <string_view>

namespace CoreWorker {
using ApprovedFile = std::shared_ptr<void>;

bool verifyManifest(std::string_view manifest, const std::filesystem::path &signature);
ApprovedFile verifyFile(const std::filesystem::path &path, std::string_view expectedHash);

#ifdef __APPLE__
struct StagedPlugin {
    std::filesystem::path path;
    ApprovedFile hold;
};

StagedPlugin stageVerifiedPlugin(const std::filesystem::path &path, std::string_view expectedHash);
#endif
}
