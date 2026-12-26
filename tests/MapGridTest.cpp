#include "Editor/Map/MapGrid.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/RenderTypes.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <source_location>
#include <vector>

namespace {
bool check(bool success, std::source_location location = std::source_location::current()) {
  if (!success) {
    std::cerr << "Grid check failed at line " << location.line() << '\n';
  }

  return success;
}

struct Strip {
  glacier::Rect target;
  glacier::Image texture;
  glacier::Rect source;

  [[nodiscard]] bool covers(float horizontal, float vertical) const {
    if (horizontal < target.x || horizontal >= target.right() || vertical < target.y || vertical >= target.bottom()) {
      return false;
    }

    const float position = texture.height() == 1 ? source.x + (((horizontal - target.x) / target.width) * source.width) : source.y + (((vertical - target.y) / target.height) * source.height);
    const auto texels = texture.rgba8().size() / 4;
    const auto texel = static_cast<std::size_t>(position * static_cast<float>(texels));
    return check(texel < texels) && texture.rgba8().subspan((texel * 4) + 3).front() != 0;
  }
};

struct Capture {
  std::vector<Strip> strips;
  float scale{1.F};

  [[nodiscard]] float pixelSize() const {
    return 1.F / scale;
  }

  void drawImageRegion(glacier::Rect target, const glacier::Image& image, glacier::Rect source, float opacity) {
    if (!check(image.filter() == glacier::render::TextureFilter::Nearest && opacity == .64F && image.rgba8().size() <= 8192)) {
      return;
    }

    strips.emplace_back(target, image, source);
  }

  void drawImageQuad(const std::array<glacier::render::Vertex2D, 4>& corners, const glacier::Image& image, glacier::render::BlendMode blend) {
    const auto& first = corners.front();
    const auto& last = corners.at(2);
    if (!check(blend == glacier::render::BlendMode::Additive && image.filter() == glacier::render::TextureFilter::Nearest && image.rgba8().size() <= 8192)) {
      return;
    }

    const glacier::Rect target{.x = first.position.x, .y = first.position.y, .width = last.position.x - first.position.x, .height = last.position.y - first.position.y};
    const glacier::Rect source{.x = first.uv.x, .y = first.uv.y, .width = last.uv.x - first.uv.x, .height = last.uv.y - first.uv.y};
    strips.emplace_back(target, image, source);
  }

  [[nodiscard]] int hits(float horizontal, float vertical) const {
    int total = 0;
    for (const auto& strip : strips) {
      if (strip.covers(horizontal, vertical)) {
        ++total;
      }
    }

    return total;
  }
};
} // namespace

int main() {
  editor::MapGrid grid;
  Capture first;
  const glacier::Rect bounds{.x = 0, .y = 0, .width = 400, .height = 240};
  grid.paint(first, bounds, bounds, 40);
  if (!check(first.strips.size() == 4)) {
    return 1;
  }

  if (!check(first.hits(0, 0) == 0 && first.hits(400, 240) == 0)) {
    return 1;
  }

  if (!check(first.hits(40.1F, 80.1F) == 2 && first.hits(40.9F, 81.1F) == 2 && first.hits(42.1F, 82.1F) == 0)) {
    return 1;
  }

  Capture panned;
  grid.paint(panned, {.x = -4100, .y = -100, .width = 10800, .height = 4400}, bounds, 40);
  if (!check(panned.strips.size() == 4 && panned.hits(20.1F, 20.1F) == 2)) {
    return 1;
  }

  if (!check(panned.strips.front().target.x == 20.F && panned.strips.back().target.y == 20.F)) {
    return 1;
  }

  if (!check(first.strips.front().texture.rgba8().data() == panned.strips.front().texture.rgba8().data())) {
    return 1;
  }

  Capture empty;
  grid.paint(empty, {.x = 0, .y = 0, .width = 40, .height = 40}, bounds, 40);
  grid.paint(empty, {.x = 600, .y = 0, .width = 80, .height = 80}, bounds, 40);
  if (!check(empty.strips.empty())) {
    return 1;
  }

  Capture fractional;
  fractional.scale = 1.75F;
  grid.paint(fractional, bounds, bounds, 40);
  if (!check(fractional.strips.size() == 4)) {
    return 1;
  }

  if (!check(fractional.strips.front().texture.rgba8().data() != panned.strips.front().texture.rgba8().data())) {
    return 1;
  }

  if (!check(fractional.hits(40.1F, 80.1F) == 2 && fractional.hits(40.7F, 80.7F) == 2 && fractional.hits(41.3F, 81.3F) == 0)) {
    return 1;
  }

  constexpr int width = 1200;
  constexpr int height = 800;
  const glacier::Rect viewport{.x = 0, .y = 0, .width = width, .height = height};
  for (const float tile : {12.F, 24.5F, 36.25F, 48.375F, 192.F}) {
    for (const float scale : {1.F, 1.75F, 2.F}) {
      for (const float pan : {0.F, .25F, .5F}) {
        const glacier::Rect map{.x = -3.5F - pan, .y = -5.25F - pan, .width = 270 * tile, .height = 110 * tile};
        const auto pattern = editor::MapGrid::checkerBounds(map, tile, 1.F / scale);
        const bool whole = tile * scale == std::floor(tile * scale);
        const auto aligned = [whole, scale](float actual, float origin) {
          return whole ? std::abs((actual * scale) - std::floor((origin * scale) + .5F)) < .00001F : actual == origin;
        };

        if (!check(aligned(pattern.x, map.x) && aligned(pattern.y, map.y) && pattern.width == map.width && pattern.height == map.height)) {
          return 1;
        }

        Capture zoomed;
        zoomed.scale = scale;
        grid.paint(zoomed, map, viewport, tile);
        const auto verify = [&](int size, float origin, bool horizontal) {
          int line = 1;
          const int pixels = static_cast<int>(static_cast<float>(size) * scale);
          for (int pixel = 0; pixel < pixels; ++pixel) {
            const float sample = (static_cast<float>(pixel) + .5F) / scale;
            const int edge = static_cast<int>(std::round((origin + (static_cast<float>(line) * tile)) * scale));
            const int count = horizontal ? zoomed.hits(sample, .1F) : zoomed.hits(.1F, sample);
            if (!check(count == static_cast<int>(pixel == edge || pixel == edge + 1))) {
              return false;
            }

            if (pixel == edge + 1) {
              ++line;
            }
          }

          return true;
        };

        if (!verify(width, map.x, true) || !verify(height, map.y, false)) {
          return 1;
        }
      }
    }
  }
}
