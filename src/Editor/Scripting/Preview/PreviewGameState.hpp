#ifndef ORE_PREVIEW_GAME_STATE_HPP
#define ORE_PREVIEW_GAME_STATE_HPP

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <vector>

namespace editor {
// The play-test panel owns these values. Detaching drops the last owner.
struct PreviewGameState {
  struct Event {
    std::uint32_t id;
    double x;
    double y;
  };

  // Keep the debugger snapshot bounded independently of the QuickJS heap.
  static constexpr std::size_t MAX_EVENTS = 4096;
  static constexpr std::uint32_t MAX_EVENT_ID = 100000;

  void captureEvents(const nlohmann::json& snapshot) {
    events.clear();
    const auto map = snapshot.find("mapId");
    const auto rows = snapshot.find("events");
    if (map == snapshot.end() || !map->is_number_integer() || *map < 1 || rows == snapshot.end() || !rows->is_array() || rows->size() > MAX_EVENTS) {
      return;
    }

    eventMap = *map;
    for (const auto& row : *rows) {
      const auto id = row.find("id");
      const auto horizontal = row.find("x");
      const auto vertical = row.find("y");
      if (id == row.end() || !id->is_number_integer() || *id < 1 || *id > MAX_EVENT_ID || horizontal == row.end() || !horizontal->is_number() || vertical == row.end() || !vertical->is_number()) {
        continue;
      }

      const Event event{.id = id->get<std::uint32_t>(), .x = horizontal->get<double>(), .y = vertical->get<double>()};
      if (std::isfinite(event.x) && std::isfinite(event.y)) {
        events.push_back(event);
      }
    }
  }

  nlohmann::json eventMap;
  std::vector<Event> events;
  nlohmann::json summary;
  std::array<nlohmann::json, 2> values;
};
} // namespace editor

#endif
