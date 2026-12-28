#pragma once

#include "Database/JsonInteger.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <utility>

namespace rpgm {
using FlashColor = std::array<int, 4>;

// MV flashColor and MZ color share the same RGB and intensity prefix.
[[nodiscard]] inline std::optional<FlashColor> readFlashColor(const nlohmann::ordered_json& value) {
  FlashColor color{};
  if (!value.is_array() || value.size() < color.size()) {
    return std::nullopt;
  }

  for (std::size_t index = 0; index < color.size(); ++index) {
    const auto& channel = value.at(index);
    if (!fitsInt(channel) || !std::in_range<std::uint8_t>(channel.get<int>())) {
      return std::nullopt;
    }

    color.at(index) = channel.get<int>();
  }

  return color;
}

[[nodiscard]] inline bool setFlashColor(nlohmann::ordered_json& original, const nlohmann::ordered_json& channels) {
  const auto color = readFlashColor(channels);
  if (!color || channels.size() != color->size() || !readFlashColor(original)) {
    return false;
  }

  for (std::size_t index = 0; index < color->size(); ++index) {
    original.at(index) = color->at(index);
  }

  return true;
}
} // namespace rpgm
