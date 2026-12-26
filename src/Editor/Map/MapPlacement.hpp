#ifndef ORE_MAP_MAPPLACEMENT_HPP
#define ORE_MAP_MAPPLACEMENT_HPP

namespace editor {
struct MapPlacement {
  int mapId{};
  int x{};
  int y{};
  bool operator==(const MapPlacement&) const = default;
};
} // namespace editor

#endif
