#include "Database/AutotileUpdater.hpp"

#include "Database/Map.hpp"
#include "Database/TileHelper.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <utility>

namespace {
constexpr unsigned ALL = 0xffU;
constexpr unsigned LOOK_LEFT = 0x10U | 0x01U | 0x08U;
constexpr unsigned LOOK_UP = 0x20U | 0x01U | 0x02U;
constexpr unsigned LOOK_RIGHT = 0x40U | 0x02U | 0x04U;
constexpr unsigned LOOK_DOWN = 0x80U | 0x04U | 0x08U;
constexpr int SHADOW_LAYER = 4;

unsigned axisMask(int coordinate, int start, int end, unsigned forward, unsigned backward) {
  if (coordinate < start) {
    return forward;
  }

  return coordinate == end ? backward : ALL;
}
} // namespace

AutotileUpdater::AutotileUpdater(int width, int height, Read read, Write write)
: m_width(width)
, m_height(height)
, m_read(std::move(read))
, m_write(std::move(write)) {}

AutotileUpdater::AutotileUpdater(Map& map, std::function<void(int, int)> changed)
: AutotileUpdater(
      map.width(), map.height(),
      [&map](int tileX, int tileY, int layer) {
        return map.tileAt(tileX, tileY, layer);
      },
      [&map, changed = std::move(changed)](int tileX, int tileY, int layer, int tile) {
        map.setTileAt(tile, tileX, tileY, layer);
        if (changed && map.tileAt(tileX, tileY, layer) == tile) {
          changed(tileX, tileY);
        }
      }) {
  m_map = &map;
}

int AutotileUpdater::width() const {
  return m_map != nullptr ? m_map->width() : m_width;
}

int AutotileUpdater::height() const {
  return m_map != nullptr ? m_map->height() : m_height;
}

bool AutotileUpdater::isValid(int tileX, int tileY) const {
  return tileX >= 0 && tileY >= 0 && tileX < width() && tileY < height();
}

// An off-map neighbor is distinct from an empty tile (0). Only walls have
// a top or bottom border where the map ends.
int AutotileUpdater::read(int tileX, int tileY, int layer) const {
  return isValid(tileX, tileY) ? m_read(tileX, tileY, layer) : -1;
}

void AutotileUpdater::updateAll() {
  for (int layer = 0; layer < SHADOW_LAYER; ++layer) {
    updateInRect(0, 0, width(), height(), layer);
  }
}

void AutotileUpdater::updateInRect(int left, int top, int rectWidth, int rectHeight, int layer) {
  if (!m_read || !m_write || rectWidth <= 0 || rectHeight <= 0 || layer < 0 || layer >= SHADOW_LAYER) {
    return;
  }

  // Intersect the brush with the map before expanding. Right and bottom are
  // exclusive, so they double as the coordinates of the outside neighbors.
  const int right = static_cast<int>(std::min<std::int64_t>(width(), static_cast<std::int64_t>(left) + rectWidth));
  const int bottom = static_cast<int>(std::min<std::int64_t>(height(), static_cast<std::int64_t>(top) + rectHeight));
  left = std::max(0, left);
  top = std::max(0, top);
  if (left >= right || top >= bottom) {
    return;
  }

  const int lastX = std::min(right, width() - 1);
  const int lastY = std::min(bottom, height() - 1);
  for (int tileY = std::max(0, top - 1); tileY <= lastY; ++tileY) {
    const unsigned vertical = axisMask(tileY, top, bottom, LOOK_DOWN, LOOK_UP);
    for (int tileX = std::max(0, left - 1); tileX <= lastX; ++tileX) {
      const unsigned horizontal = axisMask(tileX, left, right, LOOK_RIGHT, LOOK_LEFT);
      update(tileX, tileY, layer, horizontal & vertical);
    }
  }
}

void AutotileUpdater::updateAround(int tileX, int tileY, int layer) {
  if (!isValid(tileX, tileY)) {
    return;
  }

  // Keep point edits in brush order, with the painted cell reported first.
  update(tileX, tileY, layer, ALL);
  update(tileX, tileY - 1, layer, LOOK_DOWN);
  update(tileX - 1, tileY, layer, LOOK_RIGHT);
  update(tileX, tileY + 1, layer, LOOK_UP);
  update(tileX + 1, tileY, layer, LOOK_LEFT);
  update(tileX + 1, tileY - 1, layer, LOOK_DOWN & LOOK_LEFT);
  update(tileX - 1, tileY - 1, layer, LOOK_DOWN & LOOK_RIGHT);
  update(tileX - 1, tileY + 1, layer, LOOK_UP & LOOK_RIGHT);
  update(tileX + 1, tileY + 1, layer, LOOK_UP & LOOK_LEFT);
}

void AutotileUpdater::update(int tileX, int tileY, int layer, unsigned flags) {
  flags &= ALL;
  if (flags == 0 || !m_read || !m_write || layer < 0 || layer >= SHADOW_LAYER || !isValid(tileX, tileY)) {
    return;
  }

  const int tile = m_read(tileX, tileY, layer);
  int shaped = tile;
  if (TileHelper::isFloorTypeAutotile(tile)) {
    shaped = floorTypeTile(tileX, tileY, layer, flags, tile);
  } else if (TileHelper::isWallTypeAutotile(tile)) {
    shaped = wallTypeTile(tileX, tileY, layer, flags, tile);
  } else if (TileHelper::isWaterfallTypeAutotile(tile)) {
    shaped = waterfallTypeTile(tileX, tileY, layer, flags, tile);
  }

  if (shaped != tile) {
    m_write(tileX, tileY, layer, shaped);
  }

  if (layer == 0 && (flags & LOOK_LEFT) != 0) {
    updateShadow(tileX, tileY);
  }
}

void AutotileUpdater::updateShadow(int tileX, int tileY) {
  if (!m_read || !m_write || !isValid(tileX, tileY)) {
    return;
  }

  const bool shaded = TileHelper::isGroundTile(m_read(tileX, tileY, 0)) && TileHelper::isShadowingTile(read(tileX - 1, tileY, 0)) && TileHelper::isShadowingTile(read(tileX - 1, tileY - 1, 0));
  // Only the four low bits describe shadow quarters. MZ can store other data here.
  const int previous = m_read(tileX, tileY, SHADOW_LAYER);
  const int next = static_cast<int>((static_cast<unsigned>(previous) & ~0x0fU) | (shaded ? 5U : 0U));
  if (next != previous) {
    m_write(tileX, tileY, SHADOW_LAYER, next);
  }
}

int AutotileUpdater::floorTypeTile(const int tileX, const int tileY, const int layer, const unsigned flags, const int tileId) const {
  const auto kind = TileHelper::getAutoTileKind(tileId);
  const auto shape = TileHelper::getAutoTileShape(tileId);
  const auto dir = static_cast<unsigned>(TileHelper::floorShapeToDir(shape));
  const auto leftTop = directionBit(tileX - 1, tileY - 1, tileId, layer, flags & 0x01U, false);
  const auto rightTop = directionBit(tileX + 1, tileY - 1, tileId, layer, flags & 0x02U, false);
  const auto rightBottom = directionBit(tileX + 1, tileY + 1, tileId, layer, flags & 0x04U, false);
  const auto leftBottom = directionBit(tileX - 1, tileY + 1, tileId, layer, flags & 0x08U, false);
  const auto leftMiddle = directionBit(tileX - 1, tileY, tileId, layer, flags & 0x10U, false);
  const auto topMiddle = directionBit(tileX, tileY - 1, tileId, layer, flags & 0x20U, false);
  const auto rightMiddle = directionBit(tileX + 1, tileY, tileId, layer, flags & 0x40U, false);
  const auto bottomMiddle = directionBit(tileX, tileY + 1, tileId, layer, flags & 0x80U, false);
  const auto newShape = TileHelper::floorDirToShape(static_cast<int>(rightBottom | rightTop | leftTop | leftBottom | leftMiddle | topMiddle | rightMiddle | bottomMiddle | (dir & ~flags)));

  return TileHelper::makeAutoTileId(kind, newShape);
}

int AutotileUpdater::wallTypeTile(int tileX, int tileY, int layer, unsigned flags, int tileId) const {
  const auto matches = [&](int column, int row) {
    return TileHelper::isSameKindTile(read(column, row, layer), tileId);
  };

  int first = tileY;
  int last = tileY;
  while (matches(tileX, first - 1)) {
    --first;
  }

  while (matches(tileX, last + 1)) {
    ++last;
  }

  // Align neighboring columns at both ends of the vertical run. A wall
  // face also blends into a taller wall or roof behind the entire span.
  const auto joins = [&](int column) {
    if (matches(column, tileY) && matches(column, first) && matches(column, last) && !matches(column, first - 1) && !matches(column, last + 1)) {
      return true;
    }

    if (!TileHelper::isWallSideTile(tileId)) {
      return false;
    }

    const std::array rows{first - 1, first, tileY, last, last + 1};
    return std::ranges::all_of(rows, [&](int row) {
      return TileHelper::isWallOrRoofTile(read(column, row, layer));
    });
  };

  // A change above or below can also change the height of the run, so
  // both horizontal joins must be reconsidered even for a vertical edit.
  unsigned direction = static_cast<unsigned>(TileHelper::wallShapeToDir(TileHelper::getAutoTileShape(tileId))) & ~(flags | 0x10U | 0x40U);
  if (!joins(tileX - 1)) {
    direction |= 0x10U;
  }

  if (!joins(tileX + 1)) {
    direction |= 0x40U;
  }

  direction |= directionBit(tileX, tileY - 1, tileId, layer, flags & 0x20U, true);
  direction |= directionBit(tileX, tileY + 1, tileId, layer, flags & 0x80U, true);
  return TileHelper::makeAutoTileId(TileHelper::getAutoTileKind(tileId), TileHelper::wallDirToShape(static_cast<int>(direction)));
}

int AutotileUpdater::waterfallTypeTile(const int tileX, const int tileY, const int layer, const unsigned flags, const int tileId) const {
  const auto kind = TileHelper::getAutoTileKind(tileId);
  const auto shape = TileHelper::getAutoTileShape(tileId);
  const auto dir = static_cast<unsigned>(TileHelper::waterfallShapeToDir(shape));
  const auto left = directionBit(tileX - 1, tileY, tileId, layer, flags & 0x10U, false);
  const auto right = directionBit(tileX + 1, tileY, tileId, layer, flags & 0x40U, false);
  return TileHelper::makeAutoTileId(kind, TileHelper::waterfallDirToShape(static_cast<int>(left | right | (dir & ~flags))));
}

unsigned AutotileUpdater::directionBit(int nextX, int nextY, int tileId, int layer, unsigned flags, bool edgeIsBorder) const {
  if (flags == 0) {
    return 0;
  }

  const int neighbor = read(nextX, nextY, layer);
  if (neighbor < 0) {
    return edgeIsBorder ? flags : 0;
  }

  return TileHelper::shouldCreateBorder(tileId, neighbor) ? flags : 0;
}
