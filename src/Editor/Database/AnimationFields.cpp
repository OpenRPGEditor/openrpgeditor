#include "Editor/Database/AnimationDetails.hpp"

#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace editor {
namespace {
using glacier::Rect;
using glacier::tr;
using glacier::Vec2;
namespace util = glacier::util;

constexpr int FIELD_HEIGHT = 24;

int columns(float width) {
  return util::clamp(static_cast<int>(width / 225.F), 1, 6);
}
} // namespace

int AnimationDetails::trackHeight(int track, float width) const {
  if (track < 0 || static_cast<std::size_t>(track) >= m_counts.size()) {
    return 0;
  }

  const int count = m_counts.at(static_cast<std::size_t>(track));
  const int across = columns(width);
  return 4 + (FIELD_HEIGHT * util::max(1, (count + across - 1) / across));
}

void AnimationDetails::arrangeTracks(std::span<const Rect> panels) {
  m_emptyPanels.clear();
  for (const int track : m_emptyTracks) {
    if (track >= 0 && static_cast<std::size_t>(track) < panels.size()) {
      m_emptyPanels.push_back(panels.subspan(static_cast<std::size_t>(track)).front());
    }
  }

  for (auto& field : m_fields) {
    field.bounds = {};
    field.value = {};
    const auto track = static_cast<std::size_t>(field.track);
    if (track >= panels.size()) {
      continue;
    }

    const auto& band = panels.subspan(track).front();
    if (band.width <= 4 || band.height <= 0) {
      continue;
    }

    const int across = columns(band.width);
    const float width = band.width / static_cast<float>(across);
    const float left = band.x + (static_cast<float>(field.column % across) * width);
    const int row = field.column / across;
    const float top = band.y + 2 + static_cast<float>(row * FIELD_HEIGHT);
    const float key = util::min(110.F, width * .43F);
    field.bounds = glacier::visualRect({.x = left + 2, .y = top, .width = width - 4, .height = FIELD_HEIGHT - 2}, band, isRightToLeft());
    field.value = glacier::visualRect({.x = left + key, .y = top, .width = width - key - 3, .height = FIELD_HEIGHT - 2}, band, isRightToLeft());
  }

  positionInput();
}

Rect AnimationDetails::fieldBounds(int row) const {
  if (!m_inline) {
    return rowRect(row);
  }

  const auto found = std::ranges::find(m_fields, row, &Field::row);
  return found == m_fields.end() ? Rect{} : found->bounds;
}

int AnimationDetails::inlineRow(Vec2 cursor) const {
  if (!geometry().contains(cursor)) {
    return -1;
  }

  for (const auto& field : m_fields) {
    if (field.bounds.width > 0 && field.bounds.contains(cursor)) {
      return field.row;
    }
  }

  return -1;
}

bool AnimationDetails::overTrack(Vec2 cursor) const {
  return inlineRow(cursor) >= 0;
}

bool AnimationDetails::editableAt(Vec2 cursor) const {
  const int row = inlineRow(cursor);
  return row >= 0 && fieldAt(row) != nullptr;
}

bool AnimationDetails::handleInline(const glacier::render::InputEvent& event, Vec2 cursor) {
  using enum glacier::render::InputEventType;
  if (event.type == MouseLeave) {
    clearPointer();
    return false;
  }

  if (event.type == MouseMove) {
    m_pointed = inlineRow(cursor);
    if (event.leftButtonHeld == false) {
      m_pressedField = -1;
    }

    const auto active = std::ranges::find(m_fields, m_pointed, &Field::row);
    if (active == m_fields.end()) {
      setToolTip({});
    } else if (active->sampled) {
      setToolTip(tr("Value at the playhead. Insert a frame to make it editable."));
    } else {
      setToolTip(std::string(cellText(m_pointed, 1)));
    }

    return m_pointed >= 0 || m_pressedField >= 0;
  }

  if (event.type == MouseDown && event.button == 1) {
    m_pressedField = inlineRow(cursor);
    if (m_pressedField < 0) {
      return false;
    }

    setFocused(true);
    setSelectedRow(m_pressedField);
    return true;
  }

  if (event.type == MouseUp && event.button == 1 && m_pressedField >= 0) {
    const int row = std::exchange(m_pressedField, -1);
    if (row == inlineRow(cursor) && fieldAt(row) != nullptr) {
      activate(row);
    }

    return true;
  }

  if (!isFocused() || event.type == MouseWheel) {
    return false;
  }

  const auto* target = fieldAt(selectedRow());
  if (target != nullptr && (event.type == KeyEnter || event.type == KeySpace)) {
    return activate(selectedRow());
  }

  if (target != nullptr && (target->mode == Mode::Choice || target->mode == Mode::Toggle) && (event.type == KeyLeft || event.type == KeyRight)) {
    return activate(selectedRow(), (event.type == KeyLeft) != isRightToLeft() ? -1 : 1);
  }

  if (event.type == KeyTab || event.type == KeyDown || event.type == KeyUp) {
    const int direction = event.type == KeyUp || (event.type == KeyTab && event.shift) ? -1 : 1;
    for (int row = selectedRow() + direction; row >= 0 && row < rowCount(); row += direction) {
      if (fieldAt(row) != nullptr) {
        setSelectedRow(row);
        return true;
      }
    }
  }

  return false;
}

void AnimationDetails::paintInline(glacier::render::Renderer& renderer, const glacier::Theme& theme) const {
  const auto area = geometry();
  const auto& palette = theme.palette;
  const auto style = styled(theme, styleType(), {.foreground = palette.textPrimary, .background = glacier::Color::rgba(0, 0, 0, 0), .border = palette.border});
  const bool rtl = isRightToLeft();
  const auto label = [&](Rect bounds, std::string_view text, glacier::Color color) {
    if (bounds.width < 4 || text.empty()) {
      return;
    }

    const auto size = renderer.measureText(text);
    const float left = rtl ? bounds.right() - size.width - 5 : bounds.x + 5;
    renderer.pushClipRect(bounds);
    renderer.drawText({.x = left, .y = util::centerTextInRect(bounds, size).y}, text, color);
    renderer.popClipRect();
  };

  renderer.pushClipRect(area);
  for (const auto& panel : m_emptyPanels) {
    label(panel, tr("No value at this frame"), palette.textSecondary);
  }

  for (const auto& field : m_fields) {
    const auto& box = field.bounds;
    if (box.width <= 0 || box.bottom() <= area.y || box.y >= area.bottom()) {
      continue;
    }

    const auto row = field.row;
    const auto& value = field.value;
    const bool selected = isFocused() && selectedRow() == row;
    const bool hot = m_pointed == row;
    const bool editable = fieldAt(row) != nullptr;
    const auto ink = selected ? palette.accentHover : style.foreground;
    const auto background = editable ? palette.base : palette.surface;
    const auto outline = hot ? palette.accentHover : palette.border;
    const auto border = selected ? palette.accent : outline;
    renderer.drawRect(value, hot ? palette.surfaceHover : background, border, 3);

    const Rect key{.x = rtl ? value.right() : box.x, .y = box.y, .width = box.width - value.width, .height = box.height};
    label(key, cellText(row, 0), palette.textSecondary);
    if (!selected || !editing()) {
      label(value, cellText(row, 1), field.sampled ? util::colorLerp(ink, palette.accent, .25F) : ink);
    }
  }

  if (!m_error.empty()) {
    const Rect message{.x = area.x, .y = area.y, .width = area.width, .height = FIELD_HEIGHT};
    renderer.drawRectFilled(message, palette.base);
    label(message, m_error, palette.danger);
  }

  renderer.popClipRect();
}
} // namespace editor
