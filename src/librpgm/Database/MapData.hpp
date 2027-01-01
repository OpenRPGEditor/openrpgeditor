#ifndef RPGM_DATABASE_MAP_DATA_HPP
#define RPGM_DATABASE_MAP_DATA_HPP

#include <cstddef>
#include <format>
#include <limits>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string_view>
#include <utility>
#include <vector>

namespace rpgm::mapData {
using Json = nlohmann::ordered_json;

// Keep the standard map's cell budget while allowing imported maps with a longer axis.
inline constexpr int STANDARD_SIDE = 256;
inline constexpr int MAX_CELLS = STANDARD_SIDE * STANDARD_SIDE;

[[nodiscard]] constexpr bool validDimensions(int width, int height) {
  return width > 0 && height > 0 && width <= MAX_CELLS / height;
}

// Event IDs are array positions. Preserve holes unless the requested slot is occupied.
template <typename Record>
[[nodiscard]] bool insertEvent(std::vector<Record>& records, int id, Record event, auto occupied, auto reindex) {
  if (id <= 0 || id == std::numeric_limits<int>::max() || std::cmp_greater_equal(records.size(), std::numeric_limits<int>::max())) {
    return false;
  }

  const auto slot = static_cast<std::size_t>(id);
  if (slot >= records.size()) {
    records.resize(slot + 1);
  }

  if (!occupied(records.at(slot))) {
    records.at(slot) = std::move(event);
    return true;
  }

  records.insert(records.begin() + id, std::move(event));
  for (auto index = slot + 1; index < records.size(); ++index) {
    auto& row = records.at(index);
    if (occupied(row)) {
      reindex(row, static_cast<int>(index));
    }
  }

  return true;
}

[[nodiscard]] inline bool automaticEventName(std::string_view name, int id) {
  const auto generated = std::format("EV{:03}", id);
  return name == generated || name == generated + " ";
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
