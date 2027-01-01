#include "Editor/Map/MapOperations.hpp"
#include "Database/MapData.hpp"
#include "Database/MapProperties.hpp"
#include "Database/MapTransform.hpp"

#include <cmath>
#include <limits>

namespace editor {
namespace {
using Json = MapOperations::Json;
constexpr int MAX_DIMENSION = rpgm::mapData::STANDARD_SIDE;

bool dimensions(int width, int height) {
  return width > 0 && width <= MAX_DIMENSION && height > 0 && height <= MAX_DIMENSION;
}

bool integer(const Json& value, int minimum, int maximum) {
  if (value.is_number_unsigned()) {
    const auto number = value.get<std::uint64_t>();
    return number <= static_cast<std::uint64_t>(maximum) && static_cast<int>(number) >= minimum;
  }

  return value.is_number_integer() && value.get<std::int64_t>() >= minimum && value.get<std::int64_t>() <= maximum;
}

bool field(const Json& object, const char* key, int minimum, int maximum) {
  const auto it = object.find(key);
  return it != object.end() && integer(*it, minimum, maximum);
}

bool validInfo(const Json& info) {
  if (!field(info, "id", 0, std::numeric_limits<int>::max()) || !info.contains("name") || !info.at("name").is_string()) {
    return false;
  }

  for (const auto* key : {"parentId", "order"}) {
    if (info.contains(key) && !field(info, key, 0, std::numeric_limits<int>::max())) {
      return false;
    }
  }

  for (const auto* key : {"scrollX", "scrollY"}) {
    if (info.contains(key) && (!info[key].is_number() || !std::isfinite(info[key].get<double>()))) {
      return false;
    }
  }

  return !info.contains("expanded") || info["expanded"].is_boolean();
}

} // namespace

MapOperations::Json MapOperations::create(int width, int height, int tilesetId) {
  if (!dimensions(width, height) || tilesetId <= 0) {
    return nullptr;
  }

  const Json audio{{"name", ""}, {"volume", 90}, {"pitch", 100}, {"pan", 0}};
  return {{"autoplayBgm", false},
          {"autoplayBgs", false},
          {"battleback1Name", ""},
          {"battleback2Name", ""},
          {"bgm", audio},
          {"bgs", audio},
          {"disableDashing", false},
          {"displayName", ""},
          {"encounterList", Json::array()},
          {"encounterStep", 30},
          {"height", height},
          {"note", ""},
          {"parallaxLoopX", false},
          {"parallaxLoopY", false},
          {"parallaxName", ""},
          {"parallaxShow", true},
          {"parallaxSx", 0},
          {"parallaxSy", 0},
          {"scrollType", 0},
          {"specifyBattleback", false},
          {"tilesetId", tilesetId},
          {"width", width},
          {"data", rpgm::mapData::emptyPlanes(width, height)},
          {"events", Json::array()}};
}

MapOperations::Json MapOperations::info(int id, int parentId, int order, std::string name) {
  if (id < 0 || parentId < 0 || order < 0) {
    return nullptr;
  }

  return {{"id", id}, {"expanded", false}, {"name", std::move(name)}, {"order", order}, {"parentId", parentId}, {"scrollX", 0}, {"scrollY", 0}};
}

bool MapOperations::valid(const Json& map) {
  return rpgm::mapData::validMap(map);
}

MapOperations::Json MapOperations::resize(const Json& map, int width, int height) {
  if (!dimensions(width, height)) {
    return nullptr;
  }

  return rpgm::mapData::resizeMap(map, width, height);
}

MapOperations::Json MapOperations::edit(const Json& original, const Json& properties) {
  if (!properties.is_object() || (!original.is_null() && !rpgm::mapData::validMapSize(original))) {
    return nullptr;
  }

  for (const auto* key : {"width", "height"}) {
    if (properties.contains(key) && !field(properties, key, 1, MAX_DIMENSION) && (original.is_null() || original.at(key) != properties.at(key))) {
      return nullptr;
    }
  }

  const auto dimension = [&](const char* key, int fallback) {
    if (const auto value = properties.find(key); value != properties.end()) {
      return value->get<int>();
    }

    return original.is_null() ? fallback : original.at(key).get<int>();
  };

  const int width = dimension("width", 17);
  const int height = dimension("height", 13);
  if (!rpgm::mapData::validDimensions(width, height)) {
    return nullptr;
  }

  const bool sameSize = !original.is_null() && original.at("width") == width && original.at("height") == height;
  Json result = original.is_null() ? create(width, height) : rpgm::mapData::resizeMap(original, width, height);
  if (result.is_null()) {
    return nullptr;
  }

  // A properties dialog can outlive changes to the underlying map.
  for (const auto& [key, value] : properties.items()) {
    if (key != "data" && key != "events") {
      if (const auto existing = result.find(key); existing != result.end()) {
        *existing = value;
      } else {
        result.emplace(key, Json(value));
      }
    }
  }

  // Unchanged planes and events were already checked on the live map.
  if (sameSize ? !rpgm::mapData::validProperties(result) : !valid(result)) {
    return nullptr;
  }

  return result;
}

MapOperations::Json MapOperations::shift(const Json& map, int dx, int dy) {
  return rpgm::mapData::shiftMap(map, dx, dy);
}

MapOperations::Json MapOperations::clipboard(const Json& map, const Json& info) {
  if (!valid(map) || !validInfo(info)) {
    return nullptr;
  }

  return Json::array({map, info});
}

std::optional<MapOperations::Record> MapOperations::pasted(const Json& payload) {
  if (!payload.is_array() || payload.size() != 2 || !valid(payload[0]) || !validInfo(payload[1])) {
    return std::nullopt;
  }

  return Record{payload[0], payload[1]};
}
} // namespace editor
