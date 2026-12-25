#include "Database/AutotileUpdater.hpp"

#include "Database/Map.hpp"
#include "Database/TileHelper.hpp"

int AutotileUpdater::read(const int x, const int y, const int layer) const {
  return m_map.tileAt(x, y, layer);
}

void AutotileUpdater::write(const int x, const int y, const int layer, const int tileId) {
  m_map.setTileAt(tileId, x, y, layer);
  if (m_changed) {
    m_changed(x, y);
  }
}

bool AutotileUpdater::isValid(const int x, const int y) const {
  return x >= 0 && y >= 0 && x < m_map.width() && y < m_map.height();
}

void AutotileUpdater::updateAll() {
  updateInRect(0, 0, m_map.width(), m_map.height(), 0);
  updateInRect(0, 0, m_map.width(), m_map.height(), 1);
}

void AutotileUpdater::updateInRect(const int left, const int top, const int width, const int height, const int layer) {
  for (int row = 0; row < height; ++row) {
    for (int column = 0; column < width; ++column) {
      int flags = 0x10 | 0x08 | 0x01;
      if (column != width) {
        flags = (column == 0 ? 0x40 | 0x04 | 0x02 : 0xFF);
      }

      if (row == height) {
        flags &= 0x20 | 0x02 | 0x01;
      } else if (row == 0) {
        flags &= 0x80 | 0x08 | 0x04;
      }

      if (!isValid(left + column, top + row)) {
        break;
      }

      update(left + column, top + row, layer, flags);
    }
  }
}

void AutotileUpdater::update(const int x, const int y, const int layer, const int flags) {
  if (!isValid(x, y)) {
    return;
  }

  auto tileId = read(x, y, layer);
  if (TileHelper::isFloorTypeAutotile(tileId)) {
    tileId = floorTypeTile(x, y, layer, flags);
  } else if (TileHelper::isWallTypeAutotile(tileId)) {
    tileId = wallTypeTile(x, y, layer, flags);
  } else if (TileHelper::isWaterfallTile(tileId)) {
    tileId = waterfallTypeTile(x, y, layer, flags);
  }

  write(x, y, layer, tileId);

  if (layer == 0 && (flags & (0x10 | 0x08 | 0x01))) {
    updateShadow(x, y);
  }
}

void AutotileUpdater::updateAround(const int x, const int y, const int layer) {
  update(x, y, layer, 0xFF);
  update(x, y - 1, layer, 0x80 | 0x08 | 0x04);
  update(x - 1, y, layer, 0x40 | 0x04 | 0x02);
  update(x, y + 1, layer, 0x20 | 0x02 | 0x01);
  update(x + 1, y, layer, 0x10 | 0x08 | 0x01);
  update(x + 1, y - 1, layer, 0x08);
  update(x - 1, y - 1, layer, 0x04);
  update(x - 1, y + 1, layer, 0x02);
  update(x + 1, y + 1, layer, 0x01);
}

void AutotileUpdater::updateShadow(const int x, const int y) {
  const int tileId = (TileHelper::isGroundTile(read(x, y, 0)) && TileHelper::isShadowingTile(read(x - 1, y, 0)) && TileHelper::isShadowingTile(read(x - 1, y - 1, 0))) ? 5 : 0;
  write(x, y, 4, tileId);
}

int AutotileUpdater::floorTypeTile(const int x, const int y, const int layer, const int flags) const {
  const auto tileId = read(x, y, layer);
  const auto kind = TileHelper::getAutoTileKind(tileId);
  const auto shape = TileHelper::getAutoTileShape(tileId);
  const auto dir = TileHelper::floorShapeToDir(shape);
  const auto leftTop = directionBit(x - 1, y - 1, tileId, layer, flags & 0x01, false);
  const auto rightTop = directionBit(x + 1, y - 1, tileId, layer, flags & 0x02, false);
  const auto rightBottom = directionBit(x + 1, y + 1, tileId, layer, flags & 0x04, false);
  const auto leftBottom = directionBit(x - 1, y + 1, tileId, layer, flags & 0x08, false);
  const auto leftMiddle = directionBit(x - 1, y, tileId, layer, flags & 0x10, false);
  const auto topMiddle = directionBit(x, y - 1, tileId, layer, flags & 0x20, false);
  const auto rightMiddle = directionBit(x + 1, y, tileId, layer, flags & 0x40, false);
  const auto bottomMiddle = directionBit(x, y + 1, tileId, layer, flags & 0x80, false);
  const auto newShape = TileHelper::floorDirToShape(rightBottom | rightTop | leftTop | leftBottom | leftMiddle | topMiddle | rightMiddle | bottomMiddle | (dir & ~flags));

  return TileHelper::makeAutoTileId(kind, newShape);
}

int AutotileUpdater::wallTypeTile(const int x, const int y, const int layer, const int flags) const {
  const int tileId = read(x, y, layer);
  const int autotileKind = TileHelper::getAutoTileKind(tileId);
  const int autotileShape = TileHelper::getAutoTileShape(tileId);
  const int direction = TileHelper::wallShapeToDir(autotileShape);

  int tmpYStart = y;
  while (TileHelper::isSameKindTile(read(x, tmpYStart--, layer), tileId))
    ;

  int tmpYEnd = y;
  while (TileHelper::isSameKindTile(read(x, tmpYEnd++, layer), tileId))
    ;

  bool hasSameKindLeft = false;
  bool hasSameKindRight = false;

  if (TileHelper::isSameKindTile(read(x - 1, y, layer), tileId)) {
    hasSameKindLeft = !TileHelper::isSameKindTile(read(x - 1, tmpYStart, layer), tileId) || !TileHelper::isSameKindTile(read(x - 1, tmpYEnd, layer), tileId);
  }

  if (TileHelper::isSameKindTile(read(x + 1, y, layer), tileId)) {
    hasSameKindRight = !TileHelper::isSameKindTile(read(x + 1, tmpYStart, layer), tileId) || !TileHelper::isSameKindTile(read(x + 1, tmpYEnd, layer), tileId);
  }

  if (TileHelper::isWallSideTile(tileId)) {
    if (!hasSameKindLeft) {
      hasSameKindLeft =
          !TileHelper::isWallOrRoofTile(read(x - 1, y, layer)) || !TileHelper::isWallOrRoofTile(read(x - 1, tmpYStart, layer)) || !TileHelper::isWallOrRoofTile(read(x - 1, tmpYEnd, layer));
    }

    if (!hasSameKindRight) {
      hasSameKindRight =
          !TileHelper::isWallOrRoofTile(read(x + 1, y, layer)) || !TileHelper::isWallOrRoofTile(read(x + 1, tmpYStart, layer)) || !TileHelper::isWallOrRoofTile(read(x + 1, tmpYEnd, layer));
    }
  }

  int updatedDirection = (direction & ~flags) & ~0x10;
  if (!hasSameKindLeft) {
    updatedDirection = (direction & ~flags) | 0x10;
  }

  updatedDirection &= ~0x40;
  if (!hasSameKindRight) {
    updatedDirection |= 0x40;
  }

  const int northDirectionBit = directionBit(x, y - 1, tileId, layer, flags & 0x20, true);
  const int southDirectionBit = directionBit(x, y + 1, tileId, layer, flags & 0x80, true);

  const int shape = TileHelper::wallDirToShape(southDirectionBit | northDirectionBit | updatedDirection);
  return TileHelper::makeAutoTileId(autotileKind, shape);
}

int AutotileUpdater::waterfallTypeTile(const int x, const int y, const int layer, const int flags) const {
  const auto tileId = read(x, y, layer);
  const auto kind = TileHelper::getAutoTileKind(tileId);
  const auto shape = TileHelper::getAutoTileShape(tileId);
  const auto dir = TileHelper::waterfallShapeToDir(shape);
  const auto left = directionBit(x - 1, y, tileId, layer, flags & 0x10, false);
  const auto right = directionBit(x + 1, y, tileId, layer, flags & 0x40, false);
  return TileHelper::makeAutoTileId(kind, TileHelper::waterfallDirToShape(left | right | (dir & ~flags)));
}

int AutotileUpdater::directionBit(const int nextX, const int nextY, const int tileId, const int layer, const int flags, const bool skipBorder) const {
  int ret = 0;
  if (flags) {
    const auto nextTileId = read(nextX, nextY, layer);
    if (nextTileId < 0) {
      return 0;
    }

    ret = flags;
    if (!skipBorder) {
      ret = 0;
      if (TileHelper::shouldCreateBorder(tileId, nextTileId)) {
        ret = flags;
      }
    }
  }

  return ret;
}
