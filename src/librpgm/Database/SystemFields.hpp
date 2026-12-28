#pragma once

#include "Database/DatabaseField.hpp"
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace rpgm {
// A blank System record omits empty strings. Missing term slots are unavailable.
[[nodiscard]] inline std::optional<std::string> systemText(const nlohmann::ordered_json& system, std::string_view path) {
  if (!system.is_object()) {
    return std::nullopt;
  }

  const bool general = path == "/gameTitle" || path == "/currencyUnit";
  if (!general && !path.starts_with("/terms/basic/") && !path.starts_with("/terms/params/") && !path.starts_with("/terms/commands/")) {
    return std::nullopt;
  }

  const auto* value = databaseField(system, path);
  if (value == nullptr && general) {
    return std::string{};
  }

  if (value == nullptr || !value->is_string()) {
    return std::nullopt;
  }

  return value->get<std::string>();
}

[[nodiscard]] inline std::optional<bool> systemFlag(const nlohmann::ordered_json& system, std::string_view path) {
  const auto* value = databaseField(system, path);
  if (value == nullptr || !value->is_boolean()) {
    return std::nullopt;
  }

  return value->get<bool>();
}
} // namespace rpgm
