#ifndef RPGM_DATABASE_MAP_DATA_HPP
#define RPGM_DATABASE_MAP_DATA_HPP

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <utility>

namespace rpgm::mapData {
using Json = nlohmann::ordered_json;

// Keep the standard map's cell budget while allowing imported maps with a longer axis.
inline constexpr int STANDARD_SIDE = 256;
inline constexpr int MAX_CELLS = STANDARD_SIDE * STANDARD_SIDE;

[[nodiscard]] constexpr bool validDimensions(int width, int height) {
  return width > 0 && height > 0 && width <= MAX_CELLS / height;
}

// Older serializers omitted the events member when its array contained no slots.
// Explicit null and other invalid values must still reach validation.
[[nodiscard]] inline const Json& events(const Json& map) {
  static const Json empty = Json::array();
  const auto items = map.find("events");
  return items == map.end() ? empty : *items;
}

inline void setEvents(Json& target, Json items) {
  if (const auto existing = target.find("events"); existing != target.end()) {
    *existing = std::move(items);
  } else {
    target.emplace("events", std::move(items));
  }
}

inline void copyEvents(Json& target, const Json& source) {
  if (const auto items = source.find("events"); items != source.end()) {
    setEvents(target, *items);
  } else {
    target.erase("events");
  }
}
} // namespace rpgm::mapData

#endif
