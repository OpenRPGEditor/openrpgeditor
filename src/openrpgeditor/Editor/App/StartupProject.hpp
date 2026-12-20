#pragma once

#include "glacier/core/Settings.hpp"
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

namespace editor::startup {
inline std::filesystem::path path(std::string_view text) {
  if (text.empty() || text.find_first_of("\r\n\0", 0, 3) != std::string_view::npos)
    return {};
  return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

inline std::filesystem::path legacyConfig() {
  std::filesystem::path root;
#if defined(_WIN32)
  if (const auto* appData = _wgetenv(L"APPDATA"))
    root = appData;
#elif defined(__APPLE__)
  if (const auto* home = std::getenv("HOME"))
    root = path(home) / "Library/Application Support";
#else
  if (const auto* data = std::getenv("XDG_DATA_HOME"); data && *data)
    root = path(data);
  else if (const auto* home = std::getenv("HOME"))
    root = path(home) / ".local/share";
#endif
  if (!root.is_absolute())
    return {};
  // Keep the original spelling of the organization ID.
  return root / "io.gitgud.antidote.openrgpeditor" / "OpenRPGEditor" / "config.json";
}

inline bool validMarker(const std::filesystem::path& marker) {
  if (!marker.is_absolute() || (marker.extension() != ".rpgproject" && marker.extension() != ".rmmzproject"))
    return false;
  std::error_code ec;
  return std::filesystem::is_regular_file(marker, ec);
}

inline std::filesystem::path lastProject(const glacier::Settings& settings) {
  const auto marker = path(settings.value("lastProject"));
  return validMarker(marker) ? marker : std::filesystem::path{};
}

inline bool remember(glacier::Settings& settings, const std::filesystem::path& marker) {
  if (marker.empty())
    return false;
  std::error_code ec;
  const auto absolute = std::filesystem::absolute(marker, ec);
  if (ec || !validMarker(absolute))
    return false;
  const auto bytes = absolute.generic_u8string();
  std::string text(bytes.begin(), bytes.end());
  if (path(text).empty() || settings.value("lastProject") == text)
    return false;
  settings.setValue("lastProject", std::move(text));
  return true;
}

// Import only startup preferences. Even an empty INI value overrides its legacy counterpart.
inline bool importLegacy(glacier::Settings& settings, const std::filesystem::path& file) {
  std::ifstream stream(file, std::ios::binary);
  if (!stream)
    return false;
  const auto json = nlohmann::json::parse(stream, nullptr, false);
  if (!json.is_object())
    return false;
  bool changed = false;
  const auto add = [&](const char* key, std::string value) {
    if (!settings.contains(key)) {
      settings.setValue(key, std::move(value));
      changed = true;
    }
  };
  for (const auto* key : {"lastProject", "projectBaseDirectory", "rpgMakerMVLocation", "rpgMakerMZLocation"}) {
    const auto it = json.find(key);
    if (it == json.end() || !it->is_string())
      continue;
    const auto& text = it->get_ref<const std::string&>();
    if (!path(text).empty())
      add(key, text);
  }
  for (const auto* key : {"rpgMakerMVVersion", "rpgMakerMZVersion"}) {
    const auto it = json.find(key);
    if (it != json.end() && it->is_number_integer() && *it >= -1 && *it <= 9999)
      add(key, it->dump());
  }
  if (const auto ran = json.find("ranFirstBootWizard"); ran != json.end() && ran->is_boolean())
    add("ranFirstBootWizard", ran->get<bool>() ? "1" : "0");
  if (const auto scale = json.find("uiScale"); scale != json.end() && scale->is_number() && *scale >= 0.5 && *scale <= 2.0)
    add("ui_scale", std::to_string(std::lround(scale->get<double>() * 100)));
  return changed;
}
} // namespace editor::startup
