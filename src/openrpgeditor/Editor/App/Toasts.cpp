#include "Editor/App/Toasts.hpp"
#include "Editor/App/Translation.hpp"
#include "glacier/util/Utilities.hpp"

#include <algorithm>
#include <chrono>

namespace editor {
using namespace glacier;
namespace {
using namespace std::chrono_literals;
using Kind = Toasts::Kind;
// Match the cadence and stacking limit of the original editor's ImGuiNotify
// by TyomaVader, based on patrickcjk's imgui-notify.
constexpr auto fade = 150ms;
constexpr auto hold = 3s;
constexpr auto lifetime = hold + 2 * fade;
constexpr size_t limit = 5;

struct Badge {
  std::string caption;
  Color ink;
};
Badge badge(Kind kind, const Palette& p) {
  switch (kind) {
  case Kind::Success:
    return {tr("Success"), p.success};
  case Kind::Warning:
    return {tr("Warning"), p.warning};
  case Kind::Error:
    return {tr("Error"), p.danger};
  case Kind::Info:
    return {tr("Information"), p.accent};
  }
  return {};
}

// Wrap at spaces when possible. Never split a UTF-8 code point in a long file name.
std::vector<std::string> wrap(render::Renderer& renderer, std::string_view text, float width) {
  std::vector<std::string> lines;
  while (!text.empty() && lines.size() < 4) {
    const auto end = text.find('\n');
    const auto paragraph = text.substr(0, end);
    auto count = paragraph.size();
    if (renderer.measureText(paragraph).width > width) {
      count = 0;
      for (size_t i = 1; i <= paragraph.size(); ++i) {
        if (i < paragraph.size() && (static_cast<unsigned char>(paragraph[i]) & 0xc0) == 0x80)
          continue;
        if (renderer.measureText(paragraph.substr(0, i)).width > width && count)
          break;
        count = i;
      }
      const auto space = paragraph.substr(0, count).rfind(' ');
      if (space != std::string_view::npos && space)
        count = space;
    }
    lines.emplace_back(text.substr(0, count));
    text.remove_prefix(count);
    if (text.starts_with('\n'))
      text.remove_prefix(1);
    while (text.starts_with(' '))
      text.remove_prefix(1);
  }
  if (!text.empty())
    lines.back() += "…";
  return lines;
}
} // namespace

void Toasts::post(Kind kind, std::string text, Clock::time_point now) {
  if (text.empty())
    return;
  if (!m_messages.empty() && m_messages.back().kind == kind && m_messages.back().text == text) {
    auto& current = m_messages.back();
    current.start = now - util::min(now - current.start, Clock::duration(fade));
    current.last = now;
    return;
  }
  if (m_messages.size() == limit)
    m_messages.pop_front();
  m_messages.push_back({kind, std::move(text), now, now});
}

bool Toasts::handle(const render::InputEvent& e) {
  using enum render::InputEventType;
  if (e.type == MouseLeave || e.type == FocusLost) {
    m_pointer = {-1, -1};
    if (e.type == FocusLost) {
      m_capture = false;
      for (auto& item : m_messages)
        item.pressed = false;
    }
    return false;
  }
  if (e.type != MouseMove && e.type != MouseDown && e.type != MouseUp)
    return false;
  m_pointer = {e.x, e.y};
  if (e.type == MouseUp && e.button == 1 && m_capture) {
    m_capture = false;
    std::erase_if(m_messages, [this](const Message& item) { return item.pressed && item.close.contains(m_pointer); });
    for (auto& item : m_messages)
      item.pressed = false;
    return true;
  }
  if (e.type == MouseDown && e.button == 1) {
    for (auto& item : m_messages) {
      if (!item.bounds.contains(m_pointer))
        continue;
      m_capture = true;
      item.pressed = item.close.contains(m_pointer);
      return true;
    }
  }
  return m_capture;
}

void Toasts::render(render::Renderer& renderer, const Theme& theme, Rect area) {
  const auto now = renderer.frameTime();
  for (auto& item : m_messages) {
    if (item.bounds.contains(m_pointer) && now > item.last && item.last - item.start >= fade)
      item.start += now - item.last;
    item.last = now;
    item.bounds = {};
    item.close = {};
  }
  std::erase_if(m_messages, [now](const Message& item) { return now - item.start >= lifetime; });
  if (m_messages.empty() || area.width < 160 || area.height < 90)
    return;
  const auto& p = theme.palette;
  const float width = util::min(380.f, area.width - 40);
  float bottom = area.bottom() - 20;
  const float line = util::max(20.f, renderer.measureText("Ag").height + 3);
  for (auto& item : m_messages) {
    const auto lines = wrap(renderer, item.text, width - 32);
    const float height = 36 + line * (float(lines.size()) + 1);
    if (bottom - height < area.y)
      break;
    const auto age = now - item.start;
    const float opacity = theme.metrics.transitionMs > 0 ? util::saturate(std::chrono::duration<float>(util::min(age, lifetime - age)).count() / std::chrono::duration<float>(fade).count()) : 1.f;
    const Rect box{area.right() - width - 20, bottom - height, width, height};
    item.bounds = box;
    const auto label = badge(item.kind, p);
    const float mid = box.y + 12 + line / 2;
    const Rect icon{box.x + 13, mid - 10, 20, 20};
    item.close = {box.right() - 34, mid - 12, 24, 24};
    const float radius = theme.metrics.cornerRadius;
    if (opacity < 1)
      renderer.beginLayer();
    renderer.drawDropShadow(box, radius);
    renderer.drawRect(box, p.surface, p.border, radius);
    renderer.drawRectFilled(icon, label.ink, 10);
    const auto fg = render::Renderer::ensureReadableText(p.accentText, label.ink);
    if (item.kind == Kind::Success)
      renderer.drawCheckmark(icon.inset(Margins::uniform(3)), fg, 2);
    else
      renderer.drawCenteredText(icon, item.kind == Kind::Info ? "i" : "!", fg);
    renderer.pushClipRect({box.x + 42, box.y + 10, width - 80, line + 4});
    renderer.drawText({box.x + 42, box.y + 12}, label.caption, p.textPrimary);
    renderer.popClipRect();
    if (item.close.contains(m_pointer)) {
      renderer.drawRectFilled(item.close, item.pressed ? p.surfaceActive : p.surfaceHover, 4);
      renderer.requestCursor(Cursor::Shape::Pointer);
    }
    const auto cross = util::rectCenter(item.close);
    for (float sign : {-1.f, 1.f})
      renderer.drawLine({cross.x - 5, cross.y - 5 * sign}, {cross.x + 5, cross.y + 5 * sign}, p.textPrimary, 1.6f);
    float y = box.y + 19 + line;
    renderer.pushClipRect(box.inset(Margins::uniform(6)));
    for (const auto& text : lines) {
      renderer.drawText({box.x + 16, y}, text, p.textPrimary);
      y += line;
    }
    renderer.popClipRect();
    const float remaining = util::saturate(std::chrono::duration<float>(lifetime - age).count() / std::chrono::duration<float>(lifetime).count());
    renderer.drawRectFilled({box.x + 12, box.bottom() - 7, (width - 24) * remaining, 3}, label.ink, 1.5f);
    if (opacity < 1)
      renderer.endLayer(opacity);
    bottom = box.y - 10;
  }
}
} // namespace editor
