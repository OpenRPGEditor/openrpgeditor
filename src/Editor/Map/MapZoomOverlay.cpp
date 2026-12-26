#include "Editor/Map/MapZoomOverlay.hpp"

#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/MapZoom.hpp"
#include "Editor/Map/MapZoomOverlay.ui.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/BoxLayout.hpp"
#include "glacier/layout/HBoxLayout.hpp"
#include "glacier/layout/VBoxLayout.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"

#include <chrono>
#include <cmath>
#include <format>
#include <utility>

namespace editor {
namespace {
namespace render = glacier::render;
using glacier::Rect;
using glacier::tr;
using glacier::Vec2;

constexpr float INSET = glacier::StyleMetrics{}.framePaddingY;
constexpr auto DELAY = std::chrono::seconds(3);
constexpr auto TRANSITION = std::chrono::milliseconds(180);
constexpr glacier::Margins PADDING{.left = 26, .top = 1, .right = 8, .bottom = 8};
constexpr float GRIP_OFFSET = 12.F;
constexpr float GRIP_WIDTH = 3.F;

Rect centeredGrip(Rect frame, float curve, float border, float width, float height, float pixel) {
  // Measure to the inner arc directly under the grip, including the corner
  // when the full controls are open. Match whole rows of free space.
  const float radius = glacier::util::max(0.F, curve - border);
  const float offset = glacier::util::max(0.F, curve - GRIP_OFFSET);
  const float arc = std::sqrt(glacier::util::max(0.F, (radius * radius) - (offset * offset)));
  const float top = std::round(frame.y / pixel);
  const float bottom = std::floor((frame.bottom() - curve + arc) / pixel);
  const float rows = glacier::util::max(1.F, bottom - top);
  const float gap = glacier::util::max(0.F, std::round((rows - (height / pixel)) / 2));
  return {.x = frame.x + GRIP_OFFSET - (width / 2), .y = (top + gap) * pixel, .width = width, .height = (rows - (2 * gap)) * pixel};
}
} // namespace

MapZoomOverlay::MapZoomOverlay() {
  FormBindings form(m_form, "MapZoomOverlay");
  if (!form.load<glacier::generated::MAP_ZOOM_OVERLAY>()) {
    return;
  }

  form.bind(m_slider, "zoom");
  form.bind(m_readout, "readout");
  form.bind(m_percent, "percent");
  if (!form.valid()) {
    return;
  }

  m_slider->setRange(MapZoom::MINIMUM, MapZoom::MAXIMUM);
  m_slider->setIntegralValues(true);
  m_slider->setToolTip(tr("Map zoom (25% to 400%)"));
  m_percent->setToolTip(tr("Actual size (Ctrl+0)"));
  m_percent->setBuddy(m_slider);
  m_slider->valueChanged.connect([this](float value) {
    const auto step = static_cast<int>(value);
    if (step != m_step) {
      setStep(step);
      zoomRequested.emit(step);
    }
  });
  m_ready = true;
}

void MapZoomOverlay::setStep(int step) {
  m_step = step;
  m_slider->setValue(static_cast<float>(step));
  m_percent->setText(std::format("{}%", MapZoom(step).percent()));
  m_percent->setFixedWidth(std::ceil(glacier::measureDefaultText(m_percent->text()).width));
}

float MapZoomOverlay::radius(Rect rect) {
  return .45F * glacier::util::min(rect.width, rect.height);
}

glacier::Margins MapZoomOverlay::dockMargins() {
  return {.left = INSET, .bottom = INSET};
}

Rect MapZoomOverlay::viewportRect(Rect canvas) {
  return canvas.inset({.top = INSET, .right = INSET});
}

Rect MapZoomOverlay::frameBounds(Rect control, Rect canvas, float border) {
  if (control.width <= 0 || canvas.width <= 0 || canvas.height <= 0) {
    return control;
  }

  // The scrollbar occupies the right edge on taller maps. Keep the frame
  // flush with the track instead of painting over it.
  const auto view = viewportRect(canvas);
  const auto top = glacier::util::min(control.y, canvas.y);
  const auto right = control.right() < view.right() - .5F ? control.right() : glacier::util::max(control.right(), canvas.right() - glacier::util::max(0.F, border));
  return {.x = control.x, .y = top, .width = right - control.x, .height = control.bottom() - top};
}

Rect MapZoomOverlay::grip() const {
  if (!m_open) {
    return m_tab;
  }

  auto hit = m_panel;
  hit.width = PADDING.left;
  return hit;
}

Rect MapZoomOverlay::presentedBounds() const {
  const auto width = glacier::util::lerp(m_tab.width, m_panel.width, m_amount);
  return {.x = m_tab.right() - width, .y = m_tab.y, .width = width, .height = glacier::util::lerp(m_tab.height, m_panel.height, m_amount)};
}

void MapZoomOverlay::advance(Clock::time_point now, bool resized) {
  if (resized || m_target != m_open) {
    m_changed = now;
    m_target = m_open;
    m_from = resized ? static_cast<float>(m_open) : m_amount;
  }

  const float time = glacier::util::clamp(std::chrono::duration<float>(now - m_changed) / std::chrono::duration<float>(TRANSITION), 0.F, 1.F);
  const float eased = time * time * (3 - (2 * time));
  m_amount = glacier::util::lerp(m_from, m_target ? 1.F : 0.F, eased);
}

bool MapZoomOverlay::contains(Vec2 point) const {
  const auto area = bounds();
  if (area.width <= 0 || !area.contains(point) || point.x >= area.right() || point.y >= area.bottom()) {
    return false;
  }

  const float curve = radius(area);
  const float dx = area.x + curve - point.x;
  const float dy = point.y - (area.bottom() - curve);
  return dx <= 0 || dy <= 0 || (dx * dx) + (dy * dy) <= curve * curve;
}

void MapZoomOverlay::cancelInput() {
  const bool active = m_pressed != 0 || m_keyboard || m_revealed || m_pointer.x >= 0;
  m_since.reset();
  m_progress = 0;
  m_revealed = false;
  m_keyboard = false;
  m_pressed = 0;
  m_grabbed = false;
  m_reset = false;
  m_pointer = {.x = -1, .y = -1};
  m_waitForLeave = false;
  if (active) {
    m_form.handleEvent({.type = render::InputEventType::FocusLost});
  }
}

void MapZoomOverlay::reveal() {
  m_open = true;
  m_hidden = false;
  m_revealed = true;
  m_since.reset();
  m_progress = 0;
}

void MapZoomOverlay::hide() {
  m_open = false;
  m_hidden = true;
  m_revealed = false;
  m_keyboard = false;
  m_waitForLeave = contains(m_pointer);
  m_since.reset();
  m_progress = 0;
}

void MapZoomOverlay::updateHover(Clock::time_point now) {
  if (!contains(m_pointer)) {
    m_waitForLeave = false;
  }

  if (m_open || m_pressed != 0 || m_waitForLeave || !contains(m_pointer)) {
    m_since.reset();
    m_progress = 0;
    return;
  }

  if (!m_since) {
    m_since = now;
  }

  if (now - *m_since >= DELAY) {
    reveal();
    return;
  }

  m_progress = glacier::util::clamp(std::chrono::duration<float>(now - *m_since) / std::chrono::duration<float>(DELAY), 0.F, 1.F);
}

void MapZoomOverlay::layout(Rect view, Rect map, const MapZoom& zoom, bool busy, Clock::time_point now) {
  if (!m_ready) {
    return;
  }

  if (m_step != zoom.step()) {
    setStep(zoom.step());
  }

  // Reserve the readout width so crossing 100% never moves the thumb.
  const float label = std::ceil(glacier::measureDefaultText("400%").width);
  const float readout = glacier::util::max(44.F, label + 2);
  if (m_readout->minimumSize().width != readout) {
    m_readout->setFixedWidth(readout);
  }

  const bool compact = view.width < PADDING.horizontal() + readout + 92;
  if (compact != m_compact) {
    m_compact = compact;
    glacier::BoxLayout* box{};
    if (compact) {
      box = m_form.rootWidget()->setLayout<glacier::VBoxLayout>();
    } else {
      box = m_form.rootWidget()->setLayout<glacier::HBoxLayout>();
    }

    box->setMargins(glacier::Margins::uniform(0));
    box->setSpacing(compact ? 0 : 8);
    box->addWidget(m_slider, compact ? 0 : 1);
    box->addWidget(m_readout, 0, glacier::Alignment::Center);
  }

  const float width = compact ? PADDING.horizontal() + glacier::util::max(84.F, readout) : glacier::util::min(view.width, PADDING.horizontal() + readout + 120);
  const float height = m_form.sizeHint().height + PADDING.vertical();
  if (busy || map.width <= 0 || map.height <= 0 || view.width < width || view.height < height) {
    if (m_tab.width > 0) {
      cancelInput();
      m_open = false;
      m_tab = {};
      m_panel = {};
    }

    return;
  }

  // The map stays in physical game coordinates, including in an RTL dock.
  // Only the controls inside the panel follow the interface direction.
  Rect panel{.x = view.right() - width, .y = view.y, .width = width, .height = height};
  // A vertical scrollbar can appear halfway through a drag. Hold the
  // original track until release so the same pointer still means the same step.
  if (m_pressed == 1 && m_slider->isPressed() && panel.y == m_panel.y && panel.width == m_panel.width && panel.height == m_panel.height && glacier::util::abs(panel.x - m_panel.x) <= 14) {
    panel.x = m_panel.x;
  }

  const bool resized = panel != m_panel || m_rtl != m_form.isRightToLeft();
  if (resized) {
    cancelInput();
    m_rtl = m_form.isRightToLeft();
    m_panel = panel;
    m_tab = {.x = view.right() - 52, .y = view.y, .width = 52, .height = 26};
    m_form.setGeometry(panel.inset(PADDING));
  }

  if (m_pressed == 0 && !m_keyboard && !m_panel.contains(m_pointer)) {
    m_revealed = false;
  }

  // Reserve the full panel for unused canvas space unless deliberately
  // revealed. A pointer returning to the map leaves only the small tab.
  const bool open = m_revealed || (!m_hidden && !glacier::util::rectOverlaps(m_panel, map));
  if (m_open && !open) {
    m_form.handleEvent({.type = render::InputEventType::FocusLost});
  }

  m_open = open;
  updateHover(now);
  advance(now, resized);
}

bool MapZoomOverlay::handleEvent(const render::InputEvent& event, bool keyboard, Clock::time_point now) {
  using enum render::InputEventType;
  if (m_tab.width <= 0) {
    return false;
  }

  if (event.type == FocusLost || event.type == MouseLeave) {
    cancelInput();
    return false;
  }

  if (event.type == MouseMove || event.type == MouseDown || event.type == MouseUp) {
    m_pointer = {.x = event.x, .y = event.y};
    if (event.type == MouseMove && event.leftButtonHeld == false && m_pressed == 1) {
      cancelInput();
      return false;
    }

    if (event.type == MouseDown || !m_panel.contains(m_pointer)) {
      m_keyboard = false;
    }

    updateHover(now);
  }

  const bool hit = contains(m_pointer);
  if (keyboard && event.type == KeyEscape && m_open && (hit || m_keyboard)) {
    m_form.handleEvent(event);
    hide();
    return true;
  }

  if (keyboard && !event.control && !event.alt && !event.meta && (event.type == KeyTab || (!m_open && hit && (event.type == KeySpace || event.type == KeyEnter)))) {
    if (!m_keyboard || !m_open) {
      reveal();
      m_keyboard = true;
      m_form.handleEvent({.type = FocusLost});
      m_slider->setFocused(true);
    } else {
      m_form.handleEvent(event);
    }

    return true;
  }

  if (keyboard && m_open && (m_keyboard || (hit && m_slider->isFocused())) && !event.control && !event.meta && !event.alt) {
    if (event.type == KeySpace || event.type == KeyEnter) {
      m_slider->setValue(MapZoom::ACTUAL);
      return true;
    }

    if (event.type == KeyLeft || event.type == KeyRight || event.type == KeyDown || event.type == KeyUp || event.type == KeyHome || event.type == KeyEnd) {
      return m_form.handleEvent(event);
    }
  }

  if (event.type == MouseMove) {
    if (m_open) {
      m_form.handleEvent(event);
    }

    return hit || m_pressed != 0;
  }

  if (event.type == MouseDown && hit) {
    m_pressed = event.button;
    m_grabbed = event.button == 1 && grip().contains(m_pointer);
    if (m_open) {
      m_revealed = true;
      m_reset = event.button == 1 && m_readout->geometry().contains(m_pointer);
      if (!m_grabbed && !m_reset) {
        m_form.handleEvent(event);
      }
    }

    return true;
  }

  if (event.type == MouseUp && m_pressed == event.button && m_pressed != 0) {
    m_pressed = 0;
    if (std::exchange(m_grabbed, false)) {
      if (hit && grip().contains(m_pointer)) {
        if (m_open) {
          m_form.handleEvent({.type = FocusLost});
          hide();
        } else {
          reveal();
        }
      }
    } else if (std::exchange(m_reset, false)) {
      if (m_open && hit && m_readout->geometry().contains(m_pointer)) {
        m_slider->setValue(MapZoom::ACTUAL);
      }
    } else if (m_open) {
      m_form.handleEvent(event);
    }

    return true;
  }

  return event.type == MouseWheel && hit && !event.control;
}

void MapZoomOverlay::render(render::Renderer& renderer, const glacier::Theme& theme, Rect canvas) {
  const bool animate = theme.metrics.transitionMs > 0;
  const auto area = animate ? presentedBounds() : bounds();
  if (area.width <= 0) {
    return;
  }

  const auto& colors = theme.palette;
  const bool hot = contains(m_pointer) && grip().contains(m_pointer);
  const auto edge = hot ? colors.hoverBorder.value_or(colors.accent) : colors.border;
  auto fill = colors.surface;
  if (!m_open && m_grabbed) {
    fill = colors.accent;
  } else if (!m_open && hot) {
    fill = colors.surfaceHover;
  }

  const float curve = radius(area);
  const auto frame = frameBounds(area, canvas, theme.metrics.borderWidth);
  const float width = m_grabbed ? 5.F : GRIP_WIDTH;
  const auto bar = centeredGrip(frame, curve, theme.metrics.borderWidth, width, area.height - 15, renderer.pixelSize());
  renderer.pushClipRect(frame);
  // Clip the other three rounded corners against the panel edges. The top
  // and right flow into the dock, with a single continuous lower-left arc.
  renderer.drawRect({.x = frame.x, .y = frame.y - curve, .width = frame.width + curve, .height = frame.height + curve}, fill, edge, curve, theme.metrics.borderWidth);

  const float amount = animate ? m_amount : static_cast<float>(m_open);
  constexpr float switchPoint = .3F;
  if (amount > switchPoint) {
    // Fade the slider behind the moving grip before the lens appears.
    const auto cut = area.inset({.left = PADDING.left, .top = 1, .right = PADDING.right, .bottom = 1});
    renderer.pushClipRect(cut);
    m_form.render(renderer, theme);
    if (amount < 1) {
      auto veil = fill;
      veil.a = (1 - amount) / (1 - switchPoint);
      renderer.drawRectFilled(cut, veil);
    }

    renderer.popClipRect();
  } else {
    auto ink = m_grabbed ? colors.accentText : colors.textPrimary;
    ink.a *= 1 - (amount / switchPoint);
    // Include the diagonal handle in the bounds. Retain the resting grip
    // width during a press so the magnifier does not shift sideways.
    const float left = frame.x + GRIP_OFFSET + (GRIP_WIDTH / 2);
    const Vec2 center{.x = ((left + frame.right()) / 2) - 1.75F, .y = bar.y + (bar.height / 2) - 1.75F};
    renderer.drawRectBorderGradient({.x = center.x - 5, .y = center.y - 5, .width = 10, .height = 10}, ink, ink, 1.75F, 5);
    renderer.drawLine(center + Vec2{.x = 3, .y = 3}, center + Vec2{.x = 8, .y = 8}, ink, 2);
  }

  // Keep the vertical grip on the physical left in both interface directions.
  // The full tab accepts a click. Its idle grip doubles as the dwell track.
  auto ink = hot ? colors.accent : colors.textSecondary;
  if (m_grabbed) {
    ink = m_open ? colors.accentHover : colors.accentText;
  }

  if (!m_open && hot && !m_grabbed) {
    renderer.drawRectFilled(bar, colors.border, width / 2);
    const float progress = bar.height * m_progress;
    renderer.drawRectFilled({.x = bar.x, .y = bar.bottom() - progress, .width = width, .height = progress}, colors.accent, width / 2);
  } else {
    renderer.drawRectFilled(bar, ink, width / 2);
  }

  renderer.popClipRect();
}
} // namespace editor
