#ifndef ORE_MAP_PIECE_VIEWPORT_HPP
#define ORE_MAP_PIECE_VIEWPORT_HPP

#include "Database/MapMergeBounds.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/containers/ScrollViewport.hpp"

#include <cmath>

namespace editor {
// Map coordinates always increase to the right and down, even in RTL.
class MapPieceViewport {
public:
  void reset() {
    m_tile = 0;
    m_fit = 0;
    m_scroll.layout({}, 0, 0);
  }

  void layout(glacier::Rect frame, const rpgm::MapMergeBounds& bounds) {
    const float width = static_cast<float>(bounds.width) + (MARGIN * 2);
    const float height = static_cast<float>(bounds.height) + (MARGIN * 2);
    const bool fit = !zoomed();
    m_fit = glacier::util::min(FIT_TILE, glacier::util::min(frame.width / width, frame.height / height));
    if (fit || m_tile <= m_fit) {
      m_tile = m_fit;
    }

    const float pixelsX = width * m_tile;
    const float pixelsY = height * m_tile;
    m_scroll.layout(frame, zoomed() ? pixelsX : 0, zoomed() ? pixelsY : 0);
    const auto area = view();
    const auto prior = m_inset;
    m_inset = {
        .x = ((MARGIN - static_cast<float>(bounds.left)) * m_tile) + (glacier::util::max(0.F, area.width - pixelsX) / 2),
        .y = ((MARGIN - static_cast<float>(bounds.top)) * m_tile) + (glacier::util::max(0.F, area.height - pixelsY) / 2),
    };
    if (zoomed()) {
      const auto offset = m_scroll.offset() + (m_inset - prior);
      m_scroll.scrollTo(offset.x, offset.y);
    }
  }

  bool handle(const glacier::render::InputEvent& event, glacier::Vec2 pointer, glacier::Rect frame, const rpgm::MapMergeBounds& bounds, int nativeSize) {
    using enum glacier::render::InputEventType;
    if (event.type != MouseWheel || event.shift || event.y == 0) {
      return m_scroll.handle(event, pointer);
    }

    if (!view().contains(pointer) || m_tile <= 0 || bounds.width == 0) {
      return false;
    }

    const float next = glacier::util::clamp(m_tile * std::pow(ZOOM_FACTOR, event.y), m_fit, glacier::util::max(m_fit, static_cast<float>(nativeSize)));
    const float ratio = next / m_tile;
    const auto anchor = pointer - origin();
    m_tile = next;
    layout(frame, bounds);
    const auto delta = frame.pos() + m_inset - pointer;
    m_scroll.scrollTo(delta.x + (anchor.x * ratio), delta.y + (anchor.y * ratio));
    return true;
  }

  [[nodiscard]] bool zoomed() const {
    return m_tile > m_fit;
  }

  [[nodiscard]] float tile() const {
    return m_tile;
  }

  [[nodiscard]] glacier::Rect view() const {
    return m_scroll.view();
  }

  [[nodiscard]] glacier::Vec2 origin() const {
    return m_scroll.origin() + m_inset;
  }

  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
    m_scroll.render(renderer, theme);
  }

private:
  static constexpr float FIT_TILE = 24.F;
  static constexpr float MARGIN = 2.F;
  static constexpr float ZOOM_FACTOR = 1.5F;
  glacier::ScrollViewport m_scroll;
  glacier::Vec2 m_inset;
  float m_tile{}, m_fit{};
};
} // namespace editor

#endif
