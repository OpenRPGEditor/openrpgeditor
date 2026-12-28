#pragma once
#include <filesystem>
#include <nlohmann/json_fwd.hpp>
#include <system_error>

namespace rpgm {
[[nodiscard]] bool validConstants(const nlohmann::ordered_json& object);
[[nodiscard]] bool validLocale(const nlohmann::ordered_json& document);
[[nodiscard]] bool validTemplate(const nlohmann::ordered_json& entry);
[[nodiscard]] bool validTopic(const nlohmann::ordered_json& topic);

// RPG Maker rewrites the entire project file when saving. Only the presence
// of this shared project directory opts a project into editor extensions.
[[nodiscard]] inline bool projectExtensionsEnabled(const std::filesystem::path& project) {
  namespace fs = std::filesystem;
  if (project.empty()) {
    return false;
  }

  std::error_code ec;
  const auto status = fs::status(project, ec);
  if (ec || (!fs::is_regular_file(status) && !fs::is_directory(status))) {
    return false;
  }

  const auto& root = fs::is_directory(status) ? project : project.parent_path();
  return fs::is_directory(fs::symlink_status(root / "oreconfig", ec));
}
} // namespace rpgm
