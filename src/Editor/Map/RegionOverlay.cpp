#include "Editor/Map/RegionOverlay.hpp"
#include "Editor/Map/RegionTile.hpp"
#include <algorithm>
#include <cmath>

namespace editor {
void RegionOverlay::cancel() {
  m_candidate = -1;
  m_move.reset();
  m_reshape.reset();
  m_selection.reset();
  m_selectionStart.reset();
  m_hover.reset();
  m_points.clear();
  m_cursor.reset();
  m_preview.clear();
}

void RegionOverlay::updatePreview(const MapDocument& document, std::optional<RegionPoint> cursor) {
  m_cursor = cursor;
  bool append = cursor && !m_points.empty() && *cursor != m_points.back();
  if (append) {
    m_points.push_back(*cursor);
  }

  m_preview = RegionPolygon::rasterize(m_points, document.width, document.height);
  if (append) {
    m_points.pop_back();
  }
}

void RegionOverlay::preparePips(const MapDocument& document, int brush) {
  if (!m_outlines.update(document) && m_pipBrush == brush) {
    return;
  }

  m_pipBrush = brush;
  m_pips.clear();
  if (!brush) {
    return;
  }

  m_pips.resize(document.height + 1);
  auto rings = m_outlines.rings();
  for (size_t r = 0; r < rings.size(); ++r) {
    if (rings[r].id != brush) {
      continue;
    }

    auto vertices = m_outlines.vertices(rings[r]);
    for (size_t i = 0; i < vertices.size(); ++i) {
      auto a = vertices[i], b = vertices[(i + 1) % vertices.size()];
      m_pips[a.y].push_back({r, i, {float(a.x), float(a.y)}, false});
      if (std::abs(a.x - b.x) + std::abs(a.y - b.y) >= 2) {
        m_pips[(a.y + b.y) / 2].push_back({r, i, {(a.x + b.x) * .5f, (a.y + b.y) * .5f}, true});
      }
    }
  }
}

const RegionOverlay::Pip* RegionOverlay::hitPip(float x, float y, float tile) const {
  const Pip* found = nullptr;
  float distance = glacier::util::min(.34f, 8.f / tile);
  distance *= distance;
  for (int j = glacier::util::max(0, int(y) - 1); j <= glacier::util::min(int(y) + 1, int(m_pips.size()) - 1); ++j) {
    for (const auto& pip : m_pips[j]) {
      float dx = x - pip.point.x, dy = y - pip.point.y;
      const float squared = dx * dx + dy * dy;
      // A diagonal contact has two coincident corners. Prefer the island
      // approached from inside its incident tile.
      bool inside = false;
      if (found && squared == distance && !pip.edge) {
        auto v = m_outlines.vertices(m_outlines.rings()[pip.ring]);
        auto a = v[pip.vertex], b = v[(pip.vertex + 1) % v.size()];
        inside = (dx < 0) == (b.x < a.x || b.y > a.y) && (dy < 0) == (b.y < a.y || b.x < a.x);
      }

      if (squared < distance || inside) {
        found = &pip;
        distance = dx * dx + dy * dy;
      }
    }
  }

  return found;
}

bool RegionOverlay::handleSelection(const glacier::render::InputEvent& event, MapDocument& document, RegionPoint cell) {
  using enum glacier::render::InputEventType;
  if (!m_selection->matches(document) || (event.type == MouseDown && event.button == 3)) {
    cancel();
    return true;
  }

  if (m_selectionStart) {
    if (event.type == MouseMove && event.leftButtonHeld == false) {
      cancel();
    } else if (event.type == MouseMove || (event.type == MouseUp && event.button == 1)) {
      m_selectionEnd = cell;
      if (event.type == MouseUp) {
        if (!m_selection->restrictTo(*m_selectionStart, m_selectionEnd)) {
          cancel();
        }

        m_selectionStart.reset();
      }
    }

    return event.type == MouseMove || event.type == MouseDown || event.type == MouseUp;
  }

  if (event.type == MouseDown && event.button == 1) {
    if (!event.shift && m_selection->covers(cell.x, cell.y)) {
      m_move.swap(m_selection);
      return true;
    }

    cancel();
  }

  return false;
}

bool RegionOverlay::handle(const glacier::render::InputEvent& e, MapDocument& document, int brush, glacier::Rect view, glacier::Vec2 origin, float tile) {
  using enum glacier::render::InputEventType;
  if (!enabled || brush < 0 || brush > 255 || document.width <= 0 || document.height <= 0 || tile <= 0 || !std::isfinite(tile)) {
    cancel();
    return false;
  }

  if (e.type == KeyEscape || e.type == FocusLost) {
    const bool consumed = active();
    cancel();
    return consumed;
  }

  if (e.type == MouseDown) {
    m_candidate = -1;
  }

  const bool pointer = e.type == MouseMove || e.type == MouseDown || e.type == MouseUp;
  const float x = pointer ? (e.x - origin.x) / tile : 0, y = pointer ? (e.y - origin.y) / tile : 0;
  if (!std::isfinite(x) || !std::isfinite(y)) {
    cancel();
    return true;
  }

  const bool inside = view.contains({e.x, e.y}) && x >= 0 && x <= document.width && y >= 0 && y <= document.height;
  const RegionPoint cell{int(glacier::util::clamp(x, 0.f, float(document.width - 1))), int(glacier::util::clamp(y, 0.f, float(document.height - 1)))};
  if (pointer) {
    if (inside) {
      m_hover = glacier::Vec2{x, y};
    } else {
      m_hover.reset();
    }
  }

  if (selecting()) {
    if (!m_selectionStart && e.type == MouseDown && inside) {
      m_press = {x, y};
    }

    if (!inside && !m_selectionStart && e.type == MouseDown) {
      return false;
    }

    if (handleSelection(e, document, cell)) {
      return true;
    }
  }

  if (m_candidate >= 0 || moving() || reshaping()) {
    if ((moving() && !m_move->matches(document)) || (reshaping() && !m_reshape->matches(document)) || (e.type == MouseMove && e.leftButtonHeld == false) || (e.type == MouseDown && e.button == 3)) {
      cancel();
      return true;
    }

    if (e.type == MouseMove || (e.type == MouseUp && e.button == 1)) {
      const int dx = int(std::round(glacier::util::clamp(x - m_press.x, -float(document.width), float(document.width))));
      const int dy = int(std::round(glacier::util::clamp(y - m_press.y, -float(document.height), float(document.height))));
      if (m_candidate >= 0 && (dx || dy)) {
        if (!m_move.emplace().begin(document, m_candidate)) {
          cancel();
          return true;
        }

        m_candidate = -1;
        m_points.clear();
        m_cursor.reset();
        m_preview.clear();
      }

      if (moving() || reshaping()) {
        auto drag = [&](auto& operation) {
          operation.translate(dx, dy);
          if (e.type == MouseUp) {
            operation.commit(document);
          }
        };

        if (moving()) {
          drag(*m_move);
        } else {
          drag(*m_reshape);
        }

        if (e.type == MouseUp) {
          cancel();
        }

        return true;
      }

      if (e.type == MouseUp) {
        m_candidate = -1;
      }
    }

    if (moving() || reshaping()) {
      return pointer;
    }

    if (e.type == KeyBackspace || e.type == KeyEnter) {
      m_candidate = -1;
    }
  }

  if (selecting()) {
    return pointer && inside;
  }

  auto finish = [&] {
    if (m_points.size() >= 3) {
      RegionPolygon::paint(document, m_points, brush);
      cancel();
    }
  };

  if (e.type == KeyEnter && active()) {
    finish();
    return true;
  }

  if (e.type == KeyBackspace && active()) {
    m_points.pop_back();
    updatePreview(document, std::nullopt);
    return true;
  }

  if (e.type != MouseDown && e.type != MouseMove && e.type != MouseUp) {
    return false;
  }

  if (!inside) {
    if (m_cursor) {
      updatePreview(document, std::nullopt);
    }

    return false;
  }

  RegionPoint point{int(std::round(x)), int(std::round(y))};
  if (e.type == MouseMove) {
    if (point != m_cursor) {
      updatePreview(document, point);
    }
  } else if (e.type == MouseDown && e.button == 3) {
    if (active()) {
      m_points.pop_back();
    }

    updatePreview(document, std::nullopt);
  } else if (e.type == MouseDown && e.button == 1) {
    if (!active() && !e.shift && brush && !document.editing()) {
      preparePips(document, brush);
      if (auto* pip = hitPip(x, y, tile)) {
        if (m_reshape.emplace().begin(document, m_outlines, m_outlines.rings()[pip->ring], pip->vertex, pip->edge)) {
          m_press = {x, y};
        } else {
          cancel();
        }

        return true;
      }
    }

    if (!active() && x < document.width && y < document.height && int64_t(document.width) * document.height == document.count && document.cells().size() == size_t(document.count)) {
      int index = int(y) * document.width + int(x);
      auto id = document.cells()[index];
      if (id && id <= 255 && (!isolate || !brush || id == brush)) {
        if (e.shift) {
          if (m_selection.emplace().begin(document, index)) {
            m_selectionStart = cell;
            m_selectionEnd = cell;
          } else {
            cancel();
          }

          return true;
        }

        m_candidate = index;
        m_press = {x, y};
      }
    }

    if (e.shift && !active()) {
      return true;
    }

    if (m_points.size() >= 3 && point == m_points.front()) {
      finish();
    } else {
      if (!active() || m_points.back() != point) {
        m_points.push_back(point);
      }

      updatePreview(document, point);
      if (e.clicks >= 2) {
        finish();
      }
    }
  }

  return true;
}

void RegionOverlay::paint(glacier::render::Renderer& renderer, const glacier::Theme& theme, const MapDocument& document, const RegionDefinitions& regions, int brush, glacier::Rect view,
                          glacier::Vec2 origin, float tile) {
  const int w = document.width, h = document.height;
  if (tile <= 0 || !std::isfinite(tile) || w <= 0 || h <= 0 || int64_t(w) * h != document.count || document.cells().size() != size_t(document.count)) {
    return;
  }

  if ((!enabled && active()) || (moving() && !m_move->matches(document)) || (reshaping() && !m_reshape->matches(document)) || (selecting() && !m_selection->matches(document))) {
    cancel();
  }

  // Keep the polygon cache available while its visual layer is hidden.
  // A freehand stroke changes every frame, so trace only its visible cells.
  const bool cached = enabled && !document.editing();
  if (cached) {
    preparePips(document, brush);
  }

  const int left = glacier::util::clamp(int(std::floor((view.x - origin.x) / tile)), 0, w);
  const int top = glacier::util::clamp(int(std::floor((view.y - origin.y) / tile)), 0, h);
  const int right = glacier::util::clamp(int(std::ceil((view.right() - origin.x) / tile)), 0, w);
  const int bottom = glacier::util::clamp(int(std::ceil((view.bottom() - origin.y) / tile)), 0, h);
  const auto pos = [&](RegionPoint p) {
    return glacier::Vec2{origin.x + p.x * tile, origin.y + p.y * tile};
  };

  auto tint = [&](int id) {
    auto color = regionColor(id);
    if (auto rgb = regions.color(id)) {
      color = glacier::Color::fromHex(*rgb, color.a);
    }

    if (highlight && id == brush && id) {
      color.a = .81f;
    }

    return color;
  };

  struct Label {
    std::string id;
    glacier::Size size{}, nameSize{};
    bool measured{};
  };

  std::array<Label, 256> labels;
  renderer.pushClipRect(view);
  const auto shadow = glacier::Color::fromHex(0, .77f);
  const auto white = glacier::Color::fromHex(0xffffff);
  auto caption = [&](glacier::Rect bounds, std::string_view text, glacier::Size size) {
    auto p = glacier::util::centerTextInRect(bounds, size, 0, 0);
    renderer.drawText({p.x + 1, p.y + 1}, text, shadow);
    renderer.drawText(p, text, white);
  };

  const auto valueAt = [&](int x, int y) -> int {
    if (reshaping()) {
      return m_reshape->at(document, x, y);
    }

    if (moving()) {
      return m_move->at(document, x, y);
    }

    return document.cells()[y * w + x];
  };

  auto marked = [&](int x, int y) {
    if (moving()) {
      return m_move->covers(x, y);
    }

    if (reshaping()) {
      return m_reshape->covers(x, y);
    }

    if (!selecting() || !m_selection->covers(x, y)) {
      return false;
    }

    if (!m_selectionStart) {
      return true;
    }

    return x >= glacier::util::min(m_selectionStart->x, m_selectionEnd.x) && x <= glacier::util::max(m_selectionStart->x, m_selectionEnd.x) &&
           y >= glacier::util::min(m_selectionStart->y, m_selectionEnd.y) && y <= glacier::util::max(m_selectionStart->y, m_selectionEnd.y);
  };

  for (int y = top; y < bottom; ++y) {
    for (int x = left; x < right; ++x) {
      const int index = y * w + x;
      const int id = valueAt(x, y);
      const bool moved = marked(x, y);
      if (!id || id > 255 || (isolate && brush && brush != id)) {
        continue;
      }

      glacier::Rect box{origin.x + x * tile, origin.y + y * tile, tile, tile};
      renderer.drawRectFilled(box, tint(id));
      if (moved) {
        renderer.drawRectFilled(box, glacier::Color::fromHex(0xffffff, .18f));
      }

      if (showOutlines || moved) {
        auto mask = cached ? m_outlines.edges(index) : uint8_t{};
        if (!cached) {
          const auto& cells = document.cells();
          if (!y || cells[index - w] != id) {
            mask |= 1;
          }

          if (x == w - 1 || cells[index + 1] != id) {
            mask |= 2;
          }

          if (y == h - 1 || cells[index + w] != id) {
            mask |= 4;
          }

          if (!x || cells[index - 1] != id) {
            mask |= 8;
          }
        }

        if (moving() || reshaping() || moved) {
          auto exposed = [&](int a, int b) {
            return moved ? !marked(a, b) : valueAt(a, b) != id;
          };

          mask = uint8_t(exposed(x, y - 1) | exposed(x + 1, y) << 1 | exposed(x, y + 1) << 2 | exposed(x - 1, y) << 3);
        }

        bool selected = moved || (highlight && id == brush);
        float thickness = selected ? glacier::util::min(tile / 4, 2.f) : 1.f;
        auto edge = glacier::Color::fromHex(0xffffff, selected ? .94f : .47f);
        if (moved) {
          edge = theme.palette.accent;
        }

        if (mask & 1) {
          renderer.drawRectFilled({box.x, box.y, tile, thickness}, edge);
        }

        if (mask & 2) {
          renderer.drawRectFilled({box.right() - thickness, box.y, thickness, tile}, edge);
        }

        if (mask & 4) {
          renderer.drawRectFilled({box.x, box.bottom() - thickness, tile, thickness}, edge);
        }

        if (mask & 8) {
          renderer.drawRectFilled({box.x, box.y, thickness, tile}, edge);
        }
      }

      if (tile < 13 || (!showIds && !showNames)) {
        continue;
      }

      auto& label = labels[id];
      const auto& name = regions.name(id);
      if (!label.measured) {
        label.measured = true;
        if (showIds) {
          label.id = std::to_string(id);
          label.size = renderer.measureText(label.id);
        }

        if (showNames && !name.empty()) {
          label.nameSize = renderer.measureText(name);
        }
      }

      bool named = showNames && !name.empty() && label.nameSize.width + 4 <= tile && label.nameSize.height + label.size.height + 4 <= tile;
      if (showIds && label.size.width + 2 <= tile && label.size.height + 2 <= tile) {
        auto bounds = box;
        if (named) {
          bounds.height -= label.nameSize.height;
        }

        caption(bounds, label.id, label.size);
      }

      if (named) {
        box.y += label.size.height;
        box.height -= label.size.height;
        caption(box, name, label.nameSize);
      }
    }
  }

  if (m_selectionStart) {
    auto a = *m_selectionStart, b = m_selectionEnd;
    auto p = pos({glacier::util::min(a.x, b.x), glacier::util::min(a.y, b.y)});
    glacier::Rect box{p.x, p.y, (std::abs(b.x - a.x) + 1) * tile, (std::abs(b.y - a.y) + 1) * tile};
    renderer.drawRectBorder(box, shadow, 3);
    renderer.drawRectBorder(box, white, 1);
  }

  auto dot = [&](glacier::Vec2 point, bool edge, bool hot) {
    float radius = glacier::util::min(tile * .24f, (edge ? 3.f : 4.f) + (hot ? 1.5f : 0.f));
    glacier::Rect box{origin.x + point.x * tile - radius, origin.y + point.y * tile - radius, 2 * radius, 2 * radius};
    renderer.drawRect(box, hot || edge ? theme.palette.accent : white, shadow, edge ? 1.f : radius, 1.5f);
  };

  if (reshaping()) {
    auto points = m_reshape->vertices();
    auto previous = points.back();
    for (auto point : points) {
      renderer.drawLine(pos(previous), pos(point), shadow, 3);
      renderer.drawLine(pos(previous), pos(point), white, 1);
      previous = point;
    }

    for (auto point : points) {
      dot({float(point.x), float(point.y)}, false, false);
    }
  } else if (cached && !active() && brush) {
    const auto* hot = m_hover ? hitPip(m_hover->x, m_hover->y, tile) : nullptr;
    for (int y = top; y <= bottom; ++y) {
      for (const auto& pip : m_pips[y]) {
        if (pip.point.x >= left && pip.point.x <= right) {
          dot(pip.point, pip.edge, hot == &pip);
        }
      }
    }
  }

  if (enabled && !m_points.empty()) {
    auto preview = brush ? tint(brush) : white;
    preview.a = .44f;
    for (auto span : m_preview) {
      if (span.y < top || span.y >= bottom || span.end <= left || span.first >= right) {
        continue;
      }

      renderer.drawRectFilled({origin.x + span.first * tile, origin.y + span.y * tile, (span.end - span.first) * tile, tile}, preview);
    }

    auto edge = [&](RegionPoint a, RegionPoint b) {
      if (a == b) {
        return;
      }

      renderer.drawLine(pos(a), pos(b), shadow, 4);
      renderer.drawLine(pos(a), pos(b), theme.palette.accent, 2);
    };

    for (size_t i = 1; i < m_points.size(); ++i) {
      edge(m_points[i - 1], m_points[i]);
    }

    auto cursor = m_cursor.value_or(m_points.back());
    edge(m_points.back(), cursor);
    if (m_points.size() >= 2) {
      edge(cursor, m_points.front());
    }

    for (auto vertex : m_points) {
      auto p = pos(vertex);
      float radius = vertex == m_points.front() ? 5.f : 3.5f;
      renderer.drawRect({p.x - radius, p.y - radius, 2 * radius, 2 * radius}, vertex == m_points.front() ? theme.palette.accent : white, shadow, radius, 1.5f);
    }
  }

  renderer.popClipRect();
}
} // namespace editor
