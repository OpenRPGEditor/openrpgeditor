#pragma once

#include "Database/JsonInteger.hpp"
#include "Database/MapData.hpp"
#include "Database/TilePainter.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nlohmann/json.hpp>
#include <span>
#include <utility>

namespace rpgm::mapData {
enum class PlaneError : std::uint8_t {
  None,
  Structure,
  Dimensions,
  Cell,
};

// The consumer can stage cells during validation. Publish them only after all
// six planes pass, since the final cell may still be malformed.
[[nodiscard]] inline PlaneError readPlanes(const Json& map, auto consume) {
  const auto width = map.find("width");
  const auto height = map.find("height");
  const auto data = map.find("data");
  if (width == map.end() || height == map.end() || data == map.end() || !data->is_array()) {
    return PlaneError::Structure;
  }

  if (!fitsInt(*width) || !fitsInt(*height) || !validDimensions(width->get<int>(), height->get<int>())) {
    return PlaneError::Dimensions;
  }

  const auto stride = static_cast<std::size_t>(width->get<int>()) * height->get<int>();
  if (data->size() != stride * (TilePainter::REGION_LAYER + 1)) {
    return PlaneError::Dimensions;
  }

  const auto& cells = data->get_ref<const Json::array_t&>();
  for (std::size_t index = 0; index < cells.size(); ++index) {
    const auto& cell = cells.at(index);
    if (!fitsInt(cell)) {
      return PlaneError::Cell;
    }

    // MZ preserves flags in the upper bits of signed shadow values.
    const int value = cell.get<int>();
    const bool shadow = index >= TilePainter::SHADOW_LAYER * stride && index < TilePainter::REGION_LAYER * stride;
    if (!shadow && !std::in_range<std::uint16_t>(value)) {
      return PlaneError::Cell;
    }

    consume(value);
  }

  return PlaneError::None;
}

[[nodiscard]] inline bool validPlanes(const Json& map) {
  return readPlanes(map, [](int) {}) == PlaneError::None;
}

struct PlaneView {
  int width;
  int height;
  std::span<const std::uint16_t> cells;
};

using PlaneViews = std::array<PlaneView, TilePainter::REGION_LAYER + 1>;

[[nodiscard]] inline bool writePlanes(Json& map, const PlaneViews& planes) {
  if (!validPlanes(map)) {
    return false;
  }

  const auto width = map.at("width").get<int>();
  const auto height = map.at("height").get<int>();
  const auto stride = static_cast<std::size_t>(width) * height;
  for (const auto& plane : planes) {
    if (plane.width != width || plane.height != height || plane.cells.size() != stride) {
      return false;
    }
  }

  auto& data = map.at("data").get_ref<Json::array_t&>();
  for (std::size_t layer = 0; layer < planes.size(); ++layer) {
    auto offset = layer * stride;
    for (const auto value : planes.at(layer).cells) {
      auto& cell = data.at(offset++);
      const auto original = cell.get<std::int32_t>();
      if (static_cast<std::uint16_t>(original) == value) {
        continue;
      }

      if (layer == TilePainter::SHADOW_LAYER) {
        constexpr auto mask = static_cast<std::uint32_t>(std::numeric_limits<std::uint16_t>::max());
        const auto flags = static_cast<std::uint32_t>(original) & ~mask;
        cell = static_cast<std::int32_t>(flags | value);
      } else {
        cell = value;
      }
    }
  }

  return true;
}
} // namespace rpgm::mapData
