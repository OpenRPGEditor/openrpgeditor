#pragma once

#include "Editor/App/ButtonInput.hpp"
#include "Editor/Map/Checkerboard.hpp"
#include "Editor/Map/Commands/MovementRoutePath.hpp"
#include <chrono>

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
  MovementRoutePreview() {
    for (auto& button : m_tools)
      button = emplaceChild<glacier::PushButton>();
    m_tools[0]->clicked.connect([this] {
      if (m_frameIndex >= int(m_path.steps.size()))
        resetPlayback();
      m_playing = !m_playing;
      m_time = Clock::now();
    });
    m_tools[1]->clicked.connect([this] {
      resetPlayback();
      m_setting = !m_setting;
      m_unreachable = false;
    });
    m_tools[2]->clicked.connect([this] { resetView(); });
    m_tools[3]->clicked.connect([this] { zoom(-6, center()); });
    m_tools[4]->clicked.connect([this] { zoom(6, center()); });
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
  void setRoute(const Json& route, int selectedBegin, int selectedEnd, int insertAt) {
    m_selected = selectedBegin;
    m_end = selectedEnd;
    m_insert = insertAt;
    if (m_route != route) {
      m_route = route;
      rebuild();
    }
  }
  glacier::Signal<int, bool> stepSelected;
  glacier::Signal<std::vector<int>> movesRequested;

  bool handle(const glacier::render::InputEvent& e) {
    using enum glacier::render::InputEventType;
    if (!isVisible() || !isEnabled() || !m_path.ready())
      return false;
    layoutTools();
    if (e.type == MouseLeave || e.type == FocusLost || e.type == KeyEscape) {
      m_down = 0;
      m_pointer = {-1, -1};
      if (e.type == KeyEscape && m_setting) {
        m_setting = false;
        return true;
      }
    }
    if (e.type == MouseDown || e.type == MouseUp || e.type == MouseMove)
      m_pointer = {e.x, e.y};
    for (auto* button : m_tools)
      if (handleButton(*button, e))
        return true;
    const bool inside = view().contains(m_pointer);
    if (e.type == MouseWheel && inside) {
      zoom(e.y * 6, m_pointer);
      return true;
    }
    if (e.type == MouseDown && inside && e.button >= 1 && e.button <= 3) {
      m_down = e.button;
      m_press = m_pointer;
      m_previous = m_pan;
      m_drag = false;
      return true;
    }
    if (m_down && e.type == MouseMove) {
      if (m_down == 1 && e.leftButtonHeld == false) {
        m_down = 0;
        return false;
      }
      auto delta = m_pointer - m_press;
      if (std::hypot(delta.x, delta.y) > 4)
        m_drag = true;
      if (m_drag) {
        m_pan = m_previous + delta;
        limitPan();
      }
      return true;
    }
    if (e.type == MouseUp && e.button == m_down && m_down) {
      const bool choose = m_down == 1 && !m_drag && inside;
      m_down = 0;
      if (choose)
        click(e.shift);
      return true;
    }
    return false;
  }

  void render(Renderer& renderer, const glacier::Theme& theme) override {
    using namespace glacier;
    if (!isVisible())
      return;
    const auto g = geometry();
    const auto& palette = theme.palette;
    renderer.pushClipRect(g);
    renderer.drawRect(g, palette.surface, palette.border, 5);
    if (!m_path.ready()) {
      const auto message = tr("Open a map to preview this route.");
      renderer.drawText(util::centerTextInRect(g, renderer.measureText(message), 0, 0), message, palette.textSecondary);
      renderer.popClipRect();
      return;
    }
    layoutTools();
    tick();
    limitPan();
    for (auto* button : m_tools)
      button->render(renderer, theme);
    const auto area = view();
    renderer.pushClipRect(area);
    paintMap(renderer);
    const auto hovered = area.contains(m_pointer) ? tileAt(m_pointer) : Point{-1, -1};
    if (m_path.inside(hovered))
      renderer.drawRect(cell(hovered), Color::fromHex(0xffffff, .1f), palette.accent, 2);
    renderer.drawRectBorder(cell(m_path.start.at), Color::fromHex(0x63e391), 2, 4);
    for (size_t i = 0; i < m_path.steps.size(); ++i)
      paintStep(renderer, int(i));
    paintActor(renderer);
    renderer.popClipRect();
    const auto message = m_unreachable                ? tr("No path to this tile.")
                         : m_setting                  ? tr("Click the starting tile.")
                         : m_playing                  ? trFormat("Step {} of {}", m_frameIndex + 1, m_path.steps.size())
                         : !m_path.known && !m_origin ? tr("Choose a start or click to add moves.")
                                                      : tr("Click to add moves. Drag to pan.");
    renderer.drawText({g.x + 7, g.bottom() - 22}, message, m_unreachable ? palette.warning : palette.textSecondary);
    renderer.popClipRect();
  }

private:
  Rect view() const {
    auto g = geometry();
    return {g.x + 2, g.y + 36, std::max(0.f, g.width - 4), std::max(0.f, g.height - 63)};
  }
  Vec center() const { return glacier::util::rectCenter(view()); }
  Vec position(Point p) const { return center() + m_pan + Vec{float(p.x - m_path.start.at.x) * m_tile, float(p.y - m_path.start.at.y) * m_tile}; }
  Point tileAt(Vec point) const {
    const auto origin = position({});
    return {int(std::floor((point.x - origin.x) / m_tile + .5f)), int(std::floor((point.y - origin.y) / m_tile + .5f))};
  }
  Rect bounds(Vec p) const { return {p.x - m_tile / 2, p.y - m_tile / 2, m_tile, m_tile}; }
  Rect cell(Point p) const { return bounds(position(p)); }
  void limitPan() {
    const auto p = m_path.start.at;
    m_pan.x = std::clamp(m_pan.x, (p.x - m_path.width() + 1) * m_tile, p.x * m_tile);
    m_pan.y = std::clamp(m_pan.y, (p.y - m_path.height() + 1) * m_tile, p.y * m_tile);
  }
  void zoom(float amount, Vec anchor) {
    const float size = std::clamp(m_tile + amount, 12.f, 96.f);
    const auto delta = anchor - center() - m_pan;
    m_pan = m_pan + Vec{delta.x * (1 - size / m_tile), delta.y * (1 - size / m_tile)};
    m_tile = size;
    limitPan();
  }
  void layoutTools() {
    using namespace glacier;
    const auto g = geometry();
    const float w = (g.width - 84) / 3;
    float x = g.x + 4;
    for (int i = 0; i < 5; ++i) {
      const float width = i < 3 ? w : 28;
      m_tools[i]->setGeometry({x, g.y + 4, width, 28});
      x += width + 5;
    }
    m_tools[0]->setEnabled(!m_path.steps.empty());
    m_tools[0]->setText(m_playing ? tr("Pause") : tr("Play"));
    m_tools[1]->setText(m_setting ? tr("Cancel") : tr("Set start"));
    m_tools[2]->setText(tr("Reset"));
    m_tools[3]->setText("-");
    m_tools[4]->setText("+");
  }
  void resetPlayback() {
    m_playing = false;
    m_frameIndex = 0;
    m_tick = 0;
    m_pattern = m_path.start.graphic;
  }
  void resetView() {
    m_down = 0;
    m_setting = false;
    m_origin.reset();
    m_tile = 32;
    m_pan = {};
    rebuild();
  }
  void rebuild() {
    m_path.build(m_route, m_origin);
    for (auto* button : m_tools)
      button->setVisible(m_path.ready());
    m_unreachable = false;
    resetPlayback();
  }
  void tick() {
    if (!m_playing)
      return;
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
          if (m_route.contains("repeat") && m_route["repeat"] == true)
            m_frameIndex = 0;
          else
            m_playing = false;
        }
      }
    }
  }
  Vec pathPoint(const Path::Step& step, float t) const {
    const auto a = position(step.before.at);
    const auto b = position(step.kind == Kind::Blocked ? step.target : step.after.at);
    if (step.kind == Kind::Turn) {
      const int dir = step.after.direction;
      return a + Vec{((dir == 6) - (dir == 4)) * m_tile * .4f, ((dir == 2) - (dir == 8)) * m_tile * .4f};
    }
    if (step.kind == Kind::Wait)
      return a + Vec{-m_tile * .28f, -m_tile * .28f};
    if (step.kind == Kind::Unknown)
      return a + Vec{m_tile * .28f, -m_tile * .28f};
    const float lift = step.kind == Kind::Jump ? 4 * t * (1 - t) * std::max(m_tile * .5f, std::hypot(b.x - a.x, b.y - a.y) * .25f) : 0;
    if (step.kind == Kind::Blocked)
      t *= .45f / std::max(1.f, std::hypot(b.x - a.x, b.y - a.y) / m_tile);
    return {std::lerp(a.x, b.x, t), std::lerp(a.y, b.y, t) - lift};
  }
  void click(bool shift) {
    const auto point = tileAt(m_pointer);
    if (!m_path.inside(point))
      return;
    m_unreachable = false;
    if (m_setting) {
      m_origin = point;
      m_setting = false;
      m_pan = {};
      rebuild();
      return;
    }
    float best = std::max(5.f, m_tile * .2f);
    int hit = -1;
    for (size_t i = 0; i < m_path.steps.size(); ++i) {
      const auto& step = m_path.steps[i];
      if (step.kind == Kind::Other)
        continue;
      const auto a = position(step.before.at);
      const auto b = position(step.after.at);
      const int samples = step.kind == Kind::Jump ? std::clamp(int(std::hypot(a.x - b.x, a.y - b.y) / 4), 12, 256) : 10;
      for (int j = 1; j <= samples; ++j) {
        const auto offset = pathPoint(step, float(j) / samples) - m_pointer;
        const auto d = std::hypot(offset.x, offset.y);
        if (d <= best) {
          best = d;
          hit = int(i);
        }
      }
    }
    if (hit >= 0) {
      stepSelected.emit(hit, shift);
      return;
    }
    auto codes = m_path.pathTo(m_insert, point);
    if (!codes.empty())
      movesRequested.emit(std::move(codes));
    else
      m_unreachable = point != m_path.stateAt(m_insert).at;
  }

  void paintMap(Renderer& renderer) const {
    using namespace glacier;
    const auto& map = *m_path.map();
    const auto area = view();
    const auto origin = cell({});
    paintCheckerboard(renderer, {origin.x, origin.y, m_path.width() * m_tile, m_path.height() * m_tile}, area);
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
                for (int j = 0; j < 4; ++j)
                  if (shadows[i] & (1 << j))
                    renderer.drawRectFilled({rect.x + (j % 2) * m_tile / 2, rect.y + (j / 2) * m_tile / 2, m_tile / 2, m_tile / 2}, Color::fromHex(0, .5f));
              }
              if (y > 0 && map.tiles.isTable(map.layers[1].cells()[i - m_path.width()]))
                map.tiles.paintTableEdge(renderer, rect, map.layers[1].cells()[i - m_path.width()], map.layers[0].cells()[i], map.layers[1].cells()[i]);
            }
            const auto id = map.layers[layer].cells()[i];
            if (id && map.tiles.isUpper(id) == upper)
              map.tiles.paint(renderer, rect, id, 0);
          }
        }
        const bool occupied = m_path.blocked({x, y});
        const bool down = map.passage(x, y, 1);
        const bool left = map.passage(x, y, 2);
        const bool right = map.passage(x, y, 4);
        const bool up = map.passage(x, y, 8);
        const bool blocked = occupied || !(left || right || up || down);
        renderer.drawRect(rect, blocked ? Color::fromHex(0x561423, .48f) : Color::fromHex(0x051324, .32f), Color::fromHex(0, .23f));
        const auto red = Color::fromHex(0xff7878, .58f);
        if (blocked) {
          const auto mark = rect.inset(Margins::uniform(m_tile * .24f));
          renderer.drawLine({mark.x, mark.y}, {mark.right(), mark.bottom()}, red);
          renderer.drawLine({mark.right(), mark.y}, {mark.x, mark.bottom()}, red);
        } else {
          if (!left)
            renderer.drawRectFilled({rect.x, rect.y, 2, m_tile}, red);
          if (!right)
            renderer.drawRectFilled({rect.right() - 2, rect.y, 2, m_tile}, red);
          if (!up)
            renderer.drawRectFilled({rect.x, rect.y, m_tile, 2}, red);
          if (!down)
            renderer.drawRectFilled({rect.x, rect.bottom() - 2, m_tile, 2}, red);
        }
      }
    }
    for (size_t i = 0; i < map.actors.size() && i < map.graphics.size(); ++i) {
      const auto& actor = map.actors[i];
      if (actor.id != m_path.eventId())
        map.graphics[i].paintPreview(renderer, map.tiles, cell({actor.x, actor.y}), 0);
    }
  }
  void paintStep(Renderer& renderer, int i) const {
    const auto& step = m_path.steps[i];
    if (step.kind == Kind::Other)
      return;
    const bool selected = (i >= m_selected && i <= std::max(m_end, m_selected)) || (m_playing && i == m_frameIndex);
    const auto color = Color::fromHex(step.kind == Kind::Blocked ? 0xff616b : selected ? 0xffd36a : 0x7cdeff);
    const auto a = position(step.before.at);
    const auto b = pathPoint(step, 1);
    const float line = selected ? 3.5f : 2;
    const float size = std::clamp(m_tile * .2f, 4.f, 10.f);
    if (step.kind == Kind::Wait || step.kind == Kind::Unknown) {
      renderer.drawRectFilled({b.x - 8, b.y - 8, 16, 16}, Color::fromHex(0x192833), 8);
      if (step.kind == Kind::Unknown)
        renderer.drawText({b.x - 4, b.y - 10}, "?", color);
      else {
        renderer.drawRectBorder({b.x - 7, b.y - 7, 14, 14}, color, 1, 7);
        renderer.drawLine({b.x, b.y - 5}, b, color);
        renderer.drawLine(b, {b.x + 3, b.y}, color);
      }
    } else if (step.kind == Kind::Jump) {
      const float height = (a.y + b.y - 2 * pathPoint(step, .5f).y) * 2 / 3;
      renderer.drawBezier(a, {std::lerp(a.x, b.x, 1.f / 3), std::lerp(a.y, b.y, 1.f / 3) - height}, {std::lerp(a.x, b.x, 2.f / 3), std::lerp(a.y, b.y, 2.f / 3) - height}, b, color, line);
      renderer.drawRectFilled({b.x - 3, b.y - 3, 6, 6}, color, 3);
    } else if (step.kind == Kind::Blocked) {
      renderer.drawLine(b - Vec{size, size}, b + Vec{size, size}, color, line);
      renderer.drawLine(b - Vec{size, -size}, b + Vec{size, -size}, color, line);
    } else {
      const float d = std::max(.01f, std::hypot(b.x - a.x, b.y - a.y));
      const Vec v{(b.x - a.x) / d, (b.y - a.y) / d};
      const auto head = step.kind == Kind::Turn ? a + Vec{v.x * m_tile * .4f, v.y * m_tile * .4f} : pathPoint(step, .8f);
      const auto base = head - Vec{v.x * size, v.y * size};
      const Vec side{-v.y * size * .7f, v.x * size * .7f};
      if (step.kind == Kind::Move)
        renderer.drawLine(a, b, color, line);
      renderer.drawLine(head, base - side, color, line);
      renderer.drawLine(head, base + side, color, line);
    }
  }
  void paintActor(Renderer& renderer) const {
    const bool active = m_frameIndex < int(m_path.steps.size());
    const auto state = active && (m_tick || m_playing) ? m_path.steps[m_frameIndex].after : m_path.stateAt(m_frameIndex);
    const auto& tiles = m_path.map()->tiles;
    auto p = position(state.at);
    if (active) {
      const auto& step = m_path.steps[m_frameIndex];
      p = step.kind == Kind::Move || step.kind == Kind::Jump ? pathPoint(step, float(m_tick) / step.duration) : position(step.before.at);
    }
    auto graphic = state.graphic;
    graphic.direction = state.direction;
    graphic.pattern = m_pattern.pattern;
    if (!state.hidden && (graphic.tileId || !graphic.sheet.isNull()))
      graphic.paintPreview(renderer, tiles, bounds(p), 0);
    else
      renderer.drawRect({p.x - 5, p.y - 5, 10, 10}, Color::fromHex(0x57ebba), Color::fromHex(0x10292c), 5);
  }

  Path m_path;
  Json m_route;
  std::optional<Point> m_origin;
  std::array<glacier::PushButton*, 5> m_tools{};
  Vec m_pan{};
  Vec m_previous{};
  Vec m_pointer{-1, -1};
  Vec m_press{};
  float m_tile = 32;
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
