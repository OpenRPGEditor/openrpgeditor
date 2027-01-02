#include "Database/AutotileUpdater.hpp"
#include "Database/Event.hpp"
#include "Database/Map.hpp"
#include "Database/TileHelper.hpp"
#include "Database/TilePainter.hpp"
#include <cstddef>
#include <cstdint>

#include <algorithm>
#include <array>
#include <climits>
#include <optional>
#include <print>
#include <vector>

namespace {
constexpr int FLOOR = TileHelper::TILE_ID_A2;
constexpr int ROOF = TileHelper::TILE_ID_A3;
constexpr int SIDE = TileHelper::TILE_ID_A4 + (8 * 48);
constexpr int WATER = TileHelper::TILE_ID_A1;
constexpr int FALLS = WATER + (5 * 48);

struct Surface {
  static constexpr int WIDTH = 7;
  static constexpr int HEIGHT = 6;
  std::array<int, static_cast<std::size_t>(WIDTH) * HEIGHT * 6U> data{};
  int reads{};
  int writes{};
  bool invalid{};

  int& at(int tileX, int tileY, int layer) {
    return data.at(((((layer * HEIGHT) + tileY) * WIDTH) + tileX));
  }

  bool inBounds(int tileX, int tileY, int layer) {
    if (tileX >= 0 && tileY >= 0 && tileX < WIDTH && tileY < HEIGHT && layer >= 0 && layer < 5) {
      return true;
    }

    invalid = true;
    return false;
  }

  AutotileUpdater updater() {
    return {WIDTH, HEIGHT,
            [this](int tileX, int tileY, int layer) {
              ++reads;
              return inBounds(tileX, tileY, layer) ? at(tileX, tileY, layer) : 0;
            },
            [this](int tileX, int tileY, int layer, int tile) {
              if (!inBounds(tileX, tileY, layer)) {
                return;
              }

              if (at(tileX, tileY, layer) == tile) {
                invalid = true;
              }

              at(tileX, tileY, layer) = tile;
              ++writes;
            }};
  }
};

bool neighbors() {
  Surface surface;
  auto updater = surface.updater();
  // Erasing the center exposes a different edge or corner on each neighbor.
  // The outside edges must keep their hand-selected shapes.
  for (int tileY = 1; tileY <= 3; ++tileY) {
    for (int tileX = 2; tileX <= 4; ++tileX) {
      surface.at(tileX, tileY, 1) = FLOOR;
    }
  }

  surface.at(3, 2, 1) = 0;
  surface.at(1, 2, 1) = FLOOR + 46;
  updater.updateInRect(3, 2, 1, 1, 1);
  constexpr std::array expected{4, 28, 8, 24, -1, 16, 2, 20, 1};
  for (int i = 0; i < 9; ++i) {
    if (surface.at(2 + (i % 3), 1 + (i / 3), 1) != (i == 4 ? 0 : FLOOR + expected.at(i))) {
      return false;
    }
  }

  if (surface.writes != 8 || surface.at(1, 2, 1) != FLOOR + 46) {
    return false;
  }

  surface.at(3, 2, 1) = FLOOR + 46;
  updater.updateAround(3, 2, 1);
  if (surface.writes != 17) {
    return false;
  }

  for (int tileY = 1; tileY <= 3; ++tileY) {
    for (int tileX = 2; tileX <= 4; ++tileX) {
      if (surface.at(tileX, tileY, 1) != FLOOR) {
        return false;
      }
    }
  }

  updater.updateAround(3, 2, 1);
  return surface.writes == 17 && !surface.invalid;
}

bool layersAndShadows() {
  Surface surface;
  auto updater = surface.updater();
  surface.at(2, 1, 0) = ROOF;
  surface.at(2, 2, 0) = ROOF;
  surface.at(3, 2, 0) = TileHelper::TILE_ID_A5;
  surface.at(3, 2, 1) = FLOOR;
  surface.at(3, 2, 2) = FALLS;
  surface.at(3, 2, 3) = SIDE;
  surface.at(3, 2, 4) = 0x4000a;
  surface.at(3, 2, 5) = 37;
  updater.updateAll();
  if (surface.at(2, 1, 0) != ROOF + 7 || surface.at(2, 2, 0) != ROOF + 13 || surface.at(3, 2, 1) != FLOOR + 46 || surface.at(3, 2, 2) != FALLS + 3 || surface.at(3, 2, 3) != SIDE + 15 ||
      surface.at(3, 2, 4) != 0x40005 || surface.at(3, 2, 5) != 37) {
    return false;
  }

  const int writes = surface.writes;
  updater.updateAll();
  if (writes != surface.writes) {
    return false;
  }

  surface.at(2, 1, 0) = 0;
  updater.updateAround(2, 1, 0);
  if (surface.at(3, 2, 4) != 0x40000) {
    return false;
  }

  surface.at(3, 2, 4) = 3;
  updater.updateAround(2, 1, 2);
  return !surface.invalid && surface.at(3, 2, 4) == 3;
}

bool wallColumns() {
  Surface surface;
  auto updater = surface.updater();
  for (int tileY = 2; tileY <= 3; ++tileY) {
    for (int tileX = 2; tileX <= 3; ++tileX) {
      surface.at(tileX, tileY, 1) = ROOF;
    }
  }

  updater.updateInRect(2, 2, 2, 2, 1);
  if (surface.at(2, 2, 1) != ROOF + 3 || surface.at(2, 3, 1) != ROOF + 9 || surface.at(3, 2, 1) != ROOF + 6 || surface.at(3, 3, 1) != ROOF + 12) {
    return false;
  }

  // Different heights separate roof columns even where the rows coincide.
  surface.at(3, 1, 1) = ROOF;
  updater.updateInRect(2, 1, 2, 3, 1);
  if (surface.at(2, 2, 1) != ROOF + 7 || surface.at(3, 2, 1) != ROOF + 5) {
    return false;
  }

  // A wall face can continue into a taller roof on both sides.
  surface.at(3, 2, 2) = SIDE;
  for (int tileY = 1; tileY <= 3; ++tileY) {
    surface.at(2, tileY, 2) = surface.at(4, tileY, 2) = ROOF;
  }

  updater.update(3, 2, 2, 0xff);
  if (surface.at(3, 2, 2) != SIDE + 10) {
    return false;
  }

  surface.at(4, 3, 2) = 0;
  updater.update(3, 2, 2, 0x04);
  return !surface.invalid && surface.at(3, 2, 2) == SIDE + 14;
}

bool waterBorders() {
  if (!TileHelper::shouldCreateBorder(WATER, WATER + 48) || TileHelper::shouldCreateBorder(WATER, FALLS) || TileHelper::shouldCreateBorder(FALLS, WATER) ||
      !TileHelper::shouldCreateBorder(FALLS, FLOOR)) {
    return false;
  }

  Surface surface;
  auto updater = surface.updater();
  surface.at(1, 1, 1) = WATER;
  surface.at(2, 1, 1) = FALLS;
  surface.at(3, 1, 1) = FLOOR;
  updater.update(2, 1, 1, 0xff);
  if (surface.at(2, 1, 1) != FALLS + 2) {
    return false;
  }

  surface.at(1, 1, 1) = 0;
  surface.at(3, 1, 1) = WATER;
  updater.update(2, 1, 1, 0x10);
  if (surface.at(2, 1, 1) != FALLS + 3) {
    return false;
  }

  updater.update(2, 1, 1, 0x40);
  return !surface.invalid && surface.at(2, 1, 1) == FALLS + 1;
}

bool bounds() {
  Surface surface;
  auto updater = surface.updater();
  updater.update(-1, 0, 0, 0xff);
  updater.update(0, 0, 4, 0xff);
  updater.updateAround(INT_MIN, INT_MAX, 1);
  updater.updateAround(0, 0, -1);
  updater.updateInRect(0, 0, 3, 3, 5);
  updater.updateInRect(0, 0, 0, 3, 1);
  updater.updateInRect(INT_MAX, INT_MIN, INT_MAX, INT_MAX, 0);
  updater.updateShadow(INT_MIN, 0);
  if (surface.reads != 0 || surface.writes != 0) {
    return false;
  }

  surface.at(0, 0, 1) = FLOOR;
  updater.updateInRect(-2, -2, 3, 3, 1);
  if (surface.at(0, 0, 1) != FLOOR + 38) {
    return false;
  }

  surface.at(6, 5, 3) = FLOOR;
  updater.updateInRect(6, 5, INT_MAX, INT_MAX, 3);
  if (surface.at(6, 5, 3) != FLOOR + 34) {
    return false;
  }

  AutotileUpdater(2, 2, {}, {}).updateAll();
  return !surface.invalid && surface.writes == 2;
}

bool mapAdapter() {
  Map map(1, 1);
  int changed = 0;
  AutotileUpdater updater(map, [&](int, int) {
    ++changed;
  });
  map.setTileAt(FLOOR + 46, 0, 0, 0);
  map.setTileAt(FALLS + 3, 0, 0, 1);
  map.setTileAt(SIDE, 0, 0, 2);
  updater.updateAll();
  updater.updateAll();
  if (changed != 3 || map.tileAt(0, 0, 0) != FLOOR || map.tileAt(0, 0, 1) != FALLS || map.tileAt(0, 0, 2) != SIDE + 15) {
    return false;
  }

  map.setWidth(3);
  map.setHeight(2);
  map.setData({1, std::nullopt, FLOOR});
  map.markSaved();
  map.setTileAt(7, 0, 0, -1);
  map.setTileAt(7, 0, 0, 6);
  map.setTileAt(7, 0, 1, 0);
  if (map.isModified() || map.tileAt(0, 0, -1) != 0 || map.tileAt(0, 0, 6) != 0 || map.tileAt(0, 1, 0) != 0 || map.tileAt(1, 0, 0) != 0) {
    return false;
  }

  updater.updateAll();
  if (changed != 4 || map.tileAt(2, 0, 0) != FLOOR + 40) {
    return false;
  }

  Event event;
  event.setX(2);
  map.restoreEvent(2, event);
  event.setY(1);
  map.restoreEvent(3, event);
  map.resize(4, 1);
  if (map.data().size() != 24 || map.data().at(1) || map.tileAt(2, 0, 0) != FLOOR + 40 || map.tileAt(3, 0, 0) != 0 || map.events().at(0) || map.events().at(1) || !map.events().at(2) ||
      map.events().at(3)) {
    return false;
  }

  updater.updateAll();
  if (map.tileAt(2, 0, 0) != FLOOR + 32 || changed != 5) {
    return false;
  }

  map.resize(-1, 2);
  map.resize(INT_MAX, INT_MAX);
  if (map.width() != 4 || map.height() != 1) {
    return false;
  }

  map.setWidth(INT_MAX);
  map.setHeight(INT_MAX);
  map.setTileAt(9, INT_MAX - 1, INT_MAX - 1, 5);
  return map.tileAt(INT_MAX - 1, INT_MAX - 1, 5) == 0 && map.tileAt(0, 0, 0) == 1;
}

bool paintAndErase() {
  Map map(3, 3);
  TilePainter painter(map);
  map.setTileAt(0x40005, 1, 1, 4);
  map.setTileAt(37, 1, 1, 5);
  painter.setShadow(3, 3, true);
  painter.setShadow(2, 2, false);
  if (map.tileAt(1, 1, 4) != 0x4000c || !painter.hasShadow(3, 3) || painter.hasShadow(INT_MIN, 2)) {
    return false;
  }

  map.setTileAt(FLOOR, 1, 1, 3);
  map.setTileAt(FLOOR, 2, 1, 3);
  painter.draw(1, 1, {.cells = {{{-1, -1, -1, 12}}}});
  if (map.tileAt(2, 1, 3) != FLOOR + 16 || map.tileAt(1, 1, 4) != 0x4000c) {
    return false;
  }

  painter.erase(1, 1);
  return map.tileAt(1, 1, 3) == 0 && map.tileAt(1, 1, 4) == 0x40000 && map.tileAt(1, 1, 5) == 37;
}

int upperLayer() {
  Map map(3, 3);
  map.setTileAt(TileHelper::TILE_ID_A2, 1, 1, 3);
  map.setTileAt(0x40000, 1, 1, 4);
  map.setTileAt(37, 1, 1, 5);
  int changed = 0;
  AutotileUpdater updater(map, [&](int, int) {
    ++changed;
  });
  updater.updateAll();
  const int writes = changed;
  updater.updateAll();
  std::println("Layer 4 tile {}, shadow {}, region {}, writes {} then {}", map.tileAt(1, 1, 3), map.tileAt(1, 1, 4), map.tileAt(1, 1, 5), writes, changed - writes);
  return map.tileAt(1, 1, 3) == TileHelper::TILE_ID_A2 + 46 && map.tileAt(1, 1, 4) == 0x40000 && map.tileAt(1, 1, 5) == 37 && writes == 1 && writes == changed ? 0 : 1;
}

bool joinedRuns() {
  // The outer columns reconnect at both ends. The middle tile is isolated.
  constexpr int width = 7;
  constexpr int height = 5;
  std::array<int, static_cast<std::size_t>(width) * height> reads{};
  const TilePainter::Grid grid{
      .width = width,
      .height = height,
      .read =
          [&](int column, int row, int layer) {
            const int offset = (row * width) + column;
            ++reads.at(offset);
            const bool border = row == 0 || row == height - 1 || column == 0 || column == width - 1;
            const bool island = row == height / 2 && column == width / 2;
            return layer == 2 && (border || island) ? FLOOR + offset : 0;
          },
  };

  std::vector<TilePainter::Cell> expected;
  for (int row = 0; row < height; ++row) {
    for (int column = 0; column < width; ++column) {
      if (row == 0 || row == height - 1 || column == 0 || column == width - 1) {
        expected.push_back({.x = column, .y = row});
      }
    }
  }

  if (grid.floodCells(width / 2, height - 1, 2) != expected) {
    return false;
  }

  return std::ranges::all_of(reads, [](int count) {
    return count <= 1;
  });
}

bool reverseBranches() {
  // Enter the center prong from its tip. Both outer prongs require turning back.
  const TilePainter::Grid grid{
      .width = 5,
      .height = 2,
      .read =
          [](int column, int row, int) {
            return row == 1 || column % 2 == 0 ? FLOOR : 0;
          },
  };
  const std::vector<TilePainter::Cell> expected{
      {.x = 0, .y = 0}, {.x = 2, .y = 0}, {.x = 4, .y = 0}, {.x = 0, .y = 1}, {.x = 1, .y = 1}, {.x = 2, .y = 1}, {.x = 3, .y = 1}, {.x = 4, .y = 1},
  };
  return grid.floodCells(2, 0) == expected;
}

bool regionFills() {
  const std::vector<std::uint16_t> original{1, 0, 1, 0, 1, 1, 1, 0, 0, 0, 0, 1};
  auto cells = original;
  if (TilePainter::floodRegion(cells, 0, 0, 2) || TilePainter::floodRegion(cells, 5, 0, 2) || TilePainter::floodRegion(cells, 4, -1, 2) || TilePainter::floodRegion(cells, 4, 12, 2) ||
      TilePainter::floodRegion(cells, 4, 0, 1) || cells != original) {
    return false;
  }

  // The last tile only touches the island diagonally. Zero is a valid replacement and seed.
  if (!TilePainter::floodRegion(cells, 4, 2, 0) || cells != std::vector<std::uint16_t>{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}) {
    return false;
  }

  cells = {0, 0, 1, 0};
  return TilePainter::floodRegion(cells, 1, 0, 255) && cells == std::vector<std::uint16_t>{255, 255, 1, 0};
}

bool floodQueries() {
  Map map(3, 2);
  map.setTileAt(FLOOR, 0, 0, 0);
  map.setTileAt(FLOOR + 47, 1, 0, 0);
  map.setTileAt(FLOOR, 1, 1, 0);
  map.setTileAt(7, 1, 1, 3);
  map.setTileAt(8, 0, 0, TilePainter::skShadowLayer);
  map.setTileAt(4, 0, 0, TilePainter::skRegionLayer);
  map.setTileAt(4, 0, 1, TilePainter::skRegionLayer);
  map.setTileAt(4, 2, 1, TilePainter::skRegionLayer);
  const TilePainter::Grid grid{
      .width = map.width(),
      .height = map.height(),
      .read =
          [&map](int column, int row, int layer) {
            return map.tileAt(column, row, layer);
          },
  };
  using Cells = std::vector<TilePainter::Cell>;
  const Cells automatic{{.x = 0, .y = 0}, {.x = 1, .y = 0}};
  const Cells regions{{.x = 0, .y = 0}, {.x = 0, .y = 1}};
  const Cells ground{{.x = 0, .y = 0}, {.x = 1, .y = 0}, {.x = 1, .y = 1}};
  return TilePainter::floodCells(map, 1, 0, false) == automatic && TilePainter::floodCells(map, 0, 1, true) == regions && grid.floodCells(1, 1, 0) == ground &&
         grid.floodCells(0, 0, TilePainter::skShadowLayer).empty() && grid.floodCells(0, 0, -1).empty() && grid.floodCells(INT_MAX, 0).empty();
}

bool invalidGrid() {
  const TilePainter::Grid empty{.width = 1, .height = 1};
  const TilePainter::Grid oversized{
      .width = INT_MAX,
      .height = 2,
      .read =
          [](int, int, int) {
            return 0;
          },
  };
  return empty.floodCells(0, 0).empty() && oversized.floodCells(0, 0).empty();
}

} // namespace

int main() {
  if (!joinedRuns() || !reverseBranches() || !regionFills() || !floodQueries() || !invalidGrid()) {
    return 9;
  }

  if (!paintAndErase()) {
    return 8;
  }

  if (upperLayer() != 0) {
    return 7;
  }

  if (!neighbors()) {
    return 1;
  }

  if (!layersAndShadows()) {
    return 2;
  }

  if (!wallColumns()) {
    return 3;
  }

  if (!waterBorders()) {
    return 4;
  }

  if (!bounds()) {
    return 5;
  }

  return mapAdapter() ? 0 : 6;
}
