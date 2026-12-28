#ifndef ORE_MAP_MAPPLACEMENT_HPP
#define ORE_MAP_MAPPLACEMENT_HPP

#include <map>

namespace editor {
struct MapPlacement {
  int mapId{};
  int x{};
  int y{};
  std::map<int, int> eventSlots;

  bool operator==(const MapPlacement&) const = default;
};
} // namespace editor

#endif
