#pragma once

#include <cmath>
#include <limits>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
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

// MV and MZ read 2 and 2.0 as the same ID. Never truncate a fractional ID.
[[nodiscard]] inline std::optional<int> wholeNumber(const nlohmann::ordered_json& value) {
  if (fitsInt(value)) {
    return value.get<int>();
  }

  if (value.is_number_float()) {
    const auto number = value.get<double>();
    if (number >= std::numeric_limits<int>::min() && number <= std::numeric_limits<int>::max() && number == std::trunc(number)) {
      return static_cast<int>(number);
    }
  }

  return std::nullopt;
}
} // namespace rpgm
