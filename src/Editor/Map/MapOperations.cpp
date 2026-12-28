#include "Editor/Map/MapOperations.hpp"
#include "Database/CommandRows.hpp"
#include "Database/MapData.hpp"

#include <cmath>
#include <limits>

namespace editor {
namespace {
using Json = MapOperations::Json;
constexpr int LAYERS = 6;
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

bool validEvents(const Json& events, int width, int height) {
  if (!events.is_array()) {
    return false;
  }

  for (std::size_t i = 0; i < events.size(); ++i) {
    const auto& event = events[i];
    if (event.is_null()) {
      continue;
    }

    if (i == 0 || !field(event, "id", 1, std::numeric_limits<int>::max()) || event["id"].get<std::size_t>() != i || !field(event, "x", 0, width - 1) || !field(event, "y", 0, height - 1) ||
        !event.contains("pages") || !event["pages"].is_array()) {
      return false;
    }

    for (const auto& page : event["pages"]) {
      if (!page.is_object() || !page.contains("list") || !page["list"].is_array()) {
        return false;
      }

      int parent = -1;
      for (const auto& command : page.at("list")) {
        if (!field(command, "code", 0, std::numeric_limits<int>::max()) || !command.contains("parameters") || !command.at("parameters").is_array()) {
          return false;
        }

        const int code = command.at("code").get<int>();
        const int owner = CommandRows::parentCode(code);
        const auto indent = command.find("indent");
        const bool inherited = owner >= 0 && parent == owner && (indent == command.end() || indent->is_null());
        if (!inherited && !field(command, "indent", 0, std::numeric_limits<int>::max())) {
          return false;
        }

        if (owner < 0 || parent != owner) {
          parent = code;
        }
      }
    }
  }

  return true;
}

Json tiles(int width, int height) {
  return Json::array_t(width * height * LAYERS, 0);
}

// Keep layer offsets independent of row stride. Both MV and MZ store six flat planes.
Json transform(const Json& map, int width, int height, int dx, int dy) {
  const int oldWidth = map["width"].get<int>();
  const int oldHeight = map["height"].get<int>();
  dx = (dx % width + width) % width;
  dy = (dy % height + height) % height;
  const auto& source = map["data"].get_ref<const Json::array_t&>();
  Json result = Json::object();
  for (const auto& [key, value] : map.items()) {
    if (key == "data") {
      result[key] = tiles(width, height);
    } else {
      result[key] = value;
    }
  }

  result["width"] = width;
  result["height"] = height;
  auto& destination = result["data"].get_ref<Json::array_t&>();
  for (int z = 0; z < LAYERS; ++z) {
    for (int y = 0; y < oldHeight && y < height; ++y) {
      const int row = (z * height + (y + dy) % height) * width;
      const int oldRow = (z * oldHeight + y) * oldWidth;
      for (int x = 0; x < oldWidth && x < width; ++x) {
        destination[row + (x + dx) % width] = source[oldRow + x];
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

    const int x = event["x"].get<int>(), y = event["y"].get<int>();
    if (x >= width || y >= height) {
      // Other commands refer to these slots by ID.
      event = nullptr;
    } else {
      event["x"] = (x + dx) % width;
      event["y"] = (y + dy) % height;
    }
  }

  return result;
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
          {"data", tiles(width, height)},
          {"events", Json::array()}};
}

MapOperations::Json MapOperations::info(int id, int parentId, int order, std::string name) {
  if (id < 0 || parentId < 0 || order < 0) {
    return nullptr;
  }

  return {{"id", id}, {"expanded", false}, {"name", std::move(name)}, {"order", order}, {"parentId", parentId}, {"scrollX", 0}, {"scrollY", 0}};
}

bool MapOperations::valid(const Json& map) {
  if (!field(map, "width", 1, rpgm::mapData::MAX_CELLS) || !field(map, "height", 1, rpgm::mapData::MAX_CELLS) || !field(map, "tilesetId", 1, std::numeric_limits<int>::max()) ||
      !map.contains("data") || !map.at("data").is_array()) {
    return false;
  }

  const int width = map.at("width").get<int>();
  const int height = map.at("height").get<int>();
  if (!rpgm::mapData::validDimensions(width, height) || map.at("data").size() != static_cast<std::size_t>(width) * height * LAYERS || !validEvents(rpgm::mapData::events(map), width, height)) {
    return false;
  }

  const auto& cells = map["data"].get_ref<const Json::array_t&>();
  const std::size_t plane = width * height;
  for (std::size_t i = 0; i < cells.size(); ++i) {
    // MZ stores additional flags in the high bits of some shadow cells.
    const bool shadow = i >= 4 * plane && i < 5 * plane;
    if (shadow ? !integer(cells[i], INT32_MIN, INT32_MAX) : !integer(cells[i], 0, 65535)) {
      return false;
    }
  }

  for (const auto* key : {"note", "displayName", "battleback1Name", "battleback2Name", "parallaxName"}) {
    if (map.contains(key) && !map[key].is_string()) {
      return false;
    }
  }

  for (const auto* key : {"autoplayBgm", "autoplayBgs", "disableDashing", "parallaxLoopX", "parallaxLoopY", "parallaxShow", "specifyBattleback"}) {
    if (map.contains(key) && !map[key].is_boolean()) {
      return false;
    }
  }

  for (const auto* key : {"bgm", "bgs"}) {
    if (map.contains(key) && !map[key].is_object()) {
      return false;
    }
  }

  if (map.contains("encounterList") && !map["encounterList"].is_array()) {
    return false;
  }

  return true;
}

MapOperations::Json MapOperations::resize(const Json& map, int width, int height) {
  if (!dimensions(width, height) || !valid(map)) {
    return nullptr;
  }

  if (map["width"] == width && map["height"] == height) {
    return map;
  }

  return transform(map, width, height, 0, 0);
}

MapOperations::Json MapOperations::edit(const Json& original, const Json& properties) {
  if (!properties.is_object() || (!original.is_null() && !valid(original))) {
    return nullptr;
  }

  for (const auto* key : {"width", "height"}) {
    if (properties.contains(key) && !field(properties, key, 1, MAX_DIMENSION) && (original.is_null() || original.at(key) != properties.at(key))) {
      return nullptr;
    }
  }

  const int width = properties.contains("width") ? properties["width"].get<int>() : original.is_null() ? 17 : original["width"].get<int>();
  const int height = properties.contains("height") ? properties["height"].get<int>() : original.is_null() ? 13 : original["height"].get<int>();
  if (!rpgm::mapData::validDimensions(width, height)) {
    return nullptr;
  }

  Json result = original.is_null() ? create(width, height) : transform(original, width, height, 0, 0);
  // A properties dialog can outlive changes to the underlying map.
  for (const auto& [key, value] : properties.items()) {
    if (key != "data" && key != "events") {
      result[key] = value;
    }
  }

  if (!valid(result)) {
    return nullptr;
  }

  return result;
}

MapOperations::Json MapOperations::shift(const Json& map, int dx, int dy) {
  if (!valid(map)) {
    return nullptr;
  }

  return transform(map, map["width"].get<int>(), map["height"].get<int>(), dx, dy);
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
