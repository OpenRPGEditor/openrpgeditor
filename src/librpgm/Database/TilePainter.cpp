#include "Database/TilePainter.hpp"

#include "Database/Map.hpp"
#include "Database/TileHelper.hpp"

#include <algorithm>
#include <cmath>

TilePainter::TilePainter(Map& map, std::function<void(int x, int y)> changed)
: m_map(map)
, m_changed(std::move(changed))
, m_autotiles(map, m_changed) {}

void TilePainter::write(int tileX, int tileY, int layer, int tileId) {
  const int previous = m_map.tileAt(tileX, tileY, layer);
  if (previous == tileId) {
    return;
  }

  m_map.setTileAt(tileId, tileX, tileY, layer);
  if (m_map.tileAt(tileX, tileY, layer) != tileId) {
    return;
  }

  if (m_changed) {
    m_changed(tileX, tileY);
  }

  // An ordinary tile can replace an autotile, exposing its neighbors.
  if (layer < SHADOW_LAYER && (TileHelper::isAutoTile(previous) || TileHelper::isAutoTile(tileId))) {
    m_autotiles.updateAround(tileX, tileY, layer);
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
    }
  }
}

void TilePainter::erase(int tileX, int tileY) {
  for (int layer = 0; layer < SHADOW_LAYER; ++layer) {
    write(tileX, tileY, layer, 0);
  }

  const auto bits = static_cast<unsigned>(m_map.tileAt(tileX, tileY, SHADOW_LAYER));
  write(tileX, tileY, SHADOW_LAYER, static_cast<int>(bits & ~0x0fU));
}

void TilePainter::drawRegion(const int x, const int y, const int region) {
  write(x, y, REGION_LAYER, region);
}

void TilePainter::fill(const std::vector<Cell>& cells, const Stamp& stamp, const int originX, const int originY) {
  if (stamp.width <= 0 || stamp.height <= 0 || stamp.cells.empty()) {
    return;
  }

  const auto wrap = [](const int value, const int size) {
    return ((value % size) + size) % size;
  };

  for (const auto& [x, y] : cells) {
    const auto index = static_cast<size_t>(wrap(y - originY, stamp.height) * stamp.width + wrap(x - originX, stamp.width));
    if (index >= stamp.cells.size()) {
      continue;
    }

    const auto& cell = stamp.cells[index];
    for (int layer = 0; layer < 4; ++layer) {
      if (cell[layer] == -1) {
        continue;
      }

      write(x, y, layer, cell[layer]);
    }
  }
}

void TilePainter::erase(const std::vector<Cell>& cells) {
  for (const auto& [x, y] : cells) {
    erase(x, y);
  }
}

void TilePainter::fillRegion(const std::vector<Cell>& cells, const int region) {
  for (const auto& [x, y] : cells) {
    drawRegion(x, y, region);
  }
}

namespace {
// Quarters are numbered as RPG Maker draws them: top-left, top-right, bottom-left, bottom-right
unsigned shadowBit(const int quarterX, const int quarterY) {
  return 1U << (((static_cast<unsigned>(quarterY) & 1U) << 1U) | (static_cast<unsigned>(quarterX) & 1U));
}

int tileOf(const int quarter) {
  return quarter >= 0 ? quarter / 2 : -1;
}
} // namespace

bool TilePainter::hasShadow(const int quarterX, const int quarterY) const {
  const int x = tileOf(quarterX);
  const int y = tileOf(quarterY);
  if (x < 0 || y < 0 || x >= m_map.width() || y >= m_map.height()) {
    return false;
  }

  return (static_cast<unsigned>(m_map.tileAt(x, y, SHADOW_LAYER)) & shadowBit(quarterX, quarterY)) != 0;
}

void TilePainter::setShadow(const int quarterX, const int quarterY, const bool shadow) {
  const int x = tileOf(quarterX);
  const int y = tileOf(quarterY);
  if (x < 0 || y < 0 || x >= m_map.width() || y >= m_map.height()) {
    return;
  }

  const auto bits = static_cast<unsigned>(m_map.tileAt(x, y, SHADOW_LAYER));
  const unsigned value = shadow ? bits | shadowBit(quarterX, quarterY) : bits & ~shadowBit(quarterX, quarterY);
  if (value != bits) {
    write(x, y, SHADOW_LAYER, static_cast<int>(value));
  }
}

std::vector<TilePainter::Cell> TilePainter::rectangleCells(const int x0, const int y0, const int x1, const int y1) {
  std::vector<Cell> cells;
  const auto [left, right] = std::minmax(x0, x1);
  const auto [top, bottom] = std::minmax(y0, y1);
  cells.reserve(static_cast<size_t>(right - left + 1) * (bottom - top + 1));
  for (int y = top; y <= bottom; ++y) {
    for (int x = left; x <= right; ++x) {
      cells.push_back({x, y});
    }
  }

  return cells;
}

std::vector<TilePainter::Cell> TilePainter::lineCells(int x0, int y0, const int x1, const int y1) {
  std::vector<Cell> cells;
  const int dx = std::abs(x1 - x0);
  const int dy = -std::abs(y1 - y0);
  const int stepX = x0 < x1 ? 1 : -1;
  const int stepY = y0 < y1 ? 1 : -1;
  int error = dx + dy;
  while (true) {
    cells.push_back({x0, y0});
    if (x0 == x1 && y0 == y1) {
      break;
    }

    const int twice = 2 * error;
    if (twice >= dy) {
      error += dy;
      x0 += stepX;
    }

    if (twice <= dx) {
      error += dx;
      y0 += stepY;
    }
  }

  return cells;
}

std::vector<TilePainter::Cell> TilePainter::ellipseCells(const int x0, const int y0, const int x1, const int y1) {
  std::vector<Cell> cells;
  const auto [left, right] = std::minmax(x0, x1);
  const auto [top, bottom] = std::minmax(y0, y1);
  // A cell is in the ellipse if its center is
  const double radiusX = (right - left + 1) / 2.0;
  const double radiusY = (bottom - top + 1) / 2.0;
  const double centerX = left + radiusX;
  const double centerY = top + radiusY;
  for (int y = top; y <= bottom; ++y) {
    for (int x = left; x <= right; ++x) {
      const double dx = (x + 0.5 - centerX) / radiusX;
      const double dy = (y + 0.5 - centerY) / radiusY;
      if (dx * dx + dy * dy <= 1.0) {
        cells.push_back({x, y});
      }
    }
  }

  return cells;
}

std::vector<TilePainter::Cell> TilePainter::floodCells(const Map& map, const int x, const int y, const bool regions) {
  const int width = map.width();
  const int height = map.height();
  if (x < 0 || y < 0 || x >= width || y >= height) {
    return {};
  }

  const auto sameAs = [&map, regions, x, y](const int otherX, const int otherY) {
    if (regions) {
      return map.tileAt(otherX, otherY, REGION_LAYER) == map.tileAt(x, y, REGION_LAYER);
    }

    for (int layer = 0; layer < 4; ++layer) {
      if (!TileHelper::isSameKindTile(map.tileAt(otherX, otherY, layer), map.tileAt(x, y, layer))) {
        return false;
      }
    }

    return true;
  };

  std::vector<Cell> cells;
  std::vector<bool> seen(static_cast<size_t>(width) * height);
  std::vector<Cell> pending{{x, y}};
  seen[static_cast<size_t>(y) * width + x] = true;
  while (!pending.empty()) {
    const Cell cell = pending.back();
    pending.pop_back();
    cells.push_back(cell);
    for (const auto& [dx, dy] : {std::pair{-1, 0}, {1, 0}, {0, -1}, {0, 1}}) {
      const int nextX = cell.x + dx;
      const int nextY = cell.y + dy;
      if (nextX < 0 || nextY < 0 || nextX >= width || nextY >= height || seen[static_cast<size_t>(nextY) * width + nextX]) {
        continue;
      }

      seen[static_cast<size_t>(nextY) * width + nextX] = true;
      if (sameAs(nextX, nextY)) {
        pending.push_back({nextX, nextY});
      }
    }
  }

  // Row by row, as the other shapes are
  std::ranges::sort(cells, [](const Cell& a, const Cell& b) {
    return a.y != b.y ? a.y < b.y : a.x < b.x;
  });

  return cells;
}
