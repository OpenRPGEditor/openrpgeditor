#pragma once

#include "Database/JsonInteger.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>

namespace rpgm {
using WindowTone = std::array<int, 3>;

[[nodiscard]] inline bool validToneChannel(int channel) {
  constexpr int limit = 255;
  return channel >= -limit && channel <= limit;
}

// MV and MZ store a fourth channel in System.json but only use RGB for the window.
[[nodiscard]] inline const nlohmann::ordered_json& neutralWindowTone() {
  static const auto channels = nlohmann::ordered_json::array({0, 0, 0, 0});
  return channels;
}

// System.json can carry extra channels after RGB.
[[nodiscard]] inline std::optional<WindowTone> readWindowTone(const nlohmann::ordered_json& channels) {
  WindowTone tone{};
  if (!channels.is_array() || channels.size() < tone.size()) {
    return std::nullopt;
  }

  for (std::size_t index = 0; index < tone.size(); ++index) {
    const auto& channel = channels.at(index);
    if (!fitsInt(channel) || !validToneChannel(channel.get<int>())) {
      return std::nullopt;
    }

    tone.at(index) = channel.get<int>();
  }

  return tone;
}

[[nodiscard]] inline std::optional<nlohmann::ordered_json> withWindowTone(const nlohmann::ordered_json& channels, const WindowTone& tone) {
  if (!channels.is_array() || channels.size() < tone.size() || !std::ranges::all_of(tone, validToneChannel)) {
    return std::nullopt;
  }

  auto next = channels;
  for (std::size_t index = 0; index < tone.size(); ++index) {
    next.at(index) = tone.at(index);
  }

  return next;
}
} // namespace rpgm
