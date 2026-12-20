#include "Database/Tileset.hpp"
#include <limits>

int main() {
  Tileset tiles;
  const auto& view = tiles;
  constexpr auto end = TileHelper::TILE_ID_MAX;
  if (tiles.id() != 0 || tiles.mode() != Tileset::Mode::World || tiles.flag(5) != 0 || !tiles.flags().empty()) {
    return 1;
  }

  for (int id : {std::numeric_limits<int>::min(), -1, end, std::numeric_limits<int>::max()}) {
    tiles.setFlag(id, 1);
    tiles.setTerrainTag(id, 7);
    if (tiles.flag(id) || view.flag(id) || !tiles.flags().empty() || tiles.isModified()) {
      return 2;
    }
  }

  tiles.setFlag(7, 2, false);
  if (!tiles.flags().empty() || tiles.isModified()) {
    return 3;
  }

  tiles.setFlag(7, 3);
  tiles.setTerrainTag(7, 4);
  if (tiles.flags().size() != 8 || tiles.flag(7) != 0x4003 || tiles.flag(6) != 0 || tiles.flags()[6].has_value()) {
    return 4;
  }

  tiles.setFlag(7, 1, false);
  tiles.setFlag(end - 1, 0x100);
  if (tiles.flag(7) != 0x4002 || view.flag(end - 1) != 0x100 || !tiles.isModified()) {
    return 5;
  }

  tiles.restoreOriginal();
  if (!tiles.flags().empty() || tiles.isModified()) {
    return 6;
  }

  tiles.setFlag(0, 0x10);
  tiles.acceptChanges();
  tiles.markSaved();
  tiles.setFlag(0, 0x10);
  tiles.setTerrainTag(0, 0);
  if (tiles.isModified()) {
    return 7;
  }

  const nlohmann::ordered_json saved = tiles;
  const auto restored = saved.get<Tileset>();
  return restored.flags() == tiles.flags() ? 0 : 8;
}
