#pragma once

#include "Database/EventCode.hpp"
#include "Database/Globals.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/RenderDevice.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/containers/ScrollViewport.hpp"
#include "glacier/widgets/containers/WidgetType.hpp"

#include "Editor/App/ButtonInput.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/Commands/MovementRouteControls.ui.hpp"
#include "Editor/Map/Commands/MovementRoutePath.hpp"
#include "Editor/Map/MapZoom.hpp"
#include "Editor/Map/Parallax.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/layout/SizePolicy.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

namespace editor {
class MovementRoutePreview final : public glacier::Widget {
  using Path = MovementRoutePath;
  using Point = Path::Point;
  using Kind = Path::Kind;
  using Vec = glacier::Vec2;
  using Rect = glacier::Rect;
  using Color = glacier::Color;
  using Renderer = glacier::render::Renderer;
  using Clock = std::chrono::steady_clock;

public:
  static constexpr glacier::WidgetType DESIGNER_TYPE{.name = "MovementRoutePreview", .category = "Events", .baseClass = "Widget", .customRendering = true};

  MovementRoutePreview() {
    auto* controls = emplaceChild<glacier::JsonLayout>();
    controls->setVisible(false);
    FormBindings form(*controls, "MovementRouteControls");
    if (!form.load<glacier::generated::MOVEMENT_ROUTE_CONTROLS>()) {
      return;
    }

    constexpr std::array names{"playRoute", "setRouteStart", "resetRoute", "zoomRouteOut", "zoomRouteIn"};
    for (std::size_t i = 0; i < names.size(); ++i) {
      form.bind(m_tools.at(i), names.at(i));
    }

    if (!form.valid()) {
      return;
    }

    m_controls = controls;
    for (auto* button : m_tools) {
      button->setSizePolicy(glacier::SizePolicy::preferred());
    }

    const auto translate = [this] {
      m_tools.at(3)->setToolTip(glacier::tr("Zoom out (Ctrl+−)"));
      m_tools.at(4)->setToolTip(glacier::tr("Zoom in (Ctrl++)"));
      refreshButtons();
    };

    translate();
    m_translation = glacier::translations().changed.connectScoped(translate);
    m_tools.at(0)->clicked.connect([this] {
      if (m_frameIndex >= int(m_path.steps.size())) {
        resetPlayback();
      }

      m_setting = false;
      m_playing = !m_playing;
      m_time = Clock::now();
      refreshButtons();
    });
    m_tools.at(1)->clicked.connect([this] {
      resetPlayback();
      m_setting = !m_setting;
      m_unreachable = false;
      refreshButtons();
    });
    m_tools.at(2)->clicked.connect([this] {
      resetView();
    });
    m_tools.at(3)->clicked.connect([this] {
      zoomTo(m_zoom.step() - 1, center());
    });
    m_tools.at(4)->clicked.connect([this] {
      zoomTo(m_zoom.step() + 1, center());
    });
  }

  void setGeometry(const Rect& bounds) override {
    const bool changed = geometry() != bounds;
    Widget::setGeometry(bounds);
    if (changed) {
      layoutScroll();
    }

    layoutTools();
  }

  void setMap(const MapState* map, int eventId) {
    m_path.setMap(map, eventId);
    resetView();
  }

  void clearCharacter() {
    m_path.clearCharacter();
    resetView();
  }

  void setCharacter(int x, int y, const Json& page) {
    m_path.setCharacter(x, y, page);
    resetView();
  }

  void setSelection(int selectedBegin, int selectedEnd, int insertAt) {
    m_selected = selectedBegin;
    m_end = selectedEnd;
    m_insert = insertAt;
  }

  void setRoute(const Json& route, int selectedBegin, int selectedEnd, int insertAt) {
    setSelection(selectedBegin, selectedEnd, insertAt);
    if (m_route != route) {
      m_route = route;
      rebuild();
    }
  }

  [[nodiscard]] int zoomPercent() const {
    return m_zoom.percent();
  }

  [[nodiscard]] Rect visibleArea() const {
    return m_scroll.view();
  }

  [[nodiscard]] std::optional<Point> startOverride() const {
    return m_origin;
  }

  void setStartOverride(std::optional<Point> start) {
    if (m_origin == start && !m_setting) {
      return;
    }

    m_origin = start;
    m_setting = false;
    m_pan = {};
    rebuild();
  }

  [[nodiscard]] Vec centerTile() const {
    const auto start = m_path.start.at;
    return {.x = static_cast<float>(start.x) - (m_pan.x / m_tile), .y = static_cast<float>(start.y) - (m_pan.y / m_tile)};
  }

  [[nodiscard]] int activeStep() const {
    return (m_playing || m_frameIndex > 0 || m_tick > 0) && m_frameIndex < int(m_path.steps.size()) ? m_frameIndex : -1;
  }

  glacier::Signal<int, bool> stepSelected;
  glacier::Signal<std::vector<int>> movesRequested;
  glacier::Signal<int, std::vector<int>, Vec> placementRequested;
  glacier::Signal<int, std::vector<int>> strokeFinished;

  bool handle(const glacier::render::InputEvent& e) {
    using enum glacier::render::InputEventType;
    if (m_controls == nullptr || !isVisible() || !isEnabled() || !m_path.ready()) {
      return false;
    }

    layoutTools();
    if (e.type == MouseLeave || e.type == FocusLost || e.type == KeyEscape) {
      m_zoom.clearWheel();
      const bool drawing = m_down == 1 && m_drag;
      cancelStroke();
      if (drawing && e.type == KeyEscape) {
        return true;
      }

      m_pointer = {-1, -1};
      if (e.type == KeyEscape && m_setting) {
        m_setting = false;
        refreshButtons();
        return true;
      }
    }

    if (e.type == MouseDown || e.type == MouseUp || e.type == MouseMove) {
      m_pointer = {e.x, e.y};
    }

    if (m_down == 0 && handleScroll(e)) {
      return true;
    }

    if (m_down == 0) {
      for (auto* button : m_tools) {
        if (handleButton(*button, e)) {
          return true;
        }
      }
    }

    const bool inside = visibleArea().contains(m_pointer);
    if (m_down && (e.type == MouseDown || e.type == MouseWheel)) {
      return true;
    }

    if (e.type == MouseWheel && inside && e.control) {
      zoomTo(m_zoom.wheelTarget(e.y), m_pointer, true);
      return true;
    }

    if (m_down == 0 && inside) {
      if (const auto step = m_zoom.shortcut(e)) {
        zoomTo(*step, m_pointer);
        return true;
      }
    }

    if (e.type == MouseDown && inside && e.button >= 1 && e.button <= 3) {
      m_down = e.button;
      m_press = m_pointer;
      m_previous = m_pan;
      m_drag = false;
      if (e.button == 1 && !m_setting) {
        m_playing = false;
        refreshButtons();
        m_strokeIndex = insertionAt(m_press);
        m_pen = m_path.stateAt(m_strokeIndex);
        m_points = {m_pen.at};
        m_stroke.clear();
        m_lastSample = {-1, -1};
      }

      return true;
    }

    if (m_down && e.type == MouseMove) {
      if (m_down == 1 && e.leftButtonHeld == false) {
        cancelStroke();
        return true;
      }

      auto delta = m_pointer - m_press;
      if (std::hypot(delta.x, delta.y) > 4) {
        m_drag = true;
      }

      if (m_drag && m_down == 1 && !m_setting) {
        if (inside) {
          extendStroke(tileAt(m_pointer));
        }
      } else if (m_drag) {
        m_pan = m_previous + delta;
        limitPan();
      }

      return true;
    }

    if (e.type == MouseUp && e.button == m_down && m_down) {
      if (m_down == 1 && m_drag && !m_setting) {
        if (inside) {
          extendStroke(tileAt(m_pointer));
        }

        auto codes = std::move(m_stroke);
        cancelStroke();
        if (!codes.empty()) {
          strokeFinished.emit(m_strokeIndex, std::move(codes));
        }

        return true;
      }

      const bool place = m_down == 3 && !m_drag && inside;
      const bool choose = m_down == 1 && !m_drag && inside;
      m_down = 0;
      if (place) {
        requestPlacement();
      } else if (choose) {
        click(e.shift);
      }

      return true;
    }

    return false;
  }

  void render(Renderer& renderer, const glacier::Theme& theme) override {
    if (m_controls == nullptr || !isVisible()) {
      return;
    }

    const auto g = geometry();
    const auto& palette = theme.palette;
    renderer.pushClipRect(g);
    renderer.drawRect(g, palette.surface, palette.border, 5);
    if (!m_path.ready()) {
      const auto message = glacier::tr("Open a map to preview this route.");
      renderer.drawText(glacier::util::centerTextInRect(g, renderer.measureText(message), 0, 0), message, palette.textSecondary);
      renderer.popClipRect();
      return;
    }

    layoutTools();
    const bool playing = m_playing;
    tick();
    limitPan();
    if (m_controls != nullptr) {
      if (playing != m_playing) {
        refreshButtons();
      }

      m_controls->render(renderer, theme);
    }

    const auto area = visibleArea();
    renderer.pushClipRect(area);
    paintMap(renderer);
    const auto hovered = area.contains(m_pointer) ? tileAt(m_pointer) : Point{-1, -1};
    if (m_path.inside(hovered)) {
      renderer.drawRect(cell(hovered), Color::fromHex(0xffffff, .1f), palette.accent, 2);
    }

    renderer.drawRectBorder(cell(m_path.start.at), Color::fromHex(0x5adc78), traceWidth());
    const bool playback = m_playing || m_frameIndex > 0 || m_tick > 0;
    if (!playback) {
      paintActor(renderer, .6f);
    }

    paintSteps(renderer, playback);

    if (m_down == 1 && m_drag && !m_setting) {
      const auto ink = Color::fromHex(0xffd246);
      for (size_t i = 1; i < m_points.size(); ++i) {
        const auto from = position(m_points[i - 1]);
        const auto to = position(m_points[i]);
        renderer.drawLine(from, to, Color::fromHex(0, .78f), traceWidth() + 2);
        renderer.drawLine(from, to, ink, traceWidth());
        arrow(renderer, to, Vec{(to.x - from.x) / m_tile, (to.y - from.y) / m_tile}, m_tile * .21f, ink);
      }

      if (!m_points.empty()) {
        renderer.drawRectBorder(cell(m_points.back()), ink, traceWidth());
      }
    }

    if (playback) {
      paintActor(renderer, 1.f);
    }

    renderer.popClipRect();
    m_scroll.render(renderer, theme);
    const auto message = m_unreachable                ? glacier::tr("No path to this tile.")
                         : m_setting                  ? glacier::tr("Click the starting tile.")
                         : m_playing                  ? glacier::trFormat("Step {} of {}", m_frameIndex + 1, m_path.steps.size())
                         : !m_path.known && !m_origin ? glacier::tr("Choose a start or click to add moves.")
                                                      : glacier::tr("Drag to draw. Right-click to insert.");
    const float textLeft = isRightToLeft() ? g.right() - 7 - renderer.measureText(message).width : g.x + 7;
    renderer.drawText({.x = textLeft, .y = g.bottom() - 22}, message, m_unreachable ? palette.warning : palette.textSecondary);
    renderer.popClipRect();
  }

private:
  static constexpr float DEFAULT_TILE = 48;

  [[nodiscard]] Rect frame() const {
    auto g = geometry();
    return {g.x + 2, g.y + 36, std::max(0.f, g.width - 4), std::max(0.f, g.height - 63)};
  }

  [[nodiscard]] Vec center() const {
    return glacier::util::rectCenter(frame());
  }

  Vec position(Point p) const {
    return center() + m_pan + Vec{float(p.x - m_path.start.at.x) * m_tile, float(p.y - m_path.start.at.y) * m_tile};
  }

  Point tileAt(Vec point) const {
    const auto origin = position({});
    return {int(std::floor((point.x - origin.x) / m_tile + .5f)), int(std::floor((point.y - origin.y) / m_tile + .5f))};
  }

  Rect bounds(Vec p) const {
    return {p.x - m_tile / 2, p.y - m_tile / 2, m_tile, m_tile};
  }

  Rect cell(Point p) const {
    return bounds(position(p));
  }

  void layoutScroll() {
    const auto area = frame();
    const float width = static_cast<float>(m_path.width()) * m_tile;
    const float height = static_cast<float>(m_path.height()) * m_tile;
    m_scroll.layout(area, width, height);
    const auto visible = visibleArea();
    // Leave room to center either end tile on each overflowing axis.
    if (width > visible.width || height > visible.height) {
      const float spanX = width > visible.width ? width - m_tile + visible.width : width;
      const float spanY = height > visible.height ? height - m_tile + visible.height : height;
      m_scroll.layout(area, spanX, spanY);
    }

    if (m_path.ready()) {
      limitPan();
    }
  }

  bool handleScroll(const glacier::render::InputEvent& event) {
    using enum glacier::render::InputEventType;
    if (event.control && (event.type == MouseWheel || event.type == KeyInput)) {
      return m_scroll.dragging();
    }

    const auto previous = m_scroll.offset();
    if (event.type == MouseWheel) {
      if (!frame().contains(m_pointer)) {
        return false;
      }

      if (m_scroll.dragging()) {
        return true;
      }

      const float deltaX = event.shift && event.x == 0 ? event.y : event.x;
      const float deltaY = event.shift ? 0 : event.y;
      m_scroll.scrollTo(previous.x - (deltaX * m_tile), previous.y - (deltaY * m_tile));
      m_zoom.clearWheel();
    } else if (!m_scroll.handle(event, m_pointer)) {
      return m_scroll.dragging() && event.type == MouseDown;
    }

    m_pan = m_pan + (previous - m_scroll.offset());
    return true;
  }

  [[nodiscard]] float axisPan(float pan, int start, int count, float nearEdge, float extent) const {
    const float offset = static_cast<float>(start) * m_tile;
    const float length = static_cast<float>(count) * m_tile;
    const float centered = glacier::util::clamp(pan, offset - (length - m_tile), offset);
    if (length > extent) {
      return centered;
    }

    // Without a scroll range both outer tile edges must remain visible.
    const float first = nearEdge + offset + (m_tile * .5F);
    return glacier::util::clamp(centered, first, first + (extent - length));
  }

  void limitPan() {
    const auto start = m_path.start.at;
    const auto view = visibleArea();
    const auto pivot = center();
    m_pan.x = axisPan(m_pan.x, start.x, m_path.width(), view.x - pivot.x, view.width);
    m_pan.y = axisPan(m_pan.y, start.y, m_path.height(), view.y - pivot.y, view.height);
    m_scroll.scrollTo((static_cast<float>(start.x) * m_tile) - m_pan.x, (static_cast<float>(start.y) * m_tile) - m_pan.y);
  }

  [[nodiscard]] float sourceTileSize() const {
    const auto* map = m_path.map();
    return map != nullptr && map->tiles.tileSize > 0 ? static_cast<float>(map->tiles.tileSize) : DEFAULT_TILE;
  }

  void zoomTo(int step, Vec anchor, bool wheel = false) {
    if (!wheel) {
      m_zoom.clearWheel();
    }

    m_zoom.setStep(step);
    const float size = sourceTileSize() * m_zoom.scale();
    if (size == m_tile) {
      return;
    }

    m_pan = MapZoom::anchored(center() + m_pan, anchor, size / m_tile) - center();
    m_tile = size;
    layoutScroll();
    refreshZoom();
  }

  void refreshZoom() {
    m_tools.at(2)->setToolTip(glacier::trFormat("Reset preview · {}% (Ctrl+0 for actual size)", m_zoom.percent()));
    m_tools.at(3)->setEnabled(m_zoom.step() > MapZoom::MINIMUM);
    m_tools.at(4)->setEnabled(m_zoom.step() < MapZoom::MAXIMUM);
  }

  void layoutTools() {
    if (m_controls == nullptr) {
      return;
    }

    const auto g = geometry();
    const Rect bar{.x = g.x + 4, .y = g.y + 4, .width = glacier::util::max(0.F, g.width - 8), .height = 28};
    const bool rtl = isRightToLeft();
    if (m_rtl != rtl) {
      cancelStroke();
      m_pointer = {.x = -1, .y = -1};

      for (auto* button : m_tools) {
        button->setHovered(false);
        button->setPressed(false);
      }
    }

    if (m_rtl != rtl || m_controls->geometry() != bar) {
      m_rtl = rtl;
      m_controls->setGeometry(bar);
    }
  }

  void refreshButtons() {
    refreshZoom();
    m_tools.at(0)->setEnabled(!m_path.steps.empty());
    m_tools.at(0)->setText(m_playing ? glacier::tr("Pause") : glacier::tr("Play"));
    m_tools.at(1)->setText(m_setting ? glacier::tr("Cancel") : glacier::tr("Set start"));
  }

  void resetPlayback() {
    m_playing = false;
    m_frameIndex = 0;
    m_tick = 0;
    m_pattern = m_path.start.graphic;
  }

  void resetView() {
    m_scroll.handle({.type = glacier::render::InputEventType::FocusLost}, m_pointer);
    cancelStroke();
    m_setting = false;
    m_origin.reset();
    m_zoom = MapZoom{};
    m_tile = sourceTileSize();
    m_pan = {};
    rebuild();
  }

  void rebuild() {
    m_path.build(m_route, m_origin);
    layoutScroll();
    m_unreachable = false;
    resetPlayback();
    if (m_controls != nullptr) {
      m_controls->setVisible(m_path.ready());
      refreshButtons();
    }
  }

  void tick() {
    if (!m_playing) {
      return;
    }

    const auto now = Clock::now();
    const auto elapsed = std::chrono::duration<double>(now - m_time).count();
    const int ticks = int(std::min(15., elapsed * 60));
    m_time += std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(ticks / 60.));
    for (int i = 0; i < ticks && m_playing; ++i) {
      const auto& step = m_path.steps[m_frameIndex];
      m_pattern.stepping = step.after.stepping;
      m_pattern.animationWait = (9 - step.after.speed) * 3;
      m_pattern.tick(step.kind == Kind::Move && step.after.walking);
      if (++m_tick >= step.duration) {
        m_tick = 0;
        if (step.kind == Kind::Blocked && !(m_route.contains("skippable") && m_route["skippable"] == true)) {
          m_playing = false;
        } else if (++m_frameIndex == int(m_path.steps.size())) {
          if (m_route.contains("repeat") && m_route["repeat"] == true) {
            m_frameIndex = 0;
          } else {
            m_playing = false;
          }
        }
      }
    }
  }

  static constexpr Vec facingVector(Direction direction, float length) {
    switch (direction) {
    case Direction::Right:
      return {.x = length, .y = 0.0F};
    case Direction::Left:
      return {.x = -length, .y = 0.0F};
    case Direction::Down:
      return {.x = 0.0F, .y = length};
    case Direction::Up:
      return {.x = 0.0F, .y = -length};
    case Direction::Retain:
      return {};
    }

    return {};
  }

  Vec pathPoint(const Path::Step& step, float t) const {
    const auto a = position(step.before.at);
    const auto b = position(step.kind == Kind::Blocked ? step.target : step.after.at);
    if (step.kind == Kind::Turn) {
      const auto dir = static_cast<Direction>(step.after.direction);
      return a + facingVector(dir, m_tile * .45f);
    }

    if (step.kind == Kind::Wait) {
      return a + Vec{-m_tile * .25f, -m_tile * .25f};
    }

    if (step.kind == Kind::Unknown) {
      return a + Vec{m_tile * .25f, -m_tile * .25f};
    }

    const float lift = step.kind == Kind::Jump ? 4 * t * (1 - t) * std::max(m_tile * .5f, std::hypot(b.x - a.x, b.y - a.y) * .25f) : 0;
    if (step.kind == Kind::Blocked) {
      t *= .45f / std::max(1.f, std::hypot(b.x - a.x, b.y - a.y) / m_tile);
    }

    return {std::lerp(a.x, b.x, t), std::lerp(a.y, b.y, t) - lift};
  }

  void cancelStroke() {
    m_down = 0;
    m_drag = false;
    m_stroke.clear();
    m_points.clear();
  }

  void extendStroke(Point target) {
    if (target == m_lastSample || !m_path.inside(target)) {
      return;
    }

    m_lastSample = target;
    auto codes = m_path.pathFrom(m_pen, target);
    m_unreachable = codes.empty() && target != m_pen.at;
    for (const int value : codes) {
      const auto delta = Path::displacement(static_cast<EventCode>(value));
      m_pen.at.x += delta.x;
      m_pen.at.y += delta.y;
      m_points.push_back(m_pen.at);
      m_stroke.push_back(value);
    }
  }

  // An engine movement step is atomic. Project onto the rendered trace,
  // then snap to the nearer of its two command boundaries.
  int traceAt(Vec pos, bool boundary) const {
    float best = std::max(6.f, m_tile * .2f);
    int hit = -1;
    for (int i = 0; i < int(m_path.steps.size()); ++i) {
      const auto& step = m_path.steps[i];
      if (step.kind == Kind::Other) {
        continue;
      }

      const auto a = position(step.before.at);
      const auto b = pathPoint(step, 1);
      const int samples = step.kind == Kind::Jump ? std::clamp(int(std::hypot(a.x - b.x, a.y - b.y) / 4), 12, 256) : 1;
      Vec start = a;
      for (int j = 1; j <= samples; ++j) {
        const auto end = pathPoint(step, float(j) / samples);
        const auto v = end - start;
        const auto delta = pos - start;
        const float length = v.x * v.x + v.y * v.y;
        const float t = length > 0 ? std::clamp((delta.x * v.x + delta.y * v.y) / length, 0.f, 1.f) : 1.f;
        const float distance = std::hypot(delta.x - v.x * t, delta.y - v.y * t);
        const int candidate = i + int(boundary && (j - 1 + t) * 2 >= samples);
        if (distance < best || (distance == best && (hit < 0 || std::abs(candidate - m_insert) < std::abs(hit - m_insert)))) {
          hit = candidate;
          best = distance;
        }

        start = end;
      }
    }

    return hit;
  }

  int insertionAt(Vec pos) const {
    if (const int hit = traceAt(pos, true); hit >= 0) {
      return hit;
    }

    const auto point = tileAt(pos);
    int nearest = -1;
    for (int i = 0; i <= int(m_path.steps.size()); ++i) {
      if (m_path.stateAt(i).at == point && (nearest < 0 || std::abs(i - m_insert) < std::abs(nearest - m_insert))) {
        nearest = i;
      }
    }

    return nearest >= 0 ? nearest : m_insert;
  }

  void requestPlacement() {
    m_unreachable = false;
    m_setting = false;
    m_playing = false;
    refreshButtons();

    if (const int hit = traceAt(m_pointer, true); hit >= 0) {
      placementRequested.emit(hit, {}, m_pointer);
      return;
    }

    const auto point = tileAt(m_pointer);
    if (!m_path.inside(point)) {
      return;
    }

    const int index = insertionAt(m_pointer);
    auto moves = m_path.pathTo(index, point);
    if (moves.empty() && m_path.stateAt(index).at != point) {
      m_unreachable = true;
      return;
    }

    placementRequested.emit(index, std::move(moves), m_pointer);
  }

  void click(bool shift) {
    const auto point = tileAt(m_pointer);
    if (!m_path.inside(point)) {
      return;
    }

    m_unreachable = false;
    if (m_setting) {
      setStartOverride(point);
      return;
    }

    const int hit = traceAt(m_pointer, false);
    if (hit >= 0) {
      stepSelected.emit(hit, shift);
      return;
    }

    auto codes = m_path.pathTo(m_insert, point);
    if (!codes.empty()) {
      movesRequested.emit(std::move(codes));
    } else {
      m_unreachable = point != m_path.stateAt(m_insert).at;
    }
  }

  Parallax m_parallax;

  void paintMap(Renderer& renderer) {
    const auto& map = *m_path.map();
    const auto area = visibleArea();
    const auto origin = cell({});
    const glacier::Rect bounds{.x = origin.x, .y = origin.y, .width = static_cast<float>(m_path.width()) * m_tile, .height = static_cast<float>(m_path.height()) * m_tile};
    renderer.drawRectFilled(bounds, Color::fromHex(0));
    m_parallax.paint(renderer, map.source(), map.path, bounds, area, m_tile / static_cast<float>(map.tiles.tileSize), false, 0);
    const auto first = tileAt({area.x, area.y});
    const auto last = tileAt({area.right(), area.bottom()});
    for (int y = std::max(0, first.y); y <= std::min(last.y, m_path.height() - 1); ++y) {
      for (int x = std::max(0, first.x); x <= std::min(last.x, m_path.width() - 1); ++x) {
        const auto rect = cell({x, y});
        const int i = y * m_path.width() + x;
        for (bool upper : {false, true}) {
          for (int layer = 0; layer < 4; ++layer) {
            if (!upper && layer == 2) {
              const auto& shadows = map.layers[4].cells();
              if (size_t(i) < shadows.size()) {
                for (int j = 0; j < 4; ++j) {
                  if (shadows[i] & (1 << j)) {
                    renderer.drawRectFilled({rect.x + (j % 2) * m_tile / 2, rect.y + (j / 2) * m_tile / 2, m_tile / 2, m_tile / 2}, Color::fromHex(0, .5f));
                  }
                }
              }

              if (y > 0 && map.tiles.isTable(map.layers[1].cells()[i - m_path.width()])) {
                map.tiles.paintTableEdge(renderer, rect, map.layers[1].cells()[i - m_path.width()], map.layers[0].cells()[i], map.layers[1].cells()[i]);
              }
            }

            const auto id = map.layers[layer].cells()[i];
            if (id && map.tiles.isUpper(id) == upper) {
              map.tiles.paint(renderer, rect, id, 0);
            }
          }
        }

        const bool occupied = m_path.blocked({x, y});
        const bool down = map.passage(x, y, 1);
        const bool left = map.passage(x, y, 2);
        const bool right = map.passage(x, y, 4);
        const bool up = map.passage(x, y, 8);
        renderer.drawRectFilled(rect, Color::fromHex(0, 140.f / 255));
        const auto red = Color::fromHex(0xff5a5a, 150.f / 255);
        if (!(left || right || up || down)) {
          renderer.drawRectFilled(rect, Color::fromHex(0xc82828, 70.f / 255));
          const auto mark = rect.inset(glacier::Margins::uniform(m_tile * .3f));
          renderer.drawLine({mark.x, mark.y}, {mark.right(), mark.bottom()}, red);
          renderer.drawLine({mark.right(), mark.y}, {mark.x, mark.bottom()}, red);
        } else {
          constexpr float edge = 2.25f;
          if (!left) {
            renderer.drawRectFilled({rect.x, rect.y, edge, m_tile}, red);
          }

          if (!right) {
            renderer.drawRectFilled({rect.right() - edge, rect.y, edge, m_tile}, red);
          }

          if (!up) {
            renderer.drawRectFilled({rect.x, rect.y, m_tile, edge}, red);
          }

          if (!down) {
            renderer.drawRectFilled({rect.x, rect.bottom() - edge, m_tile, edge}, red);
          }
        }

        if (occupied) {
          renderer.drawRect(rect.inset(glacier::Margins::uniform(m_tile * .15f)), Color::fromHex(0xc82828, 90.f / 255), red, m_tile * .1f, 1.5f);
        }
      }
    }
  }

  float traceWidth() const {
    return std::max(2.f, m_tile * .08f);
  }

  static void arrow(Renderer& renderer, Vec tip, Vec direction, float size, Color color) {
    const Vec base = tip - Vec{direction.x * size, direction.y * size};
    const Vec flank{-direction.y * size * .6f, direction.x * size * .6f};
    const auto vertex = [&](Vec p) {
      return glacier::render::Vertex2D{p, {}, color.toABGR32()};
    };

    renderer.drawImageQuad({vertex(tip), vertex(base + flank), vertex(base - flank), vertex(tip)}, {});
  }

  void paintSteps(Renderer& renderer, bool playback) const {
    using Backend = glacier::render::BackendType;
    const auto backend = renderer.device().backendType();
    const bool rgba8 = backend == Backend::OpenGL || backend == Backend::Vulkan || backend == Backend::Direct3D11 || backend == Backend::Direct3D12;
    const int active = activeStep();
    const int last = std::max(m_end, m_selected);
    std::size_t waitLayers = 0;
    bool wasSelected = false;

    for (std::size_t index = 0; index < m_path.steps.size(); ++index) {
      const int row = static_cast<int>(index);
      const auto& step = m_path.steps.at(index);
      const bool selected = playback ? row == active : row >= m_selected && row <= last;
      if (step.kind != Kind::Wait || selected != wasSelected || row == m_frameIndex) {
        waitLayers = 0;
      }

      wasSelected = selected;
      // Consecutive waits draw the same clock in place. Repeated source-over blending
      // moves each 8-bit channel monotonically to a fixed value in at most 255 changes.
      if (rgba8 && step.kind == Kind::Wait && ++waitLayers > std::numeric_limits<std::uint8_t>::max()) {
        continue;
      }

      paintStep(renderer, row, playback, selected);
    }
  }

  void paintStep(Renderer& renderer, int row, bool playback, bool selected) const {
    const auto& step = m_path.steps.at(static_cast<std::size_t>(row));
    constexpr auto complete = Color::fromHex(0x5adcaa);
    constexpr auto current = Color::fromHex(0xffd246);
    constexpr auto pending = Color::fromHex(0x6ec8ff);
    auto color = row < m_frameIndex ? complete : pending;
    if (selected) {
      color = playback ? glacier::util::colorLerp(current, complete, float(m_tick) / std::max(1, step.duration)) : current;
    }

    if (selected) {
      renderer.drawRectBorder(cell(step.after.at), color, traceWidth());
    }

    if (step.kind == Kind::Other) {
      return;
    }

    const auto outline = Color::fromHex(0, 200.f / 255);
    const auto a = position(step.before.at);
    const auto b = pathPoint(step, 1);
    const float line = traceWidth() * (selected ? 1.6f : 1.f);
    if (step.kind == Kind::Wait) {
      const float r = m_tile * .14f;
      renderer.drawRectBorder({b.x - r, b.y - r, 2 * r, 2 * r}, color, line * .6f, r);
      renderer.drawLine(b, {b.x, b.y - r * .7f}, color, line * .6f);
      renderer.drawLine(b, {b.x + r * .5f, b.y}, color, line * .6f);
    } else if (step.kind == Kind::Unknown) {
      const float r = std::max(8.f, m_tile * .2f);
      const Rect badge{b.x - r, b.y - r, 2 * r, 2 * r};
      renderer.drawRect(badge, Color::fromHex(0xdc96ff, selected ? 1.f : .85f), selected ? color : outline, r, selected ? line : 1.f);
      renderer.drawText(glacier::util::centerTextInRect(badge, renderer.measureText("?"), 0, 0), "?", Color::fromHex(0));
    } else if (step.kind == Kind::Jump) {
      const float height = (a.y + b.y - 2 * pathPoint(step, .5f).y) * 2 / 3;
      const auto control = [&](float t) {
        return Vec{std::lerp(a.x, b.x, t), std::lerp(a.y, b.y, t) - height};
      };

      renderer.drawBezier(a, control(1.f / 3), control(2.f / 3), b, outline, line + 2);
      renderer.drawBezier(a, control(1.f / 3), control(2.f / 3), b, color, line);
      renderer.drawRectFilled({b.x - line, b.y - line, 2 * line, 2 * line}, color, line);
    } else if (step.kind == Kind::Blocked) {
      const float r = m_tile * .15f;
      for (float dy : {-r, r}) {
        renderer.drawLine(b - Vec{r, dy}, b + Vec{r, dy}, Color::fromHex(0xff5050), line * 1.4f);
      }
    } else {
      const float d = std::max(.01f, std::hypot(b.x - a.x, b.y - a.y));
      const Vec v{(b.x - a.x) / d, (b.y - a.y) / d};
      if (step.kind == Kind::Move) {
        const auto end = pathPoint(step, .82f);
        renderer.drawLine(a, end, outline, line + 2);
        renderer.drawLine(a, end, color, line);
        arrow(renderer, pathPoint(step, .92f), v, m_tile * .22f, color);
      } else {
        arrow(renderer, b, v, m_tile * .2f, color);
      }
    }
  }

  void paintActor(Renderer& renderer, float opacity) const {
    const bool active = m_frameIndex < int(m_path.steps.size());
    const auto state = active && (m_tick || m_playing) ? m_path.steps[m_frameIndex].after : m_path.stateAt(m_frameIndex);
    const auto& tiles = m_path.map()->tiles;
    auto p = position(state.at);
    if (active) {
      const auto& step = m_path.steps[m_frameIndex];
      p = step.kind == Kind::Move || step.kind == Kind::Jump ? pathPoint(step, float(m_tick) / step.duration) : position(step.before.at);
    }

    const auto& graphic = state.graphic;
    if (!state.hidden && !graphic.sheet.isNull()) {
      auto uv = graphic.source;
      uv.y += (state.direction - graphic.initialDirection) / 2 * uv.height;
      uv.x += ((m_pattern.pattern == 3 ? 1 : m_pattern.pattern) - graphic.initialPattern) * uv.width;
      const float scale = m_tile / tiles.tileSize;
      const float width = graphic.sheet.width() * uv.width * scale;
      const float height = graphic.sheet.height() * uv.height * scale;
      renderer.drawImageRegion({p.x - width / 2, p.y + m_tile / 2 - height, width, height}, graphic.sheet, uv, opacity);
    } else if (!state.hidden && graphic.tileId) {
      graphic.paintPreview(renderer, tiles, bounds(p), 0);
    } else {
      const float radius = m_tile * .3f;
      const auto shade = Color::fromHex(0, opacity * .78f);
      renderer.drawRect({p.x - radius, p.y - radius, 2 * radius, 2 * radius}, Color::fromHex(0x5adc78, opacity), shade, radius, 1.5f);
      const auto dir = static_cast<Direction>(state.direction);
      const auto facing = facingVector(dir, 1.0F);
      arrow(renderer, p + Vec{facing.x * radius * 1.4f, facing.y * radius * 1.4f}, facing, radius * .7f, shade);
    }
  }

  Path m_path;
  Json m_route;
  glacier::JsonLayout* m_controls{};
  glacier::ScopedConnection m_translation;
  bool m_rtl{};
  std::optional<Point> m_origin;
  std::array<glacier::PushButton*, 5> m_tools{};
  glacier::ScrollViewport m_scroll;
  Vec m_pan{};
  Vec m_previous{};
  Vec m_pointer{-1, -1};
  Vec m_press{};
  MapZoom m_zoom;
  float m_tile = DEFAULT_TILE;
  int m_strokeIndex{};
  Path::State m_pen;
  Point m_lastSample{};
  std::vector<Point> m_points;
  std::vector<int> m_stroke;
  int m_down{};
  bool m_drag{};
  bool m_setting{};
  bool m_unreachable{};
  int m_selected = -1;
  int m_end = -1;
  int m_insert{};
  int m_tick{};
  int m_frameIndex{};
  bool m_playing{};
  EventGraphic m_pattern;
  Clock::time_point m_time;
};
} // namespace editor
