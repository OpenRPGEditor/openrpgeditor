#ifndef ORE_EDITOR_MAP_MAPZOOMOVERLAY_HPP
#define ORE_EDITOR_MAP_MAPZOOMOVERLAY_HPP

#include "Editor/Map/MapZoom.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/Slider.hpp"

#include <chrono>
#include <optional>

namespace editor {
// Canvas-local input and timing. Both docked and detached maps use their
// own logical viewport and never consult the desktop cursor.
class MapZoomOverlay {
public:
  using Clock = std::chrono::steady_clock;

  MapZoomOverlay();

  [[nodiscard]] bool ready() const {
    return m_ready;
  }

  [[nodiscard]] bool expanded() const {
    return m_open;
  }

  [[nodiscard]] glacier::Rect bounds() const {
    return m_open ? m_panel : m_tab;
  }

  [[nodiscard]] glacier::Rect presentedBounds() const;
  [[nodiscard]] glacier::Rect grip() const;
  [[nodiscard]] bool contains(glacier::Vec2 point) const;

  [[nodiscard]] const glacier::JsonLayout& form() const {
    return m_form;
  }

  [[nodiscard]] static float radius(glacier::Rect rect);

  // Let the frame reach the dock edges while the map and its scrollbars
  // keep the original inset on all sides.
  [[nodiscard]] static glacier::Margins dockMargins();
  [[nodiscard]] static glacier::Rect viewportRect(glacier::Rect canvas);
  [[nodiscard]] static glacier::Rect frameBounds(glacier::Rect control, glacier::Rect canvas, float border);

  void layout(glacier::Rect view, glacier::Rect map, const MapZoom& zoom, bool busy, Clock::time_point now = Clock::now());
  void cancelInput();
  bool handleEvent(const glacier::render::InputEvent& event, bool keyboard, Clock::time_point now = Clock::now());
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme, glacier::Rect canvas = {});

  glacier::Signal<int> zoomRequested;

private:
  void setStep(int step);
  void advance(Clock::time_point now, bool resized);
  void reveal();
  void hide();
  void updateHover(Clock::time_point now);

  glacier::JsonLayout m_form;
  glacier::Slider* m_slider{};
  glacier::Label* m_percent{};
  glacier::Widget* m_readout{};
  glacier::Rect m_panel{};
  glacier::Rect m_tab{};
  glacier::Vec2 m_pointer{.x = -1, .y = -1};
  std::optional<Clock::time_point> m_since;
  float m_progress{};
  Clock::time_point m_changed;
  float m_from{};
  float m_amount{};
  bool m_target{};
  bool m_grabbed{};
  bool m_reset{};
  int m_step{};
  int m_pressed{};
  bool m_ready{};
  bool m_open{};
  bool m_hidden{};
  bool m_revealed{};
  bool m_keyboard{};
  bool m_waitForLeave{};
  bool m_compact{};
  bool m_rtl{};
};
} // namespace editor

#endif
