#include "Database/TileHelper.hpp"
#include "Editor/Map/Tilemap/MapPaintCache.hpp"
#include "Editor/Map/Tilemap/MapTiles.hpp"

#include "glacier/core/Image.hpp"
#include "glacier/render/RenderTypes.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace {
using Pixel = std::array<std::uint8_t, 4>;
constexpr Pixel RED{255, 0, 0, 255};
constexpr Pixel GREEN{0, 255, 0, 255};
constexpr Pixel BLUE{0, 0, 255, 128};

glacier::Image sheet(int width, int height, auto color) {
  std::vector<std::uint8_t> bytes(static_cast<std::size_t>(width) * height * 4);
  for (int row = 0; row < height; ++row) {
    for (int column = 0; column < width; ++column) {
      const Pixel pixel = color(column, row);
      std::ranges::copy(pixel, bytes.begin() + 4 * ((static_cast<std::ptrdiff_t>(row) * width) + column));
    }
  }

  return glacier::Image::fromRGBA8(width, height, bytes);
}

bool matches(const glacier::Image& image, unsigned column, unsigned row, Pixel pixel) {
  return column < image.width() && row < image.height() && std::ranges::equal(image.rgba8().subspan(4UZ * ((static_cast<std::size_t>(row) * image.width()) + column), 4), pixel);
}

bool checkEventOrder() {
  using Key = editor::EventPaintOrder::Key;
  editor::EventPaintOrder order;
  std::array keys{Key{1, 2.F, true, 0}, Key{1, 2.F, false, 1}, Key{0, 3.F, false, 2}};
  const auto keyFor = [&](std::size_t row) {
    return keys.at(row);
  };

  for (int frame = 0; frame < 2; ++frame) {
    if (!std::ranges::equal(order.update(keys.size(), keyFor), std::array{2, 1, 0})) {
      return false;
    }
  }

  keys.front() = Key{1, 1.5F, true, 0};
  if (!std::ranges::equal(order.update(keys.size(), keyFor), std::array{2, 0, 1})) {
    return false;
  }

  keys.back() = Key{2, 0.F, false, 2};
  return std::ranges::equal(order.update(keys.size(), keyFor), std::array{0, 1, 2}) && order.update(0, keyFor).empty() && std::ranges::equal(order.update(2, keyFor), std::array{0, 1});
}

bool checkSources() {
  editor::MapTiles tiles;
  editor::TileSources cache;
  if (cache.resolve(tiles, 1, 0) != nullptr || cache.resolve(tiles, -1, 0) != nullptr || cache.resolve(tiles, TileHelper::TILE_ID_MAX, 0) != nullptr) {
    return false;
  }

  tiles.tileSize = 2;
  tiles.images.fill(sheet(32, 32, [](int, int) {
    return RED;
  }));
  const auto* first = cache.resolve(tiles, 1, 0);
  if (first == nullptr || first->patches != nullptr || first->region.x != .0625F || first != cache.resolve(tiles, 1, 1)) {
    return false;
  }

  constexpr std::array water{0, 4, 8, 4};
  for (std::size_t frame = 0; frame < water.size(); ++frame) {
    const auto* tile = cache.resolve(tiles, TileHelper::TILE_ID_A1, static_cast<int>(frame));
    if (tile == nullptr || tile->patches == nullptr || tile->left != water.at(frame)) {
      return false;
    }
  }

  cache.clear();
  tiles.tileSize = 4;
  const auto* resized = cache.resolve(tiles, 1, 0);
  return resized != nullptr && resized->region.x == .125F;
}

bool checkCoverage() {
  editor::MapTiles tiles;
  editor::MapTileCoverage coverage;
  tiles.tileSize = 2;
  const auto empty = sheet(32, 32, [](int, int) {
    return Pixel{255, 255, 255, 0};
  });
  const auto nearest = empty.withFilter(glacier::render::TextureFilter::Nearest);
  tiles.images.fill(nearest);
  tiles.images.at(6) = empty;

  if (!coverage.update(tiles) || coverage.update(tiles) || coverage.visibleSheet(1) != -1 || coverage.visibleSheet(256) != 6 || coverage.visibleSheet(512) != -1 || coverage.visibleSheet(1023) != -1 ||
      coverage.visibleSheet(1536) != -1 || coverage.visibleSheet(2048) != 0) {
    return false;
  }

  tiles.images.at(5) = sheet(32, 32, [](int column, int row) {
                         return (column == 3 && row == 1) || (column == 16 && row == 0) || (column == 31 && row == 31) ? Pixel{0, 0, 0, 1} : Pixel{};
                       }).withFilter(glacier::render::TextureFilter::Nearest);

  if (!coverage.update(tiles) || coverage.visibleSheet(1) != 5 || coverage.visibleSheet(128) != 5 || coverage.visibleSheet(255) != 5 || coverage.visibleSheet(127) != -1) {
    return false;
  }

  tiles.tileSize = 1;
  if (!coverage.update(tiles) || coverage.visibleSheet(1) != -1) {
    return false;
  }

  tiles.tileSize = 3;
  tiles.images.at(5) = {};
  return coverage.update(tiles) && coverage.visibleSheet(1) == -1 && coverage.visibleSheet(1023) == 8;
}
} // namespace

int main() {
  if (!checkCoverage() || !checkSources() || !checkEventOrder()) {
    return 20;
  }

  editor::MapTiles tiles;
  tiles.tileSize = 4;
  tiles.images.at(5) = sheet(16, 4, [](int column, int) {
    if (column < 8) {
      return RED;
    }

    return column < 12 ? GREEN : BLUE;
  });
  tiles.flags.resize(TileHelper::TILE_ID_MAX);
  const std::array map{1, 2, 0, 0, 0, 0, 3, 0};
  auto image = tiles.thumbnail(2, 1, map);
  if (image.width() != 8 || image.height() != 4 || !matches(image, 0, 0, {127, 0, 128, 255}) || !matches(image, 7, 3, GREEN)) {
    return 1;
  }

  tiles.flags.at(1) = 0x10;
  image = tiles.thumbnail(2, 1, map, 5);
  if (image.width() != 5 || image.height() != 3 || !matches(image, 1, 2, RED) || !matches(image, 2, 0, GREEN)) {
    return 2;
  }

  // Only the low four shadow bits affect the preview. Layer 2 covers shadows;
  // region IDs on layer 5 never cover anything.
  image = tiles.thumbnail(2, 1, std::array{2, 2, 0, 0, 0, 2, 0, 0, 0x4009, 15, 1, 1});
  if (!matches(image, 0, 0, {0, 127, 0, 255}) || !matches(image, 2, 2, {0, 127, 0, 255}) || !matches(image, 3, 0, GREEN) || !matches(image, 6, 0, GREEN)) {
    return 3;
  }

  image = tiles.thumbnail(1, 1, std::array{0, 3, 0, 0, 0});
  if (!matches(image, 1, 1, BLUE)) {
    return 4;
  }

  image = tiles.thumbnail(1, 1, std::array{256, -1, 65535, 0});
  if (!matches(image, 0, 0, {})) {
    return 5;
  }

  // A coordinate-colored sheet exposes the selected four autotile patches.
  tiles.images.at(0) = tiles.images.at(1) = sheet(8, 12, [](int column, int row) {
    return Pixel{static_cast<std::uint8_t>(column), static_cast<std::uint8_t>(row), 0, 255};
  });
  image = tiles.thumbnail(1, 1, std::array{TileHelper::TILE_ID_A1, 0, 0, 0});
  if (!matches(image, 0, 0, {4, 8, 0, 255}) || !matches(image, 2, 0, {2, 8, 0, 255}) || !matches(image, 0, 2, {4, 6, 0, 255}) || !matches(image, 2, 2, {2, 6, 0, 255})) {
    return 6;
  }

  constexpr int table = TileHelper::TILE_ID_A2 + 28;
  tiles.flags.at(table) = 0x80;
  image = tiles.thumbnail(1, 2, std::array{0, 0, table, 0, 0, 0, 0, 0});
  if (!matches(image, 0, 2, {4, 6, 0, 255}) || !matches(image, 0, 3, {4, 10, 0, 255}) || !matches(image, 0, 4, {4, 11, 0, 255}) || !matches(image, 0, 5, {})) {
    return 7;
  }

  if (!tiles.thumbnail(0, 1, map).isNull() || !tiles.thumbnail(2, 2, map).isNull() || !tiles.thumbnail(1, 1, map, 0).isNull() ||
      !tiles.thumbnail(std::numeric_limits<int>::max(), std::numeric_limits<int>::max(), map).isNull()) {
    return 8;
  }

  tiles.tileSize = 48;
  const std::vector<int> wide(256UZ * 4);
  image = tiles.thumbnail(256, 1, wide, 9999);
  if (image.width() != 4096 || image.height() != 16) {
    return 9;
  }

  image = tiles.thumbnail(1, 256, wide, 8);
  if (image.width() != 1 || image.height() != 8) {
    return 10;
  }

  return 0;
}
