#include "Editor/Scripting/Plugins/PIXIShim.hpp"
#include "Editor/Scripting/Preview/ScriptPreview.hpp"
#include "glacier/core/Font.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <string_view>
#include <vector>

namespace editor {
namespace {
namespace util = glacier::util;
using glacier::Color;
using glacier::Rect;
using glacier::Vec2;
using glacier::render::Renderer;
using glacier::render::Vertex2D;
using Command = ScriptPreview::Command;
using Kind = Command::Kind;

void quad(Renderer& renderer, Color color, Vec2 p0, Vec2 p1, Vec2 p2, Vec2 p3) {
  const auto vertex = [ink = color.toABGR32()](Vec2 point) {
    return Vertex2D{.position = point, .uv = {.x = .5F, .y = .5F}, .colorABGR = ink};
  };
  renderer.drawImageQuad({vertex(p0), vertex(p1), vertex(p2), vertex(p3)}, {});
}

float turn(Vec2 p0, Vec2 p1, Vec2 p2) {
  return ((p1.x - p0.x) * (p2.y - p0.y)) - ((p2.x - p0.x) * (p1.y - p0.y));
}

// Ear clipping prevents double-blending on concave paths. Reject non-simple
// contours that cannot be reduced within the per-frame work budget.
void fillPath(Renderer& renderer, Color fill, std::span<const Vec2> path, std::size_t& budget) {
  if (path.front() == path.back()) {
    path = path.first(path.size() - 1);
  }

  float area = 0;
  auto previous = path.back();
  for (const auto point : path) {
    area += (previous.x * point.y) - (previous.y * point.x);
    previous = point;
  }

  if (area == 0) {
    return;
  }

  std::vector<Vec2> polygon(path.begin(), path.end());
  if (area < 0) {
    std::ranges::reverse(polygon);
  }

  std::vector<std::array<Vec2, 3>> triangles;
  triangles.reserve(path.size() - 2);
  std::size_t start = 0;
  std::size_t attempts = 0;
  while (polygon.size() >= 3) {
    const auto count = polygon.size();
    if (attempts >= count || budget < count) {
      return;
    }

    budget -= count;
    const auto middle = (start + 1) % count;
    const auto p0 = polygon.at(start);
    const auto p1 = polygon.at(middle);
    const auto p2 = polygon.at((start + 2) % count);
    const auto contains = [&](Vec2 point) {
      return point != p0 && point != p1 && point != p2 && turn(p0, p1, point) >= 0 && turn(p1, p2, point) >= 0 && turn(p2, p0, point) >= 0;
    };

    const auto angle = turn(p0, p1, p2);
    if (angle < 0 || (angle > 0 && std::ranges::any_of(polygon, contains))) {
      start = middle;
      ++attempts;
      continue;
    }

    if (angle > 0) {
      triangles.push_back({p0, p1, p2});
    }

    polygon.erase(polygon.begin() + static_cast<std::ptrdiff_t>(middle));
    start %= polygon.size();
    attempts = 0;
  }

  for (const auto& [first, middle, last] : triangles) {
    quad(renderer, fill, first, middle, last, last);
  }
}

class Drawing final {
public:
  Drawing(Renderer& renderer, Rect frame, int width)
  : m_renderer(&renderer)
  , m_origin(frame.pos())
  , m_scale(frame.width / static_cast<float>(width)) {}

  void draw(const Command& command) {
    const Vec2 point{.x = m_origin.x + (command.x * m_scale), .y = m_origin.y + (command.y * m_scale)};
    if (command.kind == Kind::LineTo) {
      if (m_path.empty()) {
        m_path.push_back(m_cursor);
      }

      if (point != m_path.back()) {
        m_path.push_back(point);
      }

      m_cursor = point;
      return;
    }

    finish(command.kind == Kind::ClosePath);
    const auto color = Color::fromHex(command.color, command.alpha);
    const auto width = command.width * m_scale;
    const auto height = command.height * m_scale;
    const auto radius = command.radius * m_scale;
    switch (command.kind) {
    case Kind::BeginFill:
      m_fill = color;
      break;
    case Kind::EndFill:
      m_fill.a = 0;
      break;
    case Kind::LineStyle:
      m_pen = color;
      m_thickness = color.a > 0 ? width : 0;
      break;
    case Kind::DrawRect:
    case Kind::DrawRoundedRect:
      rectangle({.x = point.x, .y = point.y, .width = width, .height = height}, radius);
      break;
    case Kind::DrawCircle:
      rectangle({.x = point.x - radius, .y = point.y - radius, .width = 2 * radius, .height = 2 * radius}, radius);
      break;
    case Kind::DrawEllipse:
      ellipse(point, width, height);
      break;
    case Kind::MoveTo:
      m_cursor = point;
      break;
    case Kind::Text:
      text(point, command.text, color);
      break;
    case Kind::Clear:
    case Kind::ClosePath:
    case Kind::LineTo:
      break;
    }
  }

  void finish(bool close = false) {
    if (m_path.size() >= 3 && m_fill.a > 0) {
      fillPath(*m_renderer, m_fill, m_path, m_budget);
    }

    if (close && !m_path.empty()) {
      m_cursor = m_path.front();
      if (m_path.back() != m_cursor) {
        m_path.push_back(m_cursor);
      }
    }

    if (m_thickness > 0 && m_path.size() >= 2) {
      m_renderer->drawStroke(m_path, m_pen, m_thickness);
    }

    m_path.clear();
  }

private:
  void rectangle(Rect rect, float radius) {
    if (rect.width <= 0 || rect.height <= 0) {
      return;
    }

    radius = util::min(radius, util::min(rect.width, rect.height) * .5F);
    if (m_fill.a > 0) {
      m_renderer->drawRectFilled(rect, m_fill, radius);
    }

    if (m_thickness > 0) {
      const auto half = m_thickness * .5F;
      // PIXI's default stroke is centered. Glacier's border falls inside the rectangle.
      m_renderer->drawRectBorderGradient(rect.inset(glacier::Margins::uniform(-half)), m_pen, m_pen, m_thickness, radius > 0 ? radius + half : 0);
    }
  }

  void ellipse(Vec2 center, float rx, float ry) {
    const float half = m_thickness * .5F;
    const Rect bounds{.x = center.x - rx - half, .y = center.y - ry - half, .width = (2 * rx) + m_thickness, .height = (2 * ry) + m_thickness};
    if (rx <= 0 || ry <= 0 || (m_fill.a <= 0 && m_thickness <= 0) || !util::rectOverlaps(bounds, m_renderer->currentClipRect())) {
      return;
    }

    // Each mirrored pair shares a vertical edge. No overlapping translucent fans.
    constexpr std::size_t maxQuarter = 32;
    const auto steps = static_cast<std::size_t>(util::clamp(std::ceil(1.5F * std::sqrt(util::max(rx, ry))), 4.F, static_cast<float>(maxQuarter))) * 2;
    std::array<Vec2, (4 * maxQuarter) + 1> points{};
    points.front() = {.x = center.x + rx, .y = center.y};
    const auto count = 2 * steps;
    points.at(count) = points.front();
    for (std::size_t i = 1; i <= steps; ++i) {
      const auto angle = std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(steps);
      const auto column = center.x + (std::cos(angle) * rx);
      const auto dy = i == steps ? 0.F : std::sin(angle) * ry;
      const auto opposite = count - i;
      points.at(i) = {.x = column, .y = center.y + dy};
      points.at(opposite) = {.x = column, .y = center.y - dy};
      if (m_fill.a > 0) {
        quad(*m_renderer, m_fill, points.at(i - 1), points.at(i), points.at(opposite), points.at(opposite + 1));
      }
    }

    if (m_thickness > 0) {
      m_renderer->drawStroke(std::span(points).first(count + 1), m_pen, m_thickness);
    }
  }

  void text(Vec2 point, std::string_view label, Color color) {
    if (label.empty() || color.a <= 0 || point.x >= m_renderer->currentClipRect().right()) {
      return;
    }

    const auto& fonts = glacier::FontManager::current();
    auto font = fonts.defaultFont();
    font.pointSize = util::clamp(26.F * m_scale, 1.F, 256.F);
    const auto lineHeight = fonts.metrics(font).lineHeight;
    const auto clip = m_renderer->currentClipRect();
    while (!label.empty() && point.y < clip.bottom()) {
      const auto end = label.find_first_of("\r\n");
      if (point.y + lineHeight > clip.y && end != 0) {
        m_renderer->drawText(point, label.substr(0, end), color, font);
      }

      if (end == std::string_view::npos) {
        break;
      }

      label.remove_prefix(end + (label.substr(end).starts_with("\r\n") ? 2 : 1));
      point.y += lineHeight;
    }
  }

  Renderer* m_renderer;
  Vec2 m_origin;
  float m_scale;
  Vec2 m_cursor{m_origin};
  float m_thickness{};
  Color m_pen{};
  Color m_fill{Color::fromHex(0, 0)};
  std::vector<Vec2> m_path;
  std::size_t m_budget{ScriptPreview::MAX_COMMANDS * ScriptPreview::MAX_COMMANDS};
};
} // namespace

glacier::Rect PIXIShim::previewFrame(glacier::Rect bounds, int width, int height) {
  if (width <= 0 || height <= 0 || width > ScriptPreview::MAX_DIMENSION || height > ScriptPreview::MAX_DIMENSION || bounds.width <= 0 || bounds.height <= 0 || !std::isfinite(bounds.x) ||
      !std::isfinite(bounds.y) || !std::isfinite(bounds.right()) || !std::isfinite(bounds.bottom())) {
    return {};
  }

  const auto scale = util::min(bounds.width / static_cast<float>(width), bounds.height / static_cast<float>(height));
  const float stageWidth = static_cast<float>(width) * scale;
  const float stageHeight = static_cast<float>(height) * scale;
  return {.x = bounds.x + ((bounds.width - stageWidth) * .5F), .y = bounds.y + ((bounds.height - stageHeight) * .5F), .width = stageWidth, .height = stageHeight};
}

void PIXIShim::drawPreview(glacier::render::Renderer& renderer, glacier::Rect bounds, const ScriptPreview::Result& result, int width, int height) {
  const auto frame = previewFrame(bounds, width, height);
  if (frame.width <= 0 || frame.height <= 0 || !result.error.empty() || result.commands.size() > ScriptPreview::MAX_COMMANDS || !util::rectOverlaps(frame, renderer.currentClipRect())) {
    return;
  }

  // Graphics.clear() replaces the shared surface, leaving separately attached labels intact.
  const auto lastClear = std::ranges::find(result.commands.rbegin(), result.commands.rend(), Kind::Clear, &Command::kind);
  renderer.pushClipRect(frame);
  Drawing drawing(renderer, frame, width);
  for (auto it = result.commands.begin(); it != result.commands.end(); ++it) {
    if (it >= lastClear.base() || it->kind == Kind::Text) {
      drawing.draw(*it);
    }
  }

  drawing.finish();
  renderer.popClipRect();
}
} // namespace editor
