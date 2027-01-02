#include "Editor/Map/Tilemap/MapTiles.hpp"
#include "Database/TileHelper.hpp"
#include "Editor/Map/EventGlow.hpp"
#include "Editor/Map/Tilemap/MapPaintCache.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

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

constexpr int tileColumn(int id) {
  return ((id / 128 % 2) * 8) + (id % 8);
}

constexpr int tileRow(int id) {
  return id / 8 % 16;
}

bool hasPixels(const glacier::Image& image, int id, unsigned size) {
  const auto column = static_cast<unsigned>(tileColumn(id));
  const auto row = static_cast<unsigned>(tileRow(id));
  const auto pixels = image.rgba8();
  // Incomplete source cells may sample a clamped edge.
  if (column >= image.width() / size || row >= image.height() / size || pixels.size() / 4 / image.width() < image.height()) {
    return true;
  }

  for (unsigned offsetY = 0; offsetY < size; ++offsetY) {
    const auto start = ((static_cast<std::size_t>((row * size) + offsetY) * image.width()) + (static_cast<std::size_t>(column) * size)) * 4;
    for (std::size_t offsetX = 0; offsetX < size; ++offsetX) {
      if (pixels.subspan(start + (offsetX * 4) + 3, 1).front() != 0) {
        return true;
      }
    }
  }

  return false;
}
} // namespace

bool MapTileCoverage::update(const MapTiles& tiles) {
  if (m_tileSize == tiles.tileSize && m_images == tiles.images) {
    return false;
  }

  m_images = tiles.images;
  m_tileSize = tiles.tileSize;
  m_coverage = {};
  return true;
}

int MapTileCoverage::visibleSheet(int id) {
  const int sheet = MapTiles::sheet(id);
  const auto index = static_cast<std::size_t>(sheet);
  if (index >= m_images.size() || m_tileSize <= 0 || m_images.at(index).isNull()) {
    return -1;
  }

  const auto& image = m_images.at(index);
  // Animation, effects and filtering can bring in pixels from outside the cell.
  if (index < 4 || image.effect() || image.isScalable() || image.filter() != glacier::render::TextureFilter::Nearest) {
    return sheet;
  }

  auto& cache = m_coverage.at(index - 4);
  const auto cell = static_cast<std::size_t>(id % 256);
  if (!cache.known.test(cell)) {
    cache.visible.set(cell, hasPixels(image, id, static_cast<unsigned>(m_tileSize)));
    cache.known.set(cell);
  }

  return cache.visible.test(cell) ? sheet : -1;
}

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

namespace {
using glacier::Image;
using glacier::Rect;
namespace render = glacier::render;

constexpr float halfTile(int index) {
  return static_cast<float>(index) * .5F;
}

Rect quadrant(Rect rect, unsigned quarter) {
  const auto width = rect.width * .5F;
  const auto height = rect.height * .5F;
  return {.x = rect.x + ((quarter & 1U) != 0 ? width : 0.F), .y = rect.y + ((quarter & 2U) != 0 ? height : 0.F), .width = width, .height = height};
}

template <typename Painter>
void drawTableEdge(const MapTiles& tiles, Painter& painter, Rect rect, int above, int base, int overlay, float opacity = 1.F) {
  const auto& image = tiles.images.at(1);

  if (!tiles.isTable(above) || tiles.isTable(overlay) || TileHelper::isShadowingTile(base) || image.isNull()) {
    return;
  }

  const int kind = TileHelper::getAutoTileKind(above);
  const auto& shape = FLOOR_AUTO_TILE_TABLE.at(TileHelper::getAutoTileShape(above));
  const float tileWidth = static_cast<float>(tiles.tileSize) / static_cast<float>(image.width());
  const float tileHeight = static_cast<float>(tiles.tileSize) / static_cast<float>(image.height());

  for (int side = 0; side < 2; ++side) {
    const auto [column, row] = shape.at(side + 2);
    const float left = halfTile(((kind % 8) * 4) + column);
    const float top = halfTile((((kind / 8) - 2) * 6) + row) + .25F;
    const Rect dest{.x = rect.x + (halfTile(side) * rect.width), .y = rect.y, .width = rect.width * .5F, .height = rect.height * .25F};
    const Rect source{.x = left * tileWidth, .y = top * tileHeight, .width = .5F * tileWidth, .height = .25F * tileHeight};
    if constexpr (std::same_as<Painter, render::Renderer>) {
      paintEventImage(painter, 0.F, dest, image, source, opacity);
    } else {
      painter.drawImageRegion(dest, image, source);
    }
  }
}

struct AutoTile {
  int x;
  int y;
  int sheet;
  const TileSources::Patches* patches;
};

AutoTile autoTile(int tileId, int frame) {
  const auto* autoTileTable = &FLOOR_AUTO_TILE_TABLE;
  const int kind = TileHelper::getAutoTileKind(tileId);
  const int kindX = kind % 8;
  const int kindY = kind / 8;
  int baseX = 0;
  int baseY = 0;
  int setNumber = 0;
  int animX = 0;
  int animY = 0;

  if (TileHelper::isTileA1(tileId)) {
    if (kind == 0) {
      animX = 2;
      baseX = 0;
    } else if (kind == 1) {
      animX = 2;
      baseY = 3;
    } else if (kind == 2) {
      baseX = 6;
      baseY = 0;
    } else if (kind == 3) {
      baseX = 6;
      baseY = 3;
    } else {
      baseX = (kindX / 4) * 8;
      baseY = (kindY * 6) + (((kindX / 2) % 2) * 3);

      if ((kind % 2) == 0) {
        animX = 2;
      } else {
        baseX += 6;
        autoTileTable = &WATERFALL_AUTO_TILE_TABLE;
        animY = 1;
      }
    }
  } else if (TileHelper::isTileA2(tileId)) {
    setNumber = 1;
    baseX = kindX * 2;
    baseY = (kindY - 2) * 3;
  } else if (TileHelper::isTileA3(tileId)) {
    setNumber = 2;
    baseX = kindX * 2;
    baseY = (kindY - 6) * 2;
    autoTileTable = &WALL_AUTO_TILE_TABLE;
  } else if (TileHelper::isTileA4(tileId)) {
    setNumber = 3;
    baseX = kindX * 2;
    baseY = (((kindY - 10) * 5) + (kindY % 2)) / 2;

    if (kindY % 2 == 1) {
      autoTileTable = &WALL_AUTO_TILE_TABLE;
    }
  }

  static constexpr std::array water{0, 1, 2, 1};
  baseX += animX * water.at(std::max(frame, 0) % 4);
  baseY += animY * (std::max(frame, 0) % 3);
  const int shape = TileHelper::getAutoTileShape(tileId);
  return {.x = baseX, .y = baseY, .sheet = setNumber, .patches = &autoTileTable->at(shape)};
}

template <typename Painter>
void drawTile(const MapTiles& tiles, Painter& painter, Rect rect, int tileId, int frame, float glow = 0.F, float opacity = 1.F) {
  if (!TileHelper::isVisibleTile(tileId)) {
    return;
  }

  const auto draw = [&](int index, glacier::Rect dest, float column, float row, float size, float height = 0.F) {
    if (index < 0 || static_cast<std::size_t>(index) >= tiles.images.size() || tiles.images.at(index).isNull()) {
      return;
    }

    const auto& image = tiles.images.at(index);
    const float tileWidth = static_cast<float>(tiles.tileSize) / static_cast<float>(image.width());
    const float tileHeight = static_cast<float>(tiles.tileSize) / static_cast<float>(image.height());
    const Rect source{.x = column * tileWidth, .y = row * tileHeight, .width = size * tileWidth, .height = (height > 0 ? height : size) * tileHeight};

    if constexpr (std::same_as<Painter, render::Renderer>) {
      paintEventImage(painter, glow, dest, image, source, opacity);
    } else {
      painter.drawImageRegion(dest, image, source);
    }
  };

  if (!TileHelper::isAutoTile(tileId)) {
    draw(TileHelper::isTileA5(tileId) ? 4 : 5 + (tileId / 256), rect, tileColumn(tileId), tileRow(tileId), 1);
    return;
  }

  const auto [baseX, baseY, setNumber, patches] = autoTile(tileId, frame);
  // The native shader selects one of the four source patches per fragment.
  // Raised tables composite two samples, so keep those on the layered path.

  if constexpr (std::same_as<Painter, render::Renderer>) {
    if (opacity == 1.F && glow == 0.F && tiles.tileSize % 2 == 0 && !tiles.isTable(tileId) &&
        painter.drawAtlasPatches(rect, tiles.images.at(setNumber), baseX * tiles.tileSize, baseY * tiles.tileSize, tiles.tileSize / 2, *patches)) {
      return;
    }
  }

  for (unsigned quarter = 0; quarter < 4; ++quarter) {
    const auto [column, row] = patches->at(quarter);
    auto dest = quadrant(rect, quarter);

    if (tiles.isTable(tileId) && (row == 1 || row == 5)) {
      // A table keeps the floor underneath its raised lip.
      const int floorX = row == 1 ? (4 - column) % 4 : column;
      draw(setNumber, dest, halfTile((baseX * 2) + floorX), halfTile((baseY * 2) + 3), .5F);
      dest.height *= .5F;
      dest.y += dest.height;
      draw(setNumber, dest, halfTile((baseX * 2) + column), halfTile((baseY * 2) + row), .5F, .25F);
    } else {
      draw(setNumber, dest, halfTile((baseX * 2) + column), halfTile((baseY * 2) + row), .5F);
    }
  }
}

struct ThumbnailPainter {
  int width, height;
  float scaleX, scaleY;
  std::vector<std::uint8_t> pixels;

  static void composite(std::span<std::uint8_t, 4> target, std::span<const std::uint8_t, 4> sample) {
    if (sample[3] == 0) {
      return;
    }

    if (sample[3] == 255 || target[3] == 0) {
      std::ranges::copy(sample, target.begin());
      return;
    }

    // Both the tile sheets and the resulting Image use straight alpha.
    const unsigned foreground = sample[3] * 255U;
    const unsigned background = target[3] * (255U - sample[3]);
    const unsigned opacity = foreground + background;

    for (std::size_t channel = 0; channel < 3; ++channel) {
      target[channel] = static_cast<std::uint8_t>(((sample[channel] * foreground) + (target[channel] * background) + (opacity / 2)) / opacity);
    }

    target[3] = static_cast<std::uint8_t>((opacity + 127) / 255);
  }

  void raster(Rect rect, auto sample) {
    // Half-open pixel-center bounds keep fractional tile and quarter-tile edges seamless.
    const auto edge = [](float value, float scale, int limit) {
      return std::clamp(static_cast<int>(std::ceil((value * scale) - .5F)), 0, limit);
    };

    const int left = edge(rect.x, scaleX, width);
    const int right = edge(rect.right(), scaleX, width);
    const int top = edge(rect.y, scaleY, height);
    const int bottom = edge(rect.bottom(), scaleY, height);

    for (int row = top; row < bottom; ++row) {
      const float vertical = (((static_cast<float>(row) + .5F) / scaleY) - rect.y) / rect.height;

      for (int column = left; column < right; ++column) {
        const float horizontal = (((static_cast<float>(column) + .5F) / scaleX) - rect.x) / rect.width;
        const auto offset = 4 * ((static_cast<std::size_t>(row) * width) + column);
        composite(std::span{pixels}.subspan(offset).first<4>(), sample(horizontal, vertical));
      }
    }
  }

  void drawImageRegion(Rect rect, const Image& image, Rect uv) {
    const auto source = image.rgba8();

    if (source.empty() || uv.x >= 1 || uv.y >= 1) {
      return;
    }

    raster(rect, [&](float horizontal, float vertical) {
      const auto column = static_cast<unsigned>(std::clamp((uv.x + (horizontal * uv.width)) * static_cast<float>(image.width()), 0.F, static_cast<float>(image.width() - 1)));
      const auto row = static_cast<unsigned>(std::clamp((uv.y + (vertical * uv.height)) * static_cast<float>(image.height()), 0.F, static_cast<float>(image.height() - 1)));
      const auto offset = 4 * ((static_cast<std::size_t>(row) * image.width()) + column);
      return source.subspan(offset).first<4>();
    });
  }

  void shadow(Rect rect, int mask) {
    static constexpr std::array<std::uint8_t, 4> shade{0, 0, 0, 128};

    for (unsigned quarter = 0; quarter < 4; ++quarter) {
      if ((static_cast<unsigned>(mask) & (1U << quarter)) != 0) {
        raster(quadrant(rect, quarter), [](float, float) {
          return std::span{shade};
        });
      }
    }
  }
};
} // namespace

const TileSources::Source* TileSources::resolve(const MapTiles& tiles, int id, int frame) {
  if (id <= TileHelper::TILE_ID_B || id >= TileHelper::TILE_ID_MAX) {
    return nullptr;
  }

  // Only A1 has animated water and waterfall cells.
  if (id >= TileHelper::TILE_ID_A2 || id < TileHelper::TILE_ID_A1) {
    frame = 0;
  }

  const auto slot = static_cast<std::size_t>(id);
  if (slot >= m_sources.size()) {
    m_sources.resize(slot + 1);
  }

  auto& source = m_sources.at(slot);
  if (source.sheet >= 0 && source.frame == frame) {
    return &source;
  }

  if (source.sheet < 0) {
    const auto sheet = static_cast<std::size_t>(MapTiles::sheet(id));
    if (sheet >= tiles.images.size() || tiles.images.at(sheet).isNull()) {
      return nullptr;
    }

    source.sheet = static_cast<int>(sheet);
  }

  if (!TileHelper::isAutoTile(id)) {
    const auto& image = tiles.images.at(static_cast<std::size_t>(source.sheet));
    const float width = static_cast<float>(tiles.tileSize) / static_cast<float>(image.width());
    const float height = static_cast<float>(tiles.tileSize) / static_cast<float>(image.height());
    source.region = {.x = static_cast<float>(tileColumn(id)) * width, .y = static_cast<float>(tileRow(id)) * height, .width = width, .height = height};
  } else {
    const auto tile = autoTile(id, frame);
    source.patches = tile.patches;
    source.left = tile.x * tiles.tileSize;
    source.top = tile.y * tiles.tileSize;
  }

  source.frame = frame;
  return &source;
}

void TileSources::paint(render::Renderer& renderer, const MapTiles& tiles, Rect bounds, int id, int frame, float opacity) {
  const auto* source = resolve(tiles, id, frame);
  if (source == nullptr) {
    return;
  }

  const auto& image = tiles.images.at(static_cast<std::size_t>(source->sheet));
  if (source->patches == nullptr) {
    renderer.drawImageRegion(bounds, image, source->region, opacity);
    return;
  }

  if (opacity == 1.F && tiles.tileSize % 2 == 0 && !tiles.isTable(id) && renderer.drawAtlasPatches(bounds, image, source->left, source->top, tiles.tileSize / 2, *source->patches)) {
    return;
  }

  tiles.paint(renderer, bounds, id, frame, 0.F, opacity);
}

void MapTiles::paintTableEdge(glacier::render::Renderer& painter, glacier::Rect rect, int above, int base, int overlay, float opacity) const {
  drawTableEdge(*this, painter, rect, above, base, overlay, opacity);
}

void MapTiles::paint(glacier::render::Renderer& painter, glacier::Rect rect, int tileId, int frame, float glow, float opacity) const {
  drawTile(*this, painter, rect, tileId, frame, glow, opacity);
}

Image MapTiles::thumbnail(int width, int height, std::span<const int> data, int maxSize) const {
  constexpr int maxSide = 4096;

  if (width <= 0 || height <= 0 || tileSize <= 0 || maxSize <= 0 || static_cast<std::uint64_t>(width) * height > data.size() / 4) {
    return {};
  }

  const auto plane = static_cast<std::size_t>(width) * height;
  const bool shadows = data.size() / plane >= 5;
  const std::int64_t longest = std::max(width, height);
  const auto limit = std::min<std::int64_t>({longest * tileSize, maxSize, maxSide});
  const auto scale = [&](int length) {
    return std::max(1, static_cast<int>(((length * limit) + (longest / 2)) / longest));
  };

  const int columns = scale(width);
  const int rows = scale(height);
  ThumbnailPainter painter{
      .width = columns,
      .height = rows,
      .scaleX = static_cast<float>(columns) / static_cast<float>(width),
      .scaleY = static_cast<float>(rows) / static_cast<float>(height),
      .pixels = std::vector<std::uint8_t>(static_cast<std::size_t>(columns) * rows * 4),
  };

  for (int row = 0; row < height; ++row) {
    for (int column = 0; column < width; ++column) {
      const Rect rect{.x = static_cast<float>(column), .y = static_cast<float>(row), .width = 1, .height = 1};
      const auto offset = (static_cast<std::size_t>(row) * width) + column;

      for (const bool upper : {false, true}) {
        for (int layer = 0; layer < 4; ++layer) {
          if (!upper && layer == 2) {
            if (shadows) {
              painter.shadow(rect, data[(4 * plane) + offset]);
            }

            if (row > 0) {
              drawTableEdge(*this, painter, rect, data[plane + offset - width], data[offset], data[plane + offset]);
            }
          }

          const int id = data[(layer * plane) + offset];

          if (id != 0 && isUpper(id) == upper) {
            drawTile(*this, painter, rect, id, 0);
          }
        }
      }
    }
  }

  return Image::fromRGBA8(columns, rows, painter.pixels).withFilter(render::TextureFilter::Nearest);
}
} // namespace editor
