#pragma once

#include "Database/JsonInteger.hpp"
#include "Database/MapData.hpp"
#include "Database/TilePainter.hpp"
#include <cstddef>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <utility>

namespace rpgm::mapData {
[[nodiscard]] inline bool validPlanes(const Json& map) {
  const auto width = map.find("width");
  const auto height = map.find("height");
  const auto data = map.find("data");
  if (width == map.end() || height == map.end() || data == map.end() || !data->is_array()) {
    return false;
  }

  if (!fitsInt(*width) || !fitsInt(*height) || !validDimensions(width->get<int>(), height->get<int>())) {
    return false;
  }

  const auto stride = static_cast<std::size_t>(width->get<int>()) * height->get<int>();
  if (data->size() != stride * (TilePainter::REGION_LAYER + 1)) {
    return false;
  }

  const auto& cells = data->get_ref<const Json::array_t&>();
  for (std::size_t index = 0; index < cells.size(); ++index) {
    const auto& cell = cells.at(index);
    if (!fitsInt(cell)) {
      return false;
    }

    // MZ preserves flags in the upper bits of signed shadow values.
    const int value = cell.get<int>();
    const bool shadow = index >= TilePainter::SHADOW_LAYER * stride && index < TilePainter::REGION_LAYER * stride;
    if (!shadow && !std::in_range<std::uint16_t>(value)) {
      return false;
    }
  }

  return true;
}
} // namespace rpgm::mapData
