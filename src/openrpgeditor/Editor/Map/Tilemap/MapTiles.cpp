#include "MapTiles.hpp"
#include "Database/TileHelper.hpp"
#include <cmath>

namespace editor {
using namespace glacier;
namespace {
constexpr std::array<std::array<std::array<int, 2>, 4>, 48> FloorAutoTileTable{{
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

constexpr std::array<std::array<std::array<int, 2>, 4>, 48> WallAutoTileTable{{{{{2, 2}, {1, 2}, {2, 1}, {1, 1}}},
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

constexpr std::array<std::array<std::array<int, 2>, 4>, 48> WaterfallAutoTileTable{{
    {{{2, 0}, {1, 0}, {2, 1}, {1, 1}}},
    {{{0, 0}, {1, 0}, {0, 1}, {1, 1}}},
    {{{2, 0}, {3, 0}, {2, 1}, {3, 1}}},
    {{{0, 0}, {3, 0}, {0, 1}, {3, 1}}},
}};
} // namespace

void MapTiles::paint(render::Renderer& painter, Rect rect, int tileId, int frame) const {
  if (!TileHelper::isVisibleTile(tileId)) {
    return;
  }
  auto draw = [&](int index, Rect dest, float x, float y, float size) {
    if (index >= int(images.size()) || images[index].isNull()) {
      return;
    }
    const auto& image = images[index];
    const float w = float(tileSize) / image.width(), h = float(tileSize) / image.height();
    painter.drawImageRegion(dest, image, {x * w, y * h, size * w, size * h});
  };
  if (!TileHelper::isAutoTile(tileId)) {
    draw(TileHelper::isTileA5(tileId) ? 4 : 5 + tileId / 256, rect, (tileId / 128 % 2) * 8 + tileId % 8, tileId / 8 % 16, 1);
    return;
  }
  const auto* autoTileTable = &FloorAutoTileTable;
  const int kind = TileHelper::getAutoTileKind(tileId);
  const int shape = TileHelper::getAutoTileShape(tileId);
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
        autoTileTable = &WaterfallAutoTileTable;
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
    autoTileTable = &WallAutoTileTable;
  } else if (TileHelper::isTileA4(tileId)) {
    setNumber = 3;
    bx = tx * 2;
    by = floor((ty - 10) * 2.5 + (fmod(ty, 2) == 1 ? 0.5f : 0));
    if (fmod(ty, 2) == 1) {
      autoTileTable = &WallAutoTileTable;
    }
  }

  static constexpr std::array water{0, 1, 2, 1};
  bx += animX * water[frame % 4];
  by += animY * (frame % 3);
  for (int i = 0; i < 4; ++i) {
    const auto [x, y] = (*autoTileTable)[shape][i];
    Rect dest{rect.x + (i % 2) * rect.width / 2, rect.y + (i / 2) * rect.height / 2, rect.width / 2, rect.height / 2};
    draw(setNumber, dest, bx + x * .5f, by + y * .5f, .5f);
  }
}
} // namespace editor
