#include "Editor/App/ProjectWorkspace.hpp"
#include "Database/ISettingsManager.hpp"
#include "Database/JsonFormat.hpp"
#include "Database/ProjectExtensions.hpp"
#include "Editor/App/StartupProject.hpp"
#include "Editor/Map/MapZoom.hpp"
#include "glacier/core/Settings.hpp"
#include "glacier/util/Math.hpp"
#include <array>
#include <charconv>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string_view>
#include <system_error>
#include <utility>

namespace editor {
namespace {
using Json = glacier::Settings::Json;
using Settings = glacier::Settings;

rpgm::JsonFormat readFormat(const Json& source, rpgm::JsonFormat format = {}) {
  constexpr int maxIndent = 8;
  const auto indent = source.find("indent");
  if (indent != source.end() && indent->is_number_integer() && *indent > 0 && *indent <= maxIndent) {
    format.indent = indent->get<int>();
  }

  const auto minify = source.find("minify");
  if (minify != source.end() && minify->is_boolean()) {
    format.minify = minify->get<bool>();
  }

  return format;
}

Json workspaceKeys(const Json& source) {
  auto result = Json::object();
  for (const auto& [key, value] : source.items()) {
    if (key.starts_with("dock.") || key == "workspace" || key == "zoomStep" || key == "zoomPercent" || key == "editorPage" || key == "mapMode") {
      result[key] = value;
    }
  }

  return result;
}

bool readLocal(const TransientSettingsManager& store, Json& data) {
  const auto settings = store.getJson();
  const auto workspace = settings.find("workspace");
  if (workspace == settings.end()) {
    return true;
  }

  if (!workspace->is_object()) {
    return false;
  }

  const auto glacier = workspace->find("glacier");
  if (glacier == workspace->end()) {
    return true;
  }

  if (!glacier->is_object()) {
    return false;
  }

  data = *glacier;
  return true;
}
} // namespace

void configureJsonFormat(const Settings& global, const std::filesystem::path& root, const Json& project) {
  const auto& settings = global.getJson();
  const auto entry = settings.find("jsonFormat");
  const auto defaults = entry == settings.end() ? rpgm::JsonFormat{} : readFormat(*entry);
  auto format = defaults;
  if (!root.empty()) {
    if (const auto shared = project.find("jsonFormat"); shared != project.end()) {
      format = readFormat(*shared, defaults);
    }

    if (const auto projects = settings.find("projectJsonFormat"); projects != settings.end()) {
      const auto local = projects->find(startup::projectKey(root));
      if (local != projects->end()) {
        format = readFormat(*local, format);
      }
    }
  }

  rpgm::setJsonFormatHook([defaults, format, directory = root.lexically_normal()](const std::filesystem::path& file) {
    if (directory.empty() || file.empty()) {
      return defaults;
    }

    const auto relative = file.lexically_normal().lexically_relative(directory);
    return relative.empty() || *relative.begin() == ".." ? defaults : format;
  });
}

Settings loadWorkspace(const std::filesystem::path& root, const Settings& global) {
  Settings result;
  if (global.value("workspace") == "1") {
    result.merge(workspaceKeys(global.getJson()));
  }

  const auto& store = TransientSettingsManager::instance();
  auto local = Json::object();
  if (!root.empty() && store.canSaveProject(root) && readLocal(store, local) && local.contains("workspace")) {
    Settings candidate;
    candidate.merge(workspaceKeys(local));
    if (candidate.value("workspace") == "1") {
      return candidate;
    }
  }

  return result;
}

int workspaceZoomStep(const Settings& settings) {
  const auto number = [](std::string_view text) -> std::optional<int> {
    int value{};
    const auto* first = text.data();
    const auto* end = first + text.size();
    const auto parsed = std::from_chars(first, end, value);
    if (parsed.ec == std::errc{} && parsed.ptr == end) {
      return value;
    }

    return {};
  };

  constexpr int increment = 100 / MapZoom::ACTUAL;
  if (const auto percent = number(settings.value("zoomPercent")); percent && *percent >= increment * MapZoom::MINIMUM && *percent <= increment * MapZoom::MAXIMUM && *percent % increment == 0) {
    return *percent / increment;
  }

  // Legacy zoomStep was an index into a table of tile widths at 48 pixels per tile.
  static constexpr std::array legacyWidths{5, 6, 7, 8, 9, 10, 11, 12, 14, 16, 18, 20, 22, 24, 28, 32, 36, 40, 44, 48, 54, 60, 66, 72};
  constexpr int quarter = 48 / MapZoom::ACTUAL;
  if (const auto index = number(settings.value("zoomStep")); index && *index >= 0 && std::cmp_less(*index, legacyWidths.size())) {
    return glacier::util::max(MapZoom::MINIMUM, (legacyWidths.at(static_cast<std::size_t>(*index)) + (quarter / 2)) / quarter);
  }

  return MapZoom::ACTUAL;
}

bool saveWorkspace(const std::filesystem::path& root, Settings& global, const Settings& state) {
  auto values = workspaceKeys(state.getJson());
  values["workspace"] = "1";
  auto& store = TransientSettingsManager::instance();
  if (!root.empty() && store.canSaveProject(root)) {
    auto local = Json::object();
    if (!readLocal(store, local)) {
      return false;
    }

    local.update(values);
    store.setValue("workspace/glacier", local);
    return store.saveProject(root);
  }

  // Never leak a broken project's layout to all other projects.
  if (!root.empty() && rpgm::projectExtensionsEnabled(root)) {
    return false;
  }

  global.merge(values);
  return true;
}
} // namespace editor
