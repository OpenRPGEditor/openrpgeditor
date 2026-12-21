#pragma once
#include "Database/ProjectExtensions.hpp"

namespace editor {
using rpgm::projectExtensionsEnabled;

[[nodiscard]] inline bool hasLegacyProjectSettings(const std::filesystem::path& root) {
  std::error_code error;
  return !root.empty() && std::filesystem::is_directory(std::filesystem::symlink_status(root / "editor", error));
}

// Call after validating the project. The original editor directory is itself
// an ORE marker. Neither MV nor MZ creates it. A local .ore cache is independent.
[[nodiscard]] inline bool enableProjectExtensions(const std::filesystem::path& root) {
  namespace fs = std::filesystem;
  if (root.empty()) {
    return false;
  }

  std::error_code error;
  const auto directory = root / "oreconfig";
  const auto status = fs::symlink_status(directory, error);
  if (fs::is_directory(status)) {
    return true;
  }

  if (status.type() != fs::file_type::not_found || !fs::is_directory(root / "data", error)) {
    return false;
  }

  if (hasLegacyProjectSettings(root)) {
    fs::rename(root / "editor", directory, error);
  } else {
    fs::create_directory(directory, error);
  }

  return !error && projectExtensionsEnabled(root);
}
} // namespace editor
