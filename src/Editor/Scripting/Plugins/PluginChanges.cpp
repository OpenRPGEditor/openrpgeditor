#include "Editor/Scripting/Plugins/PluginChanges.hpp"
#include "Editor/Scripting/Plugins/PluginInfo.hpp"
#include "Editor/Scripting/Plugins/PluginProjectStore.hpp"
#include "glacier/core/SettingsManager.hpp"
#include "glacier/core/Translation.hpp"

#include <chrono>
#include <filesystem>
#include <format>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace editor {
namespace fs = std::filesystem;

PluginChanges::PluginChanges(const glacier::SettingsManager& settings)
: m_preferences(settings.settings()) {}

std::string PluginChanges::stageManifest(const Path& directory, const Json& original, const Json& draft) {
  std::string issue;
  const auto info = PluginInfo::parse(draft, issue);
  if (!info) {
    return issue.empty() ? glacier::tr("Invalid plugin manifest.") : issue;
  }

  const auto path = directory / "meta.json";
  std::error_code error;
  std::string source;
  if (fs::is_symlink(directory, error) || error || fs::is_symlink(path, error) || error || !PluginProjectStore::readText(path, source) || Json::parse(source, nullptr, false) != original) {
    return glacier::tr("The manifest changed outside the editor or could not be saved.");
  }

  auto updated = draft;
  updated.update(Json{{"version", info->version.toString()}, {"last-modified", std::format("{:%FT%TZ}", std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()))}});
  auto bytes = updated.dump(2, ' ', false, Json::error_handler_t::replace) + '\n';
  if (bytes.size() > MAX_MANIFEST_BYTES || Json::parse(bytes, nullptr, false) != updated) {
    return glacier::tr("Invalid plugin manifest.");
  }

  m_files.push_back({.path = path, .original = std::move(source), .contents = std::move(bytes)});
  return {};
}

bool PluginChanges::setPreference(std::string_view key, bool enabled) {
  return m_preferences.setValue(key, enabled ? "true" : "false");
}

bool PluginChanges::commit(const glacier::SettingsManager& settings) const {
  std::vector<PluginProjectStore::Change> changes;
  changes.reserve(m_files.size() + 1);
  for (const auto& file : m_files) {
    changes.push_back({.path = file.path, .contents = file.contents, .original = file.original});
  }

  // Keep the preference bytes alive until the manifest batch has been published.
  std::string original;
  std::string contents;
  if (m_preferences.getJson() != settings.getJson()) {
    const auto path = settings.settingsFilePath();
    std::error_code error;
    fs::create_directories(path.parent_path(), error);
    if (error) {
      return false;
    }

    const bool exists = fs::exists(path, error);
    if (error || (exists && (fs::is_symlink(path, error) || error || !PluginProjectStore::readText(path, original) || Json::parse(original, nullptr, false) != settings.getJson()))) {
      return false;
    }

    contents = m_preferences.serialize();
    changes.push_back({.path = path, .contents = contents, .original = exists ? std::optional<std::string_view>(original) : std::nullopt});
  }

  return PluginProjectStore::writeFiles(changes);
}
} // namespace editor
