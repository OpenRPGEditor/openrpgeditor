#ifndef ORE_MAP_MERGE_EVENT_SLOTS_HPP
#define ORE_MAP_MERGE_EVENT_SLOTS_HPP

#include "Database/MapData.hpp"
#include "Editor/Map/MapPlacement.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <set>

namespace editor {
class MergeEventSlots {
public:
  // Limit sparse array allocation from typed IDs. Automatic numbering can grow past this.
  static constexpr int MAX_MANUAL_SLOT = 1'000'000;

  // Reserve every map before assigning automatic slots in placement order.
  [[nodiscard]] bool reserve(const MapPlacement& position, const nlohmann::ordered_json& map) {
    const auto& events = rpgm::mapData::events(map);
    std::set<int> pending;
    for (const auto& [original, destination] : position.eventSlots) {
      if (original <= 0 || !events.is_array() || static_cast<std::size_t>(original) >= events.size()) {
        return false;
      }

      const auto& event = events.at(static_cast<std::size_t>(original));
      if (!event.contains("id") || event.at("id") != original || destination <= 0 || destination > MAX_MANUAL_SLOT || m_reserved.contains(destination) || !pending.insert(destination).second) {
        return false;
      }
    }

    m_reserved.merge(pending);
    return true;
  }

  [[nodiscard]] int assign(const MapPlacement& position, int originalId) {
    const auto requested = position.eventSlots.find(originalId);
    if (requested != position.eventSlots.end()) {
      return requested->second;
    }

    while (m_next <= std::numeric_limits<int>::max() && m_reserved.contains(static_cast<int>(m_next))) {
      ++m_next;
    }

    if (m_next > std::numeric_limits<int>::max()) {
      return 0;
    }

    return static_cast<int>(m_next++);
  }

private:
  std::set<int> m_reserved;
  std::int64_t m_next{1};
};
} // namespace editor

#endif
