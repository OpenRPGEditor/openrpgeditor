#pragma once

#include "Editor/App/UserData.hpp"
#include "glacier/core/Settings.hpp"
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string>
#include <system_error>

namespace editor::startup {
inline std::filesystem::path path(std::string_view text) {
  if (text.empty() || text.find_first_of("\r\n\0", 0, 3) != std::string_view::npos) {
    return {};
  }

  return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

inline std::filesystem::path legacyConfig() {
  const auto directory = userDataDirectory();
  return directory.empty() ? directory : directory / "config.json";
}

inline bool validMarker(const std::filesystem::path& marker) {
  if (!marker.is_absolute() || (marker.extension() != ".rpgproject" && marker.extension() != ".rmmzproject")) {
    return false;
  }

  std::error_code ec;
  return std::filesystem::is_regular_file(marker, ec);
}

inline std::filesystem::path lastProject(const glacier::Settings& settings) {
  const auto marker = path(settings.value("lastProject"));
  return validMarker(marker) ? marker : std::filesystem::path{};
}

// Store a per-project exception outside a stock game. Settings paths use
// slashes as separators, so encode the canonical folder as one key.
inline std::string projectKey(const std::filesystem::path& root) {
  std::error_code error;
  const auto resolved = std::filesystem::canonical(root, error);
  const auto bytes = (error ? root.lexically_normal() : resolved).generic_u8string();
  std::string key = "path-";
  for (const auto byte : bytes) {
    key += std::format("{:02x}", static_cast<unsigned char>(byte));
  }

  return key;
}

inline std::string extensionOptOutKey(const std::filesystem::path& root) {
  return "projectExtensionOptOut/" + projectKey(root);
}

inline bool autoEnableExtensions(const glacier::Settings& settings, const std::filesystem::path& root) {
  return settings.value("projectExtensions") == "1" && !settings.getValue<bool>(extensionOptOutKey(root));
}

inline void rememberExtensions(glacier::Settings& settings, const std::filesystem::path& root, bool enabled) {
  const auto key = extensionOptOutKey(root);
  if (enabled) {
    settings.remove(key);
    return;
  }

  // An explicit choice for this project survives changes to the first-boot default.
  if (!settings.setValue(key, true)) {
    // Glacier rejects nested writes through a scalar or array. Repair only our invalid group.
    settings.remove("projectExtensionOptOut");
    settings.setValue(key, true);
  }
}

inline bool remember(glacier::Settings& settings, const std::filesystem::path& marker) {
  if (marker.empty()) {
    return false;
  }

  std::error_code ec;
  const auto absolute = std::filesystem::absolute(marker, ec);
  if (ec || !validMarker(absolute)) {
    return false;
  }

  const auto bytes = absolute.generic_u8string();
  std::string text(bytes.begin(), bytes.end());
  if (path(text).empty() || settings.value("lastProject") == text) {
    return false;
  }

  settings.setValue("lastProject", std::move(text));
  return true;
}

// Import only startup preferences. Even an empty INI value overrides its legacy counterpart.
inline bool importLegacy(glacier::Settings& settings, const std::filesystem::path& file) {
  std::ifstream stream(file, std::ios::binary);
  if (!stream) {
    return false;
  }

  const auto json = nlohmann::json::parse(stream, nullptr, false);
  if (!json.is_object()) {
    return false;
  }

  bool changed = false;
  const auto add = [&](const char* key, std::string value) {
    if (!settings.contains(key)) {
      settings.setValue(key, std::move(value));
      changed = true;
    }
  };

  for (const auto* key : {"lastProject", "projectBaseDirectory", "rpgMakerMVLocation", "rpgMakerMZLocation"}) {
    const auto it = json.find(key);
    if (it == json.end() || !it->is_string()) {
      continue;
    }

    const auto& text = it->get_ref<const std::string&>();
    if (!path(text).empty()) {
      add(key, text);
    }
  }

  for (const auto* key : {"rpgMakerMVVersion", "rpgMakerMZVersion"}) {
    const auto it = json.find(key);
    if (it != json.end() && it->is_number_integer() && *it >= -1 && *it <= 9999) {
      add(key, it->dump());
    }
  }

  if (const auto ran = json.find("ranFirstBootWizard"); ran != json.end() && ran->is_boolean()) {
    add("ranFirstBootWizard", ran->get<bool>() ? "1" : "0");
  }

  if (const auto scale = json.find("uiScale"); scale != json.end() && scale->is_number() && *scale >= 0.5 && *scale <= 2.0) {
    add("ui_scale", std::to_string(std::lround(scale->get<double>() * 100)));
  }

  return changed;
}
} // namespace editor::startup
