#pragma once

#include "Editor/App/UserData.hpp"
#include "glacier/core/SettingsManager.hpp"
#include <filesystem>
#include <vector>

namespace ore::script {
class PluginPaths {
public:
  static std::filesystem::path settings() {
    return glacier::SettingsManager("OpenRPGEditor", "OpenRPGEditor").configDirectory() / "plugins";
  }

  static std::filesystem::path user() {
    const auto directory = editor::userDataDirectory();
    return directory.empty() ? settings() : directory / "plugins";
  }

  static std::vector<std::filesystem::path> search(const std::filesystem::path& project, const std::filesystem::path& installed) {
    std::vector<std::filesystem::path> roots{project, installed};
    if (installed == user() && installed != settings()) {
      roots.push_back(settings());
    }

    return roots;
  }

  static bool installed(const std::filesystem::path& root) {
    return root.is_absolute() && (root == user() || root == settings());
  }
};
} // namespace ore::script
