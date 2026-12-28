#pragma once

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <utility>

namespace rpgm {
// Unsigned JSON values can wrap during mixed signed comparisons.
[[nodiscard]] inline bool fitsInt(const nlohmann::ordered_json& value) {
  using Json = nlohmann::ordered_json;
  if (value.is_number_unsigned()) {
    return std::in_range<int>(value.get<Json::number_unsigned_t>());
  }

  return value.is_number_integer() && std::in_range<int>(value.get<Json::number_integer_t>());
}
} // namespace rpgm
