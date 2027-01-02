#include "Database/TilePainter.hpp"

#include "Database/Map.hpp"
#include "Database/TileHelper.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <optional>
#include <vector>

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
  if (layer < skShadowLayer && (TileHelper::isAutoTile(previous) || TileHelper::isAutoTile(tileId))) {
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
  for (int layer = 0; layer < skShadowLayer; ++layer) {
    write(tileX, tileY, layer, 0);
  }

  const auto bits = static_cast<unsigned>(m_map.tileAt(tileX, tileY, skShadowLayer));
  write(tileX, tileY, skShadowLayer, static_cast<int>(bits & ~0x0fU));
}

void TilePainter::drawRegion(const int x, const int y, const int region) {
  write(x, y, skRegionLayer, region);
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

// Quarters are numbered as RPG Maker draws them: top-left, top-right, bottom-left, bottom-right
unsigned TilePainter::shadowBit(const int quarterX, const int quarterY) {
  return 1U << (((static_cast<unsigned>(quarterY) & 1U) << 1U) | (static_cast<unsigned>(quarterX) & 1U));
}

namespace {
int tileOf(const int quarter) {
  return quarter >= 0 ? quarter / 2 : -1;
}
} // namespace

int TilePainter::Grid::tileAt(int tileX, int tileY, int layer) const {
  if (!read || tileX < 0 || tileY < 0 || tileX >= width || tileY >= height || layer < 0 || layer > skRegionLayer) {
    return 0;
  }

  return read(tileX, tileY, layer);
}

bool TilePainter::Grid::hasShadow(int quarterX, int quarterY) const {
  const auto bits = static_cast<unsigned>(tileAt(tileOf(quarterX), tileOf(quarterY), skShadowLayer));
  return (bits & shadowBit(quarterX, quarterY)) != 0;
}

bool TilePainter::hasShadow(const int quarterX, const int quarterY) const {
  const int x = tileOf(quarterX);
  const int y = tileOf(quarterY);
  if (x < 0 || y < 0 || x >= m_map.width() || y >= m_map.height()) {
    return false;
  }

  return (static_cast<unsigned>(m_map.tileAt(x, y, skShadowLayer)) & shadowBit(quarterX, quarterY)) != 0;
}

void TilePainter::setShadow(const int quarterX, const int quarterY, const bool shadow) {
  const int x = tileOf(quarterX);
  const int y = tileOf(quarterY);
  if (x < 0 || y < 0 || x >= m_map.width() || y >= m_map.height()) {
    return;
  }

  const auto bits = static_cast<unsigned>(m_map.tileAt(x, y, skShadowLayer));
  const unsigned value = shadow ? bits | shadowBit(quarterX, quarterY) : bits & ~shadowBit(quarterX, quarterY);
  if (value != bits) {
    write(x, y, skShadowLayer, static_cast<int>(value));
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

std::vector<TilePainter::Cell> TilePainter::floodCells(const Map& map, const int tileX, const int tileY, const bool regions) {
  const Grid grid{
      .width = map.width(),
      .height = map.height(),
      .read =
          [&map](int column, int row, int layer) {
            return map.tileAt(column, row, layer);
          },
  };
  return grid.floodCells(tileX, tileY, regions ? std::optional{skRegionLayer} : std::nullopt);
}

namespace {
struct RowBounds {
  int first;
  int last;
};

// The seed is already claimed. Each successful claim must exclude that cell from later visits.
template <typename Claim, typename Visit>
void visitConnectedRuns(int width, int height, int tileX, int tileY, const Claim& select, const Visit& visit) {
  struct Run {
    int left;
    int right;
    int row;
    int direction;
  };

  std::vector<Run> pending;
  std::vector<Run> current;

  const auto enqueue = [&](int left, int right, int row, int direction) {
    const int next = row + direction;
    if (next >= 0 && next < height) {
      pending.push_back({.left = left, .right = right, .row = next, .direction = direction});
    }
  };

  // Claim an entire horizontal run before visiting the rows above and below.
  const auto extend = [&](int column, int row) {
    int first = column;
    int last = column;
    while (first > 0 && select(first - 1, row)) {
      --first;
    }

    while (last + 1 < width && select(last + 1, row)) {
      ++last;
    }

    visit(first, last, row);
    return RowBounds{.first = first, .last = last};
  };

  const auto initial = extend(tileX, tileY);
  enqueue(initial.first, initial.last, tileY, -1);
  enqueue(initial.first, initial.last, tileY, 1);

  while (!pending.empty()) {
    current.clear();
    current.swap(pending);

    for (const auto& run : current) {
      for (int column = run.left; column <= run.right; ++column) {
        if (!select(column, run.row)) {
          continue;
        }

        const auto span = extend(column, run.row);
        enqueue(span.first, span.last, run.row, run.direction);

        // Only the parts beyond the previous run can reach new cells behind us.
        if (span.first < run.left) {
          enqueue(span.first, run.left - 1, run.row, -run.direction);
        }

        if (span.last > run.right) {
          enqueue(run.right + 1, span.last, run.row, -run.direction);
        }

        column = span.last;
      }
    }
  }
}

template <typename Match>
std::vector<TilePainter::Cell> connectedCells(int width, int height, int tileX, int tileY, const Match& sameAs) {
  enum class Mark : std::uint8_t {
    Unseen,
    Boundary,
    Selected,
  };

  const auto index = [&](int column, int row) {
    return (static_cast<std::size_t>(row) * width) + column;
  };

  std::vector<RowBounds> bounds(height, {.first = width, .last = -1});

  // Byte storage allows a bulk clear even when optimizing for size.
  constexpr auto unseen = magic_enum::enum_integer(Mark::Unseen);
  constexpr auto selected = magic_enum::enum_integer(Mark::Selected);
  constexpr auto boundary = magic_enum::enum_integer(Mark::Boundary);
  std::vector<std::uint8_t> marks(static_cast<std::size_t>(width) * height, unseen);
  std::size_t count{};
  int top = tileY;
  int bottom = tileY;

  const auto select = [&](int column, int row) {
    auto& mark = marks.at(index(column, row));
    if (mark != unseen) {
      return false;
    }

    mark = sameAs(column, row) ? selected : boundary;
    return mark == selected;
  };

  marks.at(index(tileX, tileY)) = selected;
  visitConnectedRuns(width, height, tileX, tileY, select, [&](int first, int last, int row) {
    count += static_cast<std::size_t>(last - first + 1);
    auto& range = bounds.at(row);
    range.first = std::min(range.first, first);
    range.last = std::max(range.last, last);
    top = std::min(top, row);
    bottom = std::max(bottom, row);
  });

  // Emit the selected rows in map order without sorting every tile in a large fill.
  std::vector<TilePainter::Cell> cells;
  cells.reserve(count);
  for (int row = top; row <= bottom; ++row) {
    const auto& range = bounds.at(row);
    for (int column = range.first; column <= range.last; ++column) {
      if (marks.at(index(column, row)) == selected) {
        cells.push_back({.x = column, .y = row});
      }
    }
  }

  return cells;
}
} // namespace

bool TilePainter::floodRegion(std::vector<std::uint16_t>& regions, int width, int first, std::uint16_t value) {
  if (width <= 0 || first < 0 || static_cast<std::size_t>(first) >= regions.size() || regions.size() > std::numeric_limits<int>::max() || regions.size() % static_cast<std::size_t>(width) != 0) {
    return false;
  }

  const auto target = regions.at(first);
  if (target == value) {
    return false;
  }

  // The replacement ID doubles as the visited mark. No cell list or scratch layer is needed.
  const auto claim = [&](int column, int row) {
    auto& cell = regions.at((row * width) + column);
    if (cell != target) {
      return false;
    }

    cell = value;
    return true;
  };

  regions.at(first) = value;
  visitConnectedRuns(width, static_cast<int>(regions.size()) / width, first % width, first / width, claim, [](int, int, int) {});
  return true;
}

std::vector<TilePainter::Cell> TilePainter::Grid::floodCells(int tileX, int tileY, std::optional<int> plane) const {
  if (!read || tileX < 0 || tileY < 0 || tileX >= width || tileY >= height || (plane && (*plane < 0 || *plane > skRegionLayer || *plane == skShadowLayer))) {
    return {};
  }

  // Layer offsets use signed cell indices.
  if (width > std::numeric_limits<int>::max() / height) {
    return {};
  }

  const int start = plane.value_or(0);
  const int end = plane ? start + 1 : skShadowLayer;
  std::array<int, TileHelper::gkMaxLayers> seed{};
  for (int layer = start; layer < end; ++layer) {
    seed.at(layer) = read(tileX, tileY, layer);
  }

  if (plane && (*plane == skRegionLayer || !TileHelper::isAutoTile(seed.at(start)))) {
    const int target = seed.at(start);
    return connectedCells(width, height, tileX, tileY, [&](int column, int row) {
      return read(column, row, start) == target;
    });
  }

  const auto sameAs = [&](int column, int row) {
    for (int layer = start; layer < end; ++layer) {
      const int tile = read(column, row, layer);
      if (tile != seed.at(layer) && !TileHelper::isSameKindTile(tile, seed.at(layer))) {
        return false;
      }
    }

    return true;
  };

  return connectedCells(width, height, tileX, tileY, sameAs);
}
