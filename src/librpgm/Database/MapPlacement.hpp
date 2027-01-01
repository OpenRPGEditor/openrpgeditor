#pragma once

#include <map>

namespace rpgm {
struct MapPlacement {
  int mapId{};
  int x{};
  int y{};
  std::map<int, int> eventSlots;

  bool operator==(const MapPlacement&) const = default;
};
} // namespace rpgm
