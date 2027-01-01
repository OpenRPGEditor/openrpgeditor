#pragma once

#include "Database/JsonInteger.hpp"
#include "Database/MapData.hpp"
#include "Database/MapEvents.hpp"
#include "Database/MapPlanes.hpp"
#include "Database/MapProperties.hpp"
#include "Database/TilePainter.hpp"
#include <cstddef>
#include <nlohmann/json.hpp>

namespace rpgm::mapData {
[[nodiscard]] inline bool validMapSize(const Json& map) {
  const auto width = map.find("width");
  const auto height = map.find("height");
  return width != map.end() && height != map.end() && fitsInt(*width) && fitsInt(*height) && validDimensions(width->get<int>(), height->get<int>());
}

[[nodiscard]] inline bool validMap(const Json& map) {
  return validProperties(map) && validPlanes(map) && validEvents(events(map), map.at("width").get<int>(), map.at("height").get<int>());
}

[[nodiscard]] inline Json emptyPlanes(int width, int height) {
  if (!validDimensions(width, height)) {
    return nullptr;
  }

  return Json::array_t(static_cast<std::size_t>(width) * height * (TilePainter::REGION_LAYER + 1), 0);
}

namespace detail {
// Keep layer offsets independent of row stride. Both MV and MZ store six flat planes.
[[nodiscard]] inline Json transform(const Json& map, int width, int height, int dx, int dy) {
  const int oldWidth = map.at("width").get<int>();
  const int oldHeight = map.at("height").get<int>();
  dx = ((dx % width) + width) % width;
  dy = ((dy % height) + height) % height;
  const auto& source = map.at("data").get_ref<const Json::array_t&>();
  Json result = Json::object();
  for (const auto& [key, value] : map.items()) {
    if (key == "data") {
      result.emplace(key, emptyPlanes(width, height));
    } else {
      result.emplace(key, Json(value));
    }
  }

  result.at("width") = width;
  result.at("height") = height;
  auto& destination = result.at("data").get_ref<Json::array_t&>();
  for (int layer = 0; layer <= TilePainter::REGION_LAYER; ++layer) {
    for (int tileY = 0; tileY < oldHeight && tileY < height; ++tileY) {
      const int row = ((layer * height) + ((tileY + dy) % height)) * width;
      const int oldRow = ((layer * oldHeight) + tileY) * oldWidth;
      for (int tileX = 0; tileX < oldWidth && tileX < width; ++tileX) {
        destination.at(row + ((tileX + dx) % width)) = source.at(oldRow + tileX);
      }
    }
  }

  if (!result.contains("events")) {
    return result;
  }

  for (auto& event : result.at("events")) {
    if (event.is_null()) {
      continue;
    }

    const int tileX = event.at("x").get<int>();
    const int tileY = event.at("y").get<int>();
    if (tileX >= width || tileY >= height) {
      // Other commands refer to these slots by ID.
      event = nullptr;
    } else {
      event.at("x") = (tileX + dx) % width;
      event.at("y") = (tileY + dy) % height;
    }
  }

  return result;
}
} // namespace detail

[[nodiscard]] inline Json resizeMap(const Json& map, int width, int height) {
  if (!validDimensions(width, height) || !validMap(map)) {
    return nullptr;
  }

  if (map.at("width") == width && map.at("height") == height) {
    return map;
  }

  return detail::transform(map, width, height, 0, 0);
}

[[nodiscard]] inline Json shiftMap(const Json& map, int dx, int dy) {
  if (!validMap(map)) {
    return nullptr;
  }

  return detail::transform(map, map.at("width").get<int>(), map.at("height").get<int>(), dx, dy);
}
} // namespace rpgm::mapData
