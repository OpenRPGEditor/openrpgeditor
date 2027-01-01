#pragma once

#include "Database/MergeEventSlots.hpp"
#include "Editor/Map/MapTreeDocument.hpp"
#include <algorithm>
#include <string>
#include <vector>

namespace editor {
class MergeEventController {
public:
  struct Entry {
    int row;
    int original;
    int destination;
    std::string name;
    bool reserved;
  };

  [[nodiscard]] const std::vector<Entry>& entries() const {
    return m_entries;
  }

  [[nodiscard]] bool overflow() const {
    return m_overflow;
  }

  [[nodiscard]] int destination() const {
    return m_destination;
  }

  [[nodiscard]] const Entry* selected() const {
    return find(m_destination);
  }

  void select(int destination) {
    m_destination = find(destination) != nullptr ? destination : 0;
  }

  int refresh(MapTreeDocument& document, const auto& parts, int row, int original = 0) {
    rpgm::MergeEventSlots slots(document.eventLimit());
    m_entries.clear();
    m_destination = 0;
    m_overflow = true;

    for (const auto& part : parts) {
      const auto& position = part.position;
      const auto* map = document.map(position.mapId);
      if (map == nullptr || !slots.reserve(position.eventSlots, *map)) {
        return slots.manualLimit();
      }
    }

    int index{};
    for (const auto& part : parts) {
      const auto& position = part.position;
      const auto append = [&](const rpgm::MergeEventSlots::Assignment& slot) {
        m_entries.push_back({.row = index, .original = slot.original, .destination = slot.destination, .name = std::string(slot.name()), .reserved = position.eventSlots.contains(slot.original)});

        if (index == row && m_destination == 0 && (original == 0 || slot.original == original)) {
          m_destination = slot.destination;
        }
      };

      const auto* map = document.map(position.mapId);
      if (map == nullptr || !slots.assignMap(position.eventSlots, *map, append)) {
        m_entries.clear();
        m_destination = 0;
        return slots.manualLimit();
      }

      ++index;
    }

    m_overflow = false;
    if (m_destination == 0 && !m_entries.empty()) {
      m_destination = m_entries.front().destination;
    }

    return slots.manualLimit();
  }

  // Only an explicit reservation blocks displacement. Keep the source event selected after renumbering.
  [[nodiscard]] const Entry* assign(MapTreeDocument& document, auto& parts, int destination) {
    const auto* entry = selected();
    if (entry == nullptr) {
      return nullptr;
    }

    auto& overrides = parts.at(entry->row).position.eventSlots;
    if (destination == 0) {
      overrides.erase(entry->original);
    } else {
      const auto* owner = find(destination);
      if (owner != nullptr && owner != entry && owner->reserved) {
        return owner;
      }

      overrides.insert_or_assign(entry->original, destination);
    }

    refresh(document, parts, entry->row, entry->original);
    return nullptr;
  }

private:
  [[nodiscard]] const Entry* find(int destination) const {
    const auto entry = std::ranges::find(m_entries, destination, &Entry::destination);
    return entry == m_entries.end() ? nullptr : &*entry;
  }

  std::vector<Entry> m_entries;
  int m_destination{};
  bool m_overflow{};
};
} // namespace editor
