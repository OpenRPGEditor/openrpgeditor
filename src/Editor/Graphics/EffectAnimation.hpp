#pragma once

#include "Database/DatabaseDocuments.hpp"
#include "Editor/Graphics/AnimationType.hpp"
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <numbers>
#include <string>

namespace editor {
struct EffectAnimation {
  std::filesystem::path file;
  std::string name;
  float scale = 1;
  float speed = 1;
  float x = 0;
  float y = 0;
  float z = 0;
  int offsetX = 0;
  int offsetY = 0;

  bool load(std::filesystem::path root, int id) {
    *this = {};
    std::error_code error;
    if (std::filesystem::is_regular_file(root, error)) {
      root = root.parent_path();
    }

    const auto data = rpgm::databaseValue(root / "data" / "Animations.json");
    if (!data.is_array() || id <= 0 || static_cast<size_t>(id) >= data.size()) {
      return false;
    }

    return load(root, data[id]);
  }

  bool load(const std::filesystem::path& root, const nlohmann::ordered_json& entry) {
    *this = {};
    if (animationType(entry) != AnimationType::Effekseer) {
      return false;
    }

    std::error_code error;
    if (!entry.contains("effectName") || !entry["effectName"].is_string()) {
      return false;
    }

    name = entry["effectName"].get<std::string>();
    if (name.empty() || name.contains('\0') || name.contains('\\')) {
      return false;
    }

    const std::filesystem::path relative(name + ".efkefc");
    if (relative.is_absolute()) {
      return false;
    }

    for (const auto& component : relative) {
      if (component == "..") {
        return false;
      }
    }

    file = root / "effects" / relative;
    if (!std::filesystem::is_regular_file(file, error)) {
      return false;
    }

    const auto number = [](const auto& object, const char* key, float fallback) {
      const auto field = object.find(key);
      if (field == object.end() || !field->is_number()) {
        return fallback;
      }

      const auto value = field->template get<double>();
      return value >= -10000 && value <= 10000 ? static_cast<float>(value) : fallback;
    };

    scale = number(entry, "scale", 100) / 100;
    speed = number(entry, "speed", 100) / 100;
    offsetX = static_cast<int>(number(entry, "offsetX", 0));
    offsetY = static_cast<int>(number(entry, "offsetY", 0));
    if (entry.contains("rotation")) {
      const auto& rotation = entry["rotation"];
      constexpr auto radians = std::numbers::pi_v<float> / 180;
      x = number(rotation, "x", 0) * radians;
      y = number(rotation, "y", 0) * radians;
      z = number(rotation, "z", 0) * radians;
    }

    return speed > 0 && scale > 0;
  }
};

} // namespace editor
