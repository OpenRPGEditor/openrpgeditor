#pragma once

#include "glacier/core/SettingsManager.hpp"
#include <cstdlib>
#include <filesystem>
#include <vector>

namespace ore::script {
class PluginPaths {
public:
  static std::filesystem::path settings() { return glacier::SettingsManager("OpenRPGEditor", "OpenRPGEditor").configDirectory() / "plugins"; }

  static std::filesystem::path user() {
#ifdef __linux__
    // Preserve the original SDL preference path, including the spelling of the published organization ID.
    std::filesystem::path base;
    if (const auto* data = std::getenv("XDG_DATA_HOME"))
      base = data;
    if (!base.is_absolute()) {
      if (const auto* home = std::getenv("HOME"))
        base = std::filesystem::path(home) / ".local/share";
    }
    if (base.is_absolute())
      return base / "io.gitgud.antidote.openrgpeditor/OpenRPGEditor/plugins";
#endif
    return settings();
  }

  static std::vector<std::filesystem::path> search(const std::filesystem::path& project, const std::filesystem::path& installed) {
    std::vector<std::filesystem::path> roots{project, installed};
    if (installed == user() && installed != settings())
      roots.push_back(settings());
    return roots;
  }

  static bool installed(const std::filesystem::path& root) { return root.is_absolute() && (root == user() || root == settings()); }
};
} // namespace ore::script
