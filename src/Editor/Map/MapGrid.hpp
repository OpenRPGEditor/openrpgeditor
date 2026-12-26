#ifndef ORE_EDITOR_MAP_MAP_GRID_HPP
#define ORE_EDITOR_MAP_MAP_GRID_HPP

#include "glacier/core/Image.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace editor {
class MapGrid {
public:
  template <typename Painter>
  void paint(Painter& renderer, glacier::Rect map, glacier::Rect view, float tile) {
    const auto visible = glacier::util::rectClipWith(map, view);
    const float pixel = renderer.pixelSize();
    if (visible.width <= 0 || visible.height <= 0 || !std::isfinite(tile) || tile < 1 || !std::isfinite(pixel) || pixel <= 0) {
      return;
    }

    if (tile != m_tile || pixel != m_pixel) {
      prepare(tile, pixel);
    }

    // Separate passes preserve the darker intersections of the original grid.
    draw(renderer, map.x, map.right(), visible, Axis::Columns, m_columns);
    draw(renderer, map.y, map.bottom(), visible, Axis::Rows, m_rows);
  }

private:
  enum class Axis : std::uint8_t {
    Columns,
    Rows,
  };

  struct Strip {
    glacier::Image image;
    double phase{};
  };

  static constexpr unsigned MAX_TEXELS = 2048;
  static constexpr unsigned CHANNELS = 4;
  static constexpr float OPACITY = .48F;

  void prepare(float tile, float pixel) {
    m_tile = tile;
    m_pixel = pixel;
    // Recover common fractional scales such as 1.75 from the rounded reciprocal.
    constexpr double scaleSteps = 256.0;
    constexpr double tolerance = 0.000001;
    const double scale = 1.0 / static_cast<double>(pixel);
    const double nearest = std::round(scale * scaleSteps) / scaleSteps;
    m_scale = nearest > 0 && std::abs(nearest - scale) < tolerance ? nearest : scale;
    m_pitch = static_cast<double>(tile) * m_scale;
    m_columns = {};
    m_rows = {};

    // Repeat only at a whole physical pixel. Otherwise snap each line
    // independently so fractional DPI never accumulates a positioning error.
    m_count = 1;
    m_length = 2;
    for (unsigned steps = 1; steps <= MAX_TEXELS && steps * m_pitch <= MAX_TEXELS; ++steps) {
      const double span = steps * m_pitch;
      if (span >= 1 && span == std::floor(span)) {
        const auto period = static_cast<unsigned>(span);
        const unsigned repeats = MAX_TEXELS / period;
        m_count = steps * repeats;
        m_length = period * repeats;
        break;
      }
    }
  }

  void rasterize(Strip& strip, Axis axis, double phase) const {
    if (!strip.image.isNull() && strip.phase == phase) {
      return;
    }

    strip.phase = phase;
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(m_length) * CHANNELS);
    for (unsigned line = 0; line < m_count; ++line) {
      const auto position = static_cast<std::size_t>(std::floor(phase + (line * m_pitch)));
      const auto offset = position * CHANNELS;
      pixels.at(offset) = 0x0b;
      pixels.at(offset + 1) = 0x16;
      pixels.at(offset + 2) = 0x22;
      pixels.at(offset + 3) = 0xff;

      // A light edge keeps the boundary readable on dark ground. Both
      // pixels belong to the same strip, including at fractional DPI.
      if (m_pitch >= 4.0 && position + 1 < m_length) {
        pixels.at(offset + 4) = 0xff;
        pixels.at(offset + 5) = 0xff;
        pixels.at(offset + 6) = 0xff;
        pixels.at(offset + 7) = 0xaa;
      }
    }

    const bool columns = axis == Axis::Columns;
    strip.image = glacier::Image::fromRGBA8(columns ? m_length : 1, columns ? 1 : m_length, pixels).withFilter(glacier::render::TextureFilter::Nearest);
  }

  template <typename Painter>
  void draw(Painter& renderer, float origin, float end, glacier::Rect visible, Axis axis, Strip& strip) const {
    const bool columns = axis == Axis::Columns;
    const float low = columns ? visible.x : visible.y;
    const float high = columns ? visible.right() : visible.bottom();
    // Align the first strip with the first visible grid line. Skipping by
    // whole strips can leave a transparent tail in the viewport after a pan.
    const double initial = (static_cast<double>(origin) * m_scale) + m_pitch + .5;
    const double clipped = std::floor(static_cast<double>(low) * m_scale);
    const double skipped = glacier::util::max(0.0, std::ceil((clipped - 1.0 - initial) / m_pitch));
    const double first = initial + (skipped * m_pitch);
    const double span = m_count * m_pitch;
    const double phase = m_count == 1 || m_pitch == std::floor(m_pitch) ? 0.0 : first - std::floor(first);
    const double limit = std::floor((static_cast<double>(end) * m_scale) + .5);
    for (unsigned index = 0;; ++index) {
      const double start = std::floor(first + (index * span));
      if (start >= limit || start >= static_cast<double>(high) * m_scale) {
        break;
      }

      const double left = glacier::util::max(static_cast<double>(low) * m_scale, start);
      const double right = glacier::util::min(static_cast<double>(high) * m_scale, glacier::util::min(limit, start + m_length));
      if (right <= left) {
        continue;
      }

      rasterize(strip, axis, phase);
      const auto offset = static_cast<float>((left - start) / m_length);
      const auto extent = static_cast<float>((right - left) / m_length);
      const auto begin = static_cast<float>(left / m_scale);
      const auto size = static_cast<float>((right - left) / m_scale);
      if (columns) {
        renderer.drawImageRegion({begin, visible.y, size, visible.height}, strip.image, {offset, 0, extent, 1}, OPACITY);
      } else {
        renderer.drawImageRegion({visible.x, begin, visible.width, size}, strip.image, {0, offset, 1, extent}, OPACITY);
      }
    }
  }

  float m_tile{};
  float m_pixel{};
  double m_scale{};
  double m_pitch{};
  unsigned m_count{};
  unsigned m_length{};
  Strip m_columns;
  Strip m_rows;
};
} // namespace editor

#endif
