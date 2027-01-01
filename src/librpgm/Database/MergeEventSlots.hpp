#pragma once

#include "Database/MapData.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <string_view>

namespace rpgm {
class MergeEventSlots {
public:
  // Limit sparse array allocation from typed IDs. Automatic numbering can grow past this.
  static constexpr int MAX_MANUAL_SLOT = 1'000'000;

  using Overrides = std::map<int, int>;

  struct Assignment {
    int original;
    int destination;
    std::reference_wrapper<const mapData::Json> event;

    [[nodiscard]] std::string_view name() const {
      const auto label = event.get().find("name");
      if (label == event.get().end() || !label->is_string()) {
        return {};
      }

      return label->get_ref<const std::string&>();
    }
  };

  // An unconfigured project only limits sparse, manually requested IDs.
  explicit MergeEventSlots(int limit = 0)
  : m_limit(limit > 0 ? limit : std::numeric_limits<int>::max())
  , m_manualLimit(limit > 0 ? limit : MAX_MANUAL_SLOT) {}

  [[nodiscard]] int manualLimit() const {
    return m_manualLimit;
  }

  // Reserve every map before assigning automatic slots in placement order.
  [[nodiscard]] bool reserve(const Overrides& overrides, const mapData::Json& map) {
    const auto& events = rpgm::mapData::events(map);
    std::set<int> pending;
    for (const auto& [original, destination] : overrides) {
      if (original <= 0 || !events.is_array() || static_cast<std::size_t>(original) >= events.size()) {
        return false;
      }

      const auto& event = events.at(static_cast<std::size_t>(original));
      if (!event.contains("id") || event.at("id") != original || destination <= 0 || destination > m_manualLimit || m_reserved.contains(destination) || !pending.insert(destination).second) {
        return false;
      }
    }

    m_reserved.merge(pending);
    return true;
  }

  [[nodiscard]] int assign(const Overrides& overrides, int originalId) {
    const auto requested = overrides.find(originalId);
    if (requested != overrides.end()) {
      return requested->second;
    }

    while (m_next <= m_limit && m_reserved.contains(static_cast<int>(m_next))) {
      ++m_next;
    }

    if (m_next > m_limit) {
      return 0;
    }

    return static_cast<int>(m_next++);
  }

  // Visit validated maps in placement order after reserving all overrides.
  // Event slots are source IDs, including gaps left by deleted events.
  [[nodiscard]] bool assignMap(const Overrides& overrides, const mapData::Json& map, auto visit) {
    const auto& events = mapData::events(map);
    for (std::size_t slot = 1; slot < events.size(); ++slot) {
      const auto& event = events.at(slot);
      if (event.is_null()) {
        continue;
      }

      const int original = static_cast<int>(slot);
      const int destination = assign(overrides, original);
      if (destination == 0) {
        return false;
      }

      visit(Assignment{.original = original, .destination = destination, .event = event});
    }

    return true;
  }

  // Automatic assignment fills every slot below m_next. Only explicit
  // reservations can occupy higher slots once all maps have been assigned.
  [[nodiscard]] int missingTarget(int id) const {
    if (id <= 0 || (id >= m_next && !m_reserved.contains(id))) {
      return id;
    }

    const int last = static_cast<int>(m_next - 1);
    const int highest = m_reserved.empty() ? last : std::max(last, *m_reserved.rbegin());
    return highest < std::numeric_limits<int>::max() ? highest + 1 : id;
  }

private:
  int m_limit;
  int m_manualLimit;
  std::set<int> m_reserved;
  std::int64_t m_next{1};
};
} // namespace rpgm
