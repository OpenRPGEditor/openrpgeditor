#pragma once

#include "Database/MapData.hpp"
#include "Database/MapPlacement.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <utility>

namespace rpgm {
// Tile edges are half-open. A map may start at INT_MAX before normalization.
struct MapMergeBounds {
  using Edge = std::int64_t;

  Edge left{};
  Edge top{};
  Edge width{};
  Edge height{};

  struct Range {
    int minimum{};
    int maximum{};

    [[nodiscard]] bool contains(Edge value) const {
      return minimum <= value && value <= maximum;
    }
  };

  [[nodiscard]] static MapMergeBounds from(const MapPlacement& position, int columns, int rows) {
    return {.left = position.x, .top = position.y, .width = columns, .height = rows};
  }

  [[nodiscard]] Edge right() const {
    return left + width;
  }

  [[nodiscard]] Edge bottom() const {
    return top + height;
  }

  [[nodiscard]] bool overlaps(const MapMergeBounds& other) const {
    return left < other.right() && other.left < right() && top < other.bottom() && other.top < bottom();
  }

  void include(const MapMergeBounds& other) {
    if (width == 0) {
      *this = other;
      return;
    }

    const auto endX = std::max(right(), other.right());
    const auto endY = std::max(bottom(), other.bottom());
    left = std::min(left, other.left);
    top = std::min(top, other.top);
    width = endX - left;
    height = endY - top;
  }

  [[nodiscard]] bool fits() const {
    return std::in_range<int>(width) && std::in_range<int>(height) && mapData::validDimensions(static_cast<int>(width), static_cast<int>(height));
  }

  [[nodiscard]] MapPlacement adjacent(int id, int columns, int rows, Range horizontal, Range vertical) const {
    if (width == 0) {
      return {.mapId = id};
    }

    struct Offset {
      Edge x;
      Edge y;
    };

    // Prefer the usual right or lower edge. If no side fits the output
    // dimensions, leave the maps separate so the user can reposition them.
    const std::array sides{Offset{.x = right(), .y = top}, Offset{.x = left, .y = bottom()}, Offset{.x = left - columns, .y = top}, Offset{.x = left, .y = top - rows}};
    std::optional<MapPlacement> fallback;
    std::optional<MapPlacement> extended;
    for (const auto& side : sides) {
      if (!horizontal.contains(side.x) || !vertical.contains(side.y)) {
        continue;
      }

      const MapPlacement position{.mapId = id, .x = static_cast<int>(side.x), .y = static_cast<int>(side.y)};
      auto combined = *this;
      combined.include(from(position, columns, rows));
      if (!fallback) {
        fallback = position;
      }

      if (!combined.fits()) {
        continue;
      }

      // Prefer standard dimensions when several orientations are possible.
      if (combined.width <= mapData::STANDARD_SIDE && combined.height <= mapData::STANDARD_SIDE) {
        return position;
      }

      if (!extended) {
        extended = position;
      }
    }

    if (extended) {
      return *extended;
    }

    return fallback.value_or(MapPlacement{.mapId = id, .x = horizontal.maximum, .y = static_cast<int>(top)});
  }
};
} // namespace rpgm
