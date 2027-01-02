#pragma once

#include <filesystem>
#include <string>

namespace editor {
// Return an empty string on success. Publish only complete exports.
[[nodiscard]] std::string exportWeb(const std::filesystem::path& source, const std::filesystem::path& destination, const std::filesystem::path& entry);

[[nodiscard]] int runDeploymentSession(const std::filesystem::path& project, const std::filesystem::path& entry);
} // namespace editor
