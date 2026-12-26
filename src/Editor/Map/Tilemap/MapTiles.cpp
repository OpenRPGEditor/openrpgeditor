#include "MapTiles.hpp"
#include "Database/TileHelper.hpp"
#include "Editor/Map/EventGlow.hpp"
#include <cmath>

namespace editor {
namespace {
constexpr std::array<std::array<std::array<int, 2>, 4>, 48> FLOOR_AUTO_TILE_TABLE{{
    {{{2, 4}, {1, 4}, {2, 3}, {1, 3}}}, {{{2, 0}, {1, 4}, {2, 3}, {1, 3}}}, {{{2, 4}, {3, 0}, {2, 3}, {1, 3}}}, {{{2, 0}, {3, 0}, {2, 3}, {1, 3}}}, {{{2, 4}, {1, 4}, {2, 3}, {3, 1}}},
    {{{2, 0}, {1, 4}, {2, 3}, {3, 1}}}, {{{2, 4}, {3, 0}, {2, 3}, {3, 1}}}, {{{2, 0}, {3, 0}, {2, 3}, {3, 1}}}, {{{2, 4}, {1, 4}, {2, 1}, {1, 3}}}, {{{2, 0}, {1, 4}, {2, 1}, {1, 3}}},
    {{{2, 4}, {3, 0}, {2, 1}, {1, 3}}}, {{{2, 0}, {3, 0}, {2, 1}, {1, 3}}}, {{{2, 4}, {1, 4}, {2, 1}, {3, 1}}}, {{{2, 0}, {1, 4}, {2, 1}, {3, 1}}}, {{{2, 4}, {3, 0}, {2, 1}, {3, 1}}},
    {{{2, 0}, {3, 0}, {2, 1}, {3, 1}}}, {{{0, 4}, {1, 4}, {0, 3}, {1, 3}}}, {{{0, 4}, {3, 0}, {0, 3}, {1, 3}}}, {{{0, 4}, {1, 4}, {0, 3}, {3, 1}}}, {{{0, 4}, {3, 0}, {0, 3}, {3, 1}}},
    {{{2, 2}, {1, 2}, {2, 3}, {1, 3}}}, {{{2, 2}, {1, 2}, {2, 3}, {3, 1}}}, {{{2, 2}, {1, 2}, {2, 1}, {1, 3}}}, {{{2, 2}, {1, 2}, {2, 1}, {3, 1}}}, {{{2, 4}, {3, 4}, {2, 3}, {3, 3}}},
    {{{2, 4}, {3, 4}, {2, 1}, {3, 3}}}, {{{2, 0}, {3, 4}, {2, 3}, {3, 3}}}, {{{2, 0}, {3, 4}, {2, 1}, {3, 3}}}, {{{2, 4}, {1, 4}, {2, 5}, {1, 5}}}, {{{2, 0}, {1, 4}, {2, 5}, {1, 5}}},
    {{{2, 4}, {3, 0}, {2, 5}, {1, 5}}}, {{{2, 0}, {3, 0}, {2, 5}, {1, 5}}}, {{{0, 4}, {3, 4}, {0, 3}, {3, 3}}}, {{{2, 2}, {1, 2}, {2, 5}, {1, 5}}}, {{{0, 2}, {1, 2}, {0, 3}, {1, 3}}},
    {{{0, 2}, {1, 2}, {0, 3}, {3, 1}}}, {{{2, 2}, {3, 2}, {2, 3}, {3, 3}}}, {{{2, 2}, {3, 2}, {2, 1}, {3, 3}}}, {{{2, 4}, {3, 4}, {2, 5}, {3, 5}}}, {{{2, 0}, {3, 4}, {2, 5}, {3, 5}}},
    {{{0, 4}, {1, 4}, {0, 5}, {1, 5}}}, {{{0, 4}, {3, 0}, {0, 5}, {1, 5}}}, {{{0, 2}, {3, 2}, {0, 3}, {3, 3}}}, {{{0, 2}, {1, 2}, {0, 5}, {1, 5}}}, {{{0, 4}, {3, 4}, {0, 5}, {3, 5}}},
    {{{2, 2}, {3, 2}, {2, 5}, {3, 5}}}, {{{0, 2}, {3, 2}, {0, 5}, {3, 5}}}, {{{0, 0}, {1, 0}, {0, 1}, {1, 1}}},
}};

constexpr std::array<std::array<std::array<int, 2>, 4>, 48> WALL_AUTO_TILE_TABLE{{{{{2, 2}, {1, 2}, {2, 1}, {1, 1}}},
                                                                                  {{{0, 2}, {1, 2}, {0, 1}, {1, 1}}},
                                                                                  {{{2, 0}, {1, 0}, {2, 1}, {1, 1}}},
                                                                                  {{{0, 0}, {1, 0}, {0, 1}, {1, 1}}},
                                                                                  {{{2, 2}, {3, 2}, {2, 1}, {3, 1}}},
                                                                                  {{{0, 2}, {3, 2}, {0, 1}, {3, 1}}},
                                                                                  {{{2, 0}, {3, 0}, {2, 1}, {3, 1}}},
                                                                                  {{{0, 0}, {3, 0}, {0, 1}, {3, 1}}},
                                                                                  {{{2, 2}, {1, 2}, {2, 3}, {1, 3}}},
                                                                                  {{{0, 2}, {1, 2}, {0, 3}, {1, 3}}},
                                                                                  {{{2, 0}, {1, 0}, {2, 3}, {1, 3}}},
                                                                                  {{{0, 0}, {1, 0}, {0, 3}, {1, 3}}},
                                                                                  {{{2, 2}, {3, 2}, {2, 3}, {3, 3}}},
                                                                                  {{{0, 2}, {3, 2}, {0, 3}, {3, 3}}},
                                                                                  {{{2, 0}, {3, 0}, {2, 3}, {3, 3}}},
                                                                                  {{{0, 0}, {3, 0}, {0, 3}, {3, 3}}}}};

constexpr std::array<std::array<std::array<int, 2>, 4>, 48> WATERFALL_AUTO_TILE_TABLE{{
    {{{2, 0}, {1, 0}, {2, 1}, {1, 1}}},
    {{{0, 0}, {1, 0}, {0, 1}, {1, 1}}},
    {{{2, 0}, {3, 0}, {2, 1}, {3, 1}}},
    {{{0, 0}, {3, 0}, {0, 1}, {3, 1}}},
}};
} // namespace

int MapTiles::sheet(int id) {
  if (!TileHelper::isVisibleTile(id)) {
    return -1;
  }

  if (!TileHelper::isAutoTile(id)) {
    return TileHelper::isTileA5(id) ? 4 : 5 + id / 256;
  }

  if (TileHelper::isTileA1(id)) {
    return 0;
  }

  if (TileHelper::isTileA2(id)) {
    return 1;
  }

  if (TileHelper::isTileA3(id)) {
    return 2;
  }

  return 3;
}

bool MapTiles::isUpper(int id) const {
  return id > 0 && size_t(id) < flags.size() && (flags[id] & 0x10);
}

bool MapTiles::isTable(int id) const {
  return TileHelper::isTileA2(id) && size_t(id) < flags.size() && (flags[id] & 0x80);
}

void MapTiles::paintTableEdge(glacier::render::Renderer& painter, glacier::Rect rect, int above, int base, int overlay) const {
  const auto& image = images[1];
  if (!isTable(above) || isTable(overlay) || TileHelper::isShadowingTile(base) || image.isNull()) {
    return;
  }

  const int kind = TileHelper::getAutoTileKind(above);
  const auto& shape = FLOOR_AUTO_TILE_TABLE[TileHelper::getAutoTileShape(above)];
  const float w = float(tileSize) / image.width();
  const float h = float(tileSize) / image.height();
  for (int side = 0; side < 2; ++side) {
    const auto [x, y] = shape[side + 2];
    const float column = (kind % 8) * 2 + x * .5f;
    const float row = (kind / 8 - 2) * 3 + y * .5f + .25f;
    painter.drawImageRegion({rect.x + side * rect.width * .5f, rect.y, rect.width * .5f, rect.height * .25f}, image, {column * w, row * h, .5f * w, .25f * h});
  }
}

void MapTiles::paint(glacier::render::Renderer& painter, glacier::Rect rect, int tileId, int frame, float glow, float opacity) const {
  if (!TileHelper::isVisibleTile(tileId)) {
    return;
  }

  auto draw = [&](int index, glacier::Rect dest, float x, float y, float size, float height = 0.f) {
    if (index >= int(images.size()) || images[index].isNull()) {
      return;
    }

    const auto& image = images[index];
    const float w = float(tileSize) / image.width();
    const float h = float(tileSize) / image.height();
    paintEventImage(painter, glow, dest, image, {.x = x * w, .y = y * h, .width = size * w, .height = (height > 0 ? height : size) * h}, opacity);
  };

  if (!TileHelper::isAutoTile(tileId)) {
    draw(TileHelper::isTileA5(tileId) ? 4 : 5 + tileId / 256, rect, (tileId / 128 % 2) * 8 + tileId % 8, tileId / 8 % 16, 1);
    return;
  }

  const auto* autoTileTable = &FLOOR_AUTO_TILE_TABLE;
  const int kind = TileHelper::getAutoTileKind(tileId);
  const float tx = kind % 8;
  const float ty = floor(kind / 8);
  float bx = 0;
  float by = 0;
  int setNumber = 0;
  float animX = 0;
  float animY = 0;

  if (TileHelper::isTileA1(tileId)) {
    setNumber = 0;
    if (kind == 0) {
      animX = 2;
      bx = 0;
    } else if (kind == 1) {
      animX = 2;
      by = 3;
    } else if (kind == 2) {
      bx = 6;
      by = 0;
    } else if (kind == 3) {
      bx = 6;
      by = 3;
    } else {
      bx = floor(tx / 4) * 8;
      by = ty * 6 + fmod(floor(tx / 2), 2) * 3;
      if ((kind % 2) == 0) {
        animX = 2;
      } else {
        bx += 6;
        autoTileTable = &WATERFALL_AUTO_TILE_TABLE;
        animY = 1;
      }
    }
  } else if (TileHelper::isTileA2(tileId)) {
    setNumber = 1;
    bx = tx * 2;
    by = (ty - 2) * 3;
  } else if (TileHelper::isTileA3(tileId)) {
    setNumber = 2;
    bx = tx * 2;
    by = (ty - 6) * 2;
    autoTileTable = &WALL_AUTO_TILE_TABLE;
  } else if (TileHelper::isTileA4(tileId)) {
    setNumber = 3;
    bx = tx * 2;
    by = floor((ty - 10) * 2.5 + (fmod(ty, 2) == 1 ? 0.5f : 0));
    if (fmod(ty, 2) == 1) {
      autoTileTable = &WALL_AUTO_TILE_TABLE;
    }
  }

  static constexpr std::array water{0, 1, 2, 1};
  bx += animX * water[frame % 4];
  by += animY * (frame % 3);
  const int shape = TileHelper::getAutoTileShape(tileId);
  // The native shader selects one of the four source patches per fragment.
  // Raised tables composite two samples, so keep those on the layered path.
  if (glow == 0.F && tileSize % 2 == 0 && !isTable(tileId) &&
      painter.drawAtlasPatches(rect, images.at(setNumber), static_cast<int>(bx * static_cast<float>(tileSize)), static_cast<int>(by * static_cast<float>(tileSize)), tileSize / 2,
                               autoTileTable->at(shape))) {
    return;
  }

  for (int i = 0; i < 4; ++i) {
    const auto [x, y] = (*autoTileTable)[shape][i];
    glacier::Rect dest{rect.x + (i % 2) * rect.width / 2, rect.y + (i / 2) * rect.height / 2, rect.width / 2, rect.height / 2};
    if (isTable(tileId) && (y == 1 || y == 5)) {
      // A table keeps the floor underneath its raised lip.
      const int floorX = y == 1 ? (4 - x) % 4 : x;
      draw(setNumber, dest, bx + floorX * .5f, by + 1.5f, .5f);
      dest.height *= .5f;
      dest.y += dest.height;
      draw(setNumber, dest, bx + x * .5f, by + y * .5f, .5f, .25f);
    } else {
      draw(setNumber, dest, bx + x * .5f, by + y * .5f, .5f);
    }
  }
}
} // namespace editor
