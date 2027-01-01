#pragma once

#include "Database/MapMergeBounds.hpp"
#include <optional>

namespace editor {
class MergePlacementController {
public:
  [[nodiscard]] const rpgm::MapMergeBounds& bounds() const {
    return m_bounds;
  }

  [[nodiscard]] bool overlaps() const {
    return m_overlaps;
  }

  void added(auto& parts) {
    auto& part = parts.back();
    update(parts, part, std::nullopt, part.bounds());
  }

  void remove(auto& parts, int row) {
    auto& part = parts.at(row);
    update(parts, part, part.bounds(), std::nullopt);
    parts.erase(parts.begin() + row);
  }

  [[nodiscard]] bool move(auto& parts, int row, int column, int rowOffset) {
    auto& part = parts.at(row);
    auto& position = part.position;
    if (position.x == column && position.y == rowOffset) {
      return false;
    }

    const auto previous = part.bounds();
    position.x = column;
    position.y = rowOffset;
    update(parts, part, previous, part.bounds());
    return true;
  }

private:
  // Only pairs involving the edited map can change. Count contacts so moving
  // one map away does not clear an overlap between two other maps.
  void update(auto& parts, auto& changed, std::optional<rpgm::MapMergeBounds> previous, std::optional<rpgm::MapMergeBounds> current) {
    m_bounds = current.value_or(rpgm::MapMergeBounds{});
    m_overlaps = false;
    changed.overlapCount = 0;
    for (auto& part : parts) {
      if (&part == &changed) {
        continue;
      }

      const auto area = part.bounds();
      m_bounds.include(area);
      if (previous && area.overlaps(*previous)) {
        --part.overlapCount;
      }

      if (current && area.overlaps(*current)) {
        ++part.overlapCount;
        ++changed.overlapCount;
      }

      m_overlaps |= part.overlapCount != 0;
    }
  }

  rpgm::MapMergeBounds m_bounds;
  bool m_overlaps{};
};
} // namespace editor
