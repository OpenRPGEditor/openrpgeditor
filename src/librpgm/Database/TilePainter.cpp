#include "Database/TilePainter.hpp"

#include "Database/Map.hpp"
#include "Database/TileHelper.hpp"

TilePainter::TilePainter(Map& map, std::function<void(int x, int y)> changed)
: m_map(map)
, m_changed(std::move(changed))
, m_autotiles(map, m_changed) {}

void TilePainter::write(const int x, const int y, const int layer, const int tileId) {
  m_map.setTileAt(tileId, x, y, layer);
  if (m_changed) {
    m_changed(x, y);
  }
}

void TilePainter::draw(const int x, const int y, const Stamp& stamp) {
  // Laid out from @p x, @p y as it was selected in the tileset
  for (int index = 0; index < static_cast<int>(stamp.cells.size()); ++index) {
    const int cellX = x + (stamp.width > 0 ? index % stamp.width : 0);
    const int cellY = y + (stamp.width > 0 ? index / stamp.width : 0);
    const auto& cell = stamp.cells[index];
    for (int layer = 0; layer < 4; ++layer) {
      if (cell[layer] == -1) {
        continue;
      }
      write(cellX, cellY, layer, cell[layer]);
      if (TileHelper::isAutoTile(cell[layer])) {
        m_autotiles.updateAround(cellX, cellY, layer);
      }
    }
  }
}

void TilePainter::erase(const int x, const int y) {
  for (int layer = 0; layer < 5; ++layer) {
    write(x, y, layer, 0);
    m_autotiles.updateAround(x, y, layer);
  }
}

void TilePainter::drawRegion(const int x, const int y, const int region) { write(x, y, RegionLayer, region); }
