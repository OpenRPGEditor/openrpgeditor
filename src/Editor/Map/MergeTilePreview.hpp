#ifndef ORE_MERGE_TILE_PREVIEW_HPP
#define ORE_MERGE_TILE_PREVIEW_HPP

#include "Editor/Map/Tilemap/MapTiles.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <utility>
#include <vector>

namespace editor {
class MergeTilePreview {
public:
  MergeTilePreview(const MapTiles& tiles, int width, int height, std::vector<int> data)
  : m_width(width)
  , m_height(height)
  , m_data(std::move(data))
  , m_overview(tiles.thumbnail(width, height, m_data, OVERVIEW_SIZE)) {
    if (m_overview.isNull() || m_data.size() / PLANES < static_cast<std::size_t>(width) * height || m_overview.width() >= static_cast<std::size_t>(width) * tiles.tileSize) {
      std::vector<int>().swap(m_data);
    }
  }

  void draw(glacier::render::Renderer& renderer, const MapTiles& tiles, glacier::Rect map, glacier::Rect viewport, float scale, float opacity) {
    if (m_data.empty() || map.width <= static_cast<float>(m_overview.width())) {
      m_detail = {};
      renderer.drawImage(map, m_overview, opacity);
      return;
    }

    // Keep the original layer order and the preceding row for table lips.
    // A small gutter avoids rasterizing again on every one-tile nudge.
    const int left = glacier::util::max(0, static_cast<int>(std::floor((viewport.x - map.x) / scale)));
    const int top = glacier::util::max(0, static_cast<int>(std::floor((viewport.y - map.y) / scale)));
    const int right = glacier::util::min(m_width, static_cast<int>(std::ceil((viewport.right() - map.x) / scale)));
    const int bottom = glacier::util::min(m_height, static_cast<int>(std::ceil((viewport.bottom() - map.y) / scale)));
    const int pixels = glacier::util::min(tiles.tileSize, static_cast<int>(std::ceil(scale)));
    if (m_detail.isNull() || left < m_left || top < m_top || right > m_right || bottom > m_bottom || pixels > m_pixels) {
      m_left = glacier::util::max(0, left - GUTTER);
      m_top = glacier::util::max(0, top - GUTTER);
      m_right = glacier::util::min(m_width, right + GUTTER);
      m_bottom = glacier::util::min(m_height, bottom + GUTTER);
      m_pixels = pixels;
      rasterize(tiles);
    }

    const glacier::Rect visible{
        .x = map.x + (static_cast<float>(m_left) * scale),
        .y = map.y + (static_cast<float>(m_top) * scale),
        .width = static_cast<float>(m_right - m_left) * scale,
        .height = static_cast<float>(m_bottom - m_top) * scale,
    };
    const float offset = m_top > 0 ? 1.F / static_cast<float>(m_bottom - m_top + 1) : 0.F;
    renderer.drawImageRegion(visible, m_detail, {.x = 0, .y = offset, .width = 1, .height = 1 - offset}, opacity);
  }

private:
  static constexpr int OVERVIEW_SIZE = 512;
  static constexpr int GUTTER = 3;
  static constexpr int PLANES = 5;

  void rasterize(const MapTiles& tiles) {
    const int extra = m_top > 0 ? 1 : 0;
    const int width = m_right - m_left;
    const int height = m_bottom - m_top + extra;
    std::vector<int> crop;
    crop.reserve(static_cast<std::size_t>(width) * height * PLANES);
    for (int plane = 0; plane < PLANES; ++plane) {
      for (int row = m_top - extra; row < m_bottom; ++row) {
        const int start = (((plane * m_height) + row) * m_width) + m_left;
        std::copy_n(m_data.begin() + start, width, std::back_inserter(crop));
      }
    }

    m_detail = tiles.thumbnail(width, height, crop, glacier::util::max(width, height) * m_pixels);
  }

  int m_width{}, m_height{};
  std::vector<int> m_data;
  glacier::Image m_overview;
  glacier::Image m_detail;
  int m_left{}, m_top{}, m_right{}, m_bottom{}, m_pixels{};
};
} // namespace editor

#endif
