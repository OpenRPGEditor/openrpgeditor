#ifndef ORE_PLUGIN_CHANGES_HPP
#define ORE_PLUGIN_CHANGES_HPP

#include "glacier/core/Settings.hpp"
#include "glacier/core/SettingsManager.hpp"

#include <cstddef>
#include <filesystem>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace editor {
class PluginChanges {
public:
  using Path = std::filesystem::path;
  using Json = nlohmann::ordered_json;

  static constexpr std::size_t MAX_MANIFEST_BYTES = 1024UZ * 1024UZ;

  explicit PluginChanges(const glacier::SettingsManager& settings);
  [[nodiscard]] std::string stageManifest(const Path& directory, const Json& original, const Json& draft);
  [[nodiscard]] bool setPreference(std::string_view key, bool enabled);
  [[nodiscard]] bool commit(const glacier::SettingsManager& settings) const;

private:
  struct File {
    Path path;
    std::string original;
    std::string contents;
  };

  std::vector<File> m_files;
  glacier::Settings m_preferences;
};
} // namespace editor

#endif
