#include "Editor/Database/AnimationTimeline.hpp"

#include "Editor/Database/AnimationActions.hpp"
#include "Editor/Database/AnimationDetails.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <string>
#include <string_view>

namespace editor {
namespace {
using glacier::Color;
using glacier::Rect;
using glacier::trFormat;
namespace util = glacier::util;

Color trackColor(AnimationActions::Kind kind, const glacier::Palette& palette) {
  using enum AnimationActions::Kind;
  switch (kind) {
  case Cell:
    return util::colorLerp(palette.accent, palette.textPrimary, .3F);
  case Effect:
    return palette.accent;
  case Sound:
    return palette.success;
  case Flash:
    return palette.warning;
  case Timing:
    return palette.textSecondary;
  }

  return palette.textSecondary;
}

void drawEye(glacier::render::Renderer& renderer, const Rect& bounds, bool enabled, bool hover, bool pressed, const glacier::Palette& palette) {
  const auto center = util::rectCenter(bounds);
  const auto ink = hover || pressed ? palette.textPrimary : palette.textSecondary;
  if (hover || pressed) {
    renderer.drawRectFilled(bounds, pressed ? palette.accent : palette.surfaceHover, 4);
  }

  const auto point = [center](float offset, float rise) {
    return glacier::Vec2{.x = center.x + offset, .y = center.y + rise};
  };

  const float weight = pressed ? 2.F : 1.5F;
  if (enabled) {
    renderer.drawBezier(point(-8, 0), point(-4, -6.4F), point(4, -6.4F), point(8, 0), ink, weight);
    renderer.drawBezier(point(-8, 0), point(-4, 6.4F), point(4, 6.4F), point(8, 0), ink, weight);
    renderer.drawRectFilled({.x = center.x - 2.6F, .y = center.y - 2.6F, .width = 5.2F, .height = 5.2F}, ink, 2.6F);
    return;
  }

  renderer.drawBezier(point(-8, -2), point(-4, 3), point(4, 3), point(8, -2), ink, weight);
  renderer.drawLine(point(-5, 0.5F), point(-7, 3.5F), ink, weight);
  renderer.drawLine(point(0, 1.75F), point(0, 5.F), ink, weight);
  renderer.drawLine(point(5, 0.5F), point(7, 3.5F), ink, weight);
}

bool drawPattern(glacier::render::Renderer& renderer, const Rect& bounds, const glacier::Image& sheet, int pattern) {
  constexpr float size = AnimationActions::CellSource::SIZE;
  const float left = static_cast<float>(pattern % 5) * size;
  const int patternRow = pattern / 5;
  const float top = static_cast<float>(patternRow) * size;
  const auto sheetWidth = static_cast<float>(sheet.width());
  const auto sheetHeight = static_cast<float>(sheet.height());
  if (sheet.isNull() || left + size > sheetWidth || top + size > sheetHeight) {
    return false;
  }

  const float side = util::min(bounds.width, bounds.height) - 2;
  if (side < 3) {
    return false;
  }

  const auto center = util::rectCenter(bounds);
  const Rect uv{.x = left / sheetWidth, .y = top / sheetHeight, .width = size / sheetWidth, .height = size / sheetHeight};
  renderer.drawImageRegion({.x = center.x - (side / 2), .y = center.y - (side / 2), .width = side, .height = side}, sheet, uv);
  return true;
}
} // namespace

void AnimationTimeline::paintActions(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  const auto& palette = theme.palette;
  const auto& rows = m_actions.rows();
  const auto bounds = geometry();
  const auto axis = trackRect();
  if (axis.width < 1 || axis.height < 1) {
    return;
  }

  const auto position = [this, axis](int frame) {
    return axis.x + (static_cast<float>(frame - m_first) * m_step);
  };
  const auto drawLabel = [&](Rect rect, std::string_view label, Color color) {
    rect = visualRect(rect);
    renderer.pushClipRect(rect);
    renderer.drawCenteredText(rect, label, color);
    renderer.popClipRect();
  };

  const int firstRow = firstVisibleRow();
  const int last = lastVisibleRow();
  const int end = util::min(m_first + visibleFrames() + 1, m_length);
  const float bottom = bounds.y + trackHeight() - 5;
  drawLabel({.x = bounds.x + 4, .y = bounds.y + 35, .width = GUTTER - 8, .height = 22}, trFormat("Frame {}", m_frame + 1), palette.textPrimary);
  const Rect body{.x = bounds.x, .y = bounds.y + HEADER, .width = bounds.width, .height = util::max(0.F, bottom - bounds.y - HEADER)};
  renderer.pushClipRect(body);
  for (int row = firstRow; row < last; ++row) {
    const auto& track = rows.at(static_cast<std::size_t>(row));
    const auto lane = rowRect(row);
    const auto color = trackColor(track.kind, palette);
    const bool active = m_actions.at(row, m_frame) != nullptr;
    const auto fill = row % 2 == 0 ? palette.base : util::colorLerp(palette.base, palette.surface, .45F);
    const Rect bar{.x = lane.x, .y = lane.y, .width = lane.width, .height = lane.height - 1};
    renderer.drawRectFilled(bar, active ? util::colorLerp(fill, color, .06F) : fill, 2);
    const auto handle = disclosureBounds(row);
    const bool open = expanded(row);
    const bool pressed = m_pressedTrack == row;
    const bool hovered = m_hoverTrack == row;
    if (open || hovered || pressed) {
      const float strength = hovered ? .30F : .16F;
      renderer.drawRectFilled(handle, util::colorLerp(fill, color, pressed ? .48F : strength), 5);
    }

    auto& arrow = m_arrows[m_trackKeys.at(static_cast<std::size_t>(row))];
    arrow.paint(renderer, handle, hovered || pressed ? palette.textPrimary : color, isRightToLeft(), open);

    const bool enabled = trackVisible(row);
    drawEye(renderer, eyeBounds(row), enabled, m_hoverEye == row, m_pressedEye == row, palette);
    const auto label = active ? palette.textPrimary : palette.textSecondary;
    drawLabel({.x = bounds.x + 56, .y = lane.y, .width = GUTTER - (laneFor(track.kind) < 0 ? 60.F : 89.F), .height = lane.height}, track.label, enabled ? label : palette.textDisabled);
  }

  renderer.popClipRect();
  renderer.pushClipRect(axis);
  int interval = 1;
  if (m_step < 8) {
    interval = 10;
  } else if (m_step < 18) {
    interval = 5;
  } else if (m_step < 38) {
    interval = 2;
  }

  for (int frame = m_first; frame < end; ++frame) {
    const float centerX = position(frame) + (m_step * .5F);
    if (frame % interval == 0) {
      const auto color = m_frame == frame ? palette.textPrimary : palette.textSecondary;
      renderer.drawCenteredText({.x = centerX - 22, .y = bounds.y + 35, .width = 44, .height = 20}, std::to_string(frame + 1), color);
      renderer.drawLine({.x = centerX, .y = bounds.y + 57}, {.x = centerX, .y = bottom}, util::colorLerp(palette.border, palette.base, .35F), 1);
    } else {
      renderer.drawLine({.x = centerX, .y = bounds.y + 58}, {.x = centerX, .y = bounds.y + 62}, palette.textSecondary, 1);
    }
  }

  const float cursor = position(m_frame) + (m_step * .5F);
  const float wash = util::min(40.F, m_step);
  // A property panel occupies time-axis space without representing frames.
  // Leave the playhead continuous across adjoining lanes and skip only those panels.
  const auto drawSegments = [&](float top, const auto& draw) {
    for (int row = firstRow; row < last; ++row) {
      const auto& panel = m_panels.at(static_cast<std::size_t>(row));
      if (panel.height <= 0 || panel.bottom() <= body.y) {
        continue;
      }

      const float panelTop = util::max(body.y, panel.y);
      if (panelTop > top) {
        draw(top, util::min(panelTop, bottom));
      }

      top = panel.bottom();
      if (top >= bottom) {
        return;
      }
    }

    if (top < bottom) {
      draw(top, bottom);
    }
  };

  drawSegments(body.y, [&](float top, float endY) {
    renderer.drawRectFilled({.x = cursor - (wash / 2), .y = top, .width = wash, .height = endY - top}, util::colorLerp(palette.base, palette.accent, .24F), 2);
  });

  renderer.pushClipRect(body);
  for (int row = firstRow; row < last; ++row) {
    const auto& actions = rows.at(static_cast<std::size_t>(row)).actions;
    const auto lane = rowRect(row);
    auto first = std::ranges::lower_bound(actions, m_first, {}, &Action::frame);
    if (first != actions.begin()) {
      --first;
    }

    renderer.pushClipRect(lane);
    const auto& runs = rows.at(static_cast<std::size_t>(row)).resourceRuns;
    auto run = std::ranges::upper_bound(runs, m_first, {}, &AnimationActions::Interval::end);
    for (auto strip = run; strip != runs.end() && strip->first < end; ++strip) {
      const float left = position(strip->first) + 1;
      const float width = util::max(2.F, position(strip->end) - left - 1);
      const Rect box{.x = left, .y = lane.y + 3, .width = width, .height = lane.height - 6};
      const auto color = trackColor(rows.at(static_cast<std::size_t>(row)).kind, palette);
      const bool hot = box.contains(m_pointer.position);
      renderer.drawRect(box, util::colorLerp(palette.base, color, hot ? .32F : .22F), hot ? palette.accentHover : color, util::min(4.F, width * .4F));
    }

    for (auto it = first; it != actions.end() && it->frame < end; ++it) {
      const auto& action = *it;
      while (run != runs.end() && run->end <= action.frame) {
        ++run;
      }

      const bool grabbed = m_grab && m_grab->kind == action.kind && m_grab->slot == action.slot && m_grab->index == action.index;
      const bool paired = m_cells && m_grab && m_grab->slot < 0 && action.slot < 0 && m_grab->index == action.index;
      const bool moving = m_drag == Drag::Key && (grabbed || paired);
      const bool grouped = !moving && run != runs.end() && run->first <= action.frame;
      const int frame = moving ? m_target : action.frame;
      const int length = grabbed && m_drag == Drag::Resize ? m_target : action.length;
      const bool sound = action.kind == Kind::Sound;
      const float span = util::max(2.F, (static_cast<float>(length) * m_step) - 2);
      const float width = sound ? util::min(span, 16.F) : span;
      const Rect clip{.x = position(frame) + 1 + ((span - width) * .5F), .y = lane.y + 3, .width = width, .height = lane.height - 6};
      const bool hover = clip.contains(m_pointer.position) && lane.contains(m_pointer.position);
      const bool current = selected(action) || moving;
      const auto color = trackColor(action.kind, palette);
      const float resting = hover ? .39F : .24F;
      const float strength = grabbed ? .64F : .46F;
      const auto fill = util::colorLerp(palette.base, color, grabbed || current ? strength : resting);
      const auto stroke = hover ? palette.accentHover : color;
      const auto line = current ? palette.textPrimary : stroke;
      const float radius = util::min(4.F, width * .4F);

      if (moving && frame != action.frame) {
        renderer.drawRect({.x = position(action.frame) + 1 + ((span - width) * .5F), .y = clip.y, .width = width, .height = clip.height}, palette.surface, palette.border, radius);
      }

      if (!grouped) {
        renderer.drawRect(clip, fill, line, radius);
      } else if (current || hover) {
        renderer.drawRectFilled({.x = clip.x, .y = clip.y + 2, .width = clip.width, .height = clip.height - 4}, fill, radius);
      }

      if (action.kind == Kind::Cell) {
        const Rect preview{.x = clip.x, .y = clip.y, .width = clip.width, .height = clip.height - 8};
        if (!drawPattern(renderer, preview, m_sheets.at(static_cast<std::size_t>(action.pattern / 100)), action.pattern % 100) && width >= 18) {
          renderer.pushClipRect(clip);
          renderer.drawCenteredText(preview, std::to_string(action.pattern + 1), palette.textPrimary);
          renderer.popClipRect();
        }

        continue;
      }

      if (sound) {
        auto center = util::rectCenter(clip);
        center.y -= 4;
        for (int offset = -1; offset <= 1; ++offset) {
          const float centerX = center.x + (static_cast<float>(offset) * 2.5F);
          const float height = offset == 0 ? 6 : 3;
          renderer.drawLine({.x = centerX, .y = center.y - height}, {.x = centerX, .y = center.y + height}, line, 1.3F);
        }

        if (grouped && action.frame + 1 < run->end) {
          continue;
        }
      }

      const auto next = std::next(it);
      const float limit = next == actions.end() ? lane.right() : position(next->frame);
      const float left = sound ? clip.right() + 4 : util::max(lane.x, clip.x) + 6;
      const float right = sound ? limit - 3 : util::min(lane.right(), clip.right()) - 7;
      if (right - left >= 12) {
        const Rect text{.x = left, .y = clip.y, .width = right - left, .height = clip.height};
        renderer.pushClipRect(text);
        const auto caption = action.kind == Kind::Effect ? trFormat("{} · {} frames", action.label, length) : action.label;
        renderer.drawText({.x = left, .y = text.y + ((text.height - renderer.measureText(caption).height) * .5F)}, caption, palette.textPrimary);
        renderer.popClipRect();
      }

      if (action.kind == Kind::Flash && width > 8) {
        const auto grip = (hover && onHandle(action, m_pointer.position.x)) || (grabbed && m_drag == Drag::Resize) ? palette.textPrimary : color;
        renderer.drawRectFilled({.x = clip.right() - 5, .y = clip.y + 4, .width = 2, .height = clip.height - 8}, grip, 1);
      }
    }

    renderer.popClipRect();
  }

  renderer.popClipRect();
  drawSegments(bounds.y + 55, [&](float top, float endY) {
    renderer.drawLine({.x = cursor, .y = top}, {.x = cursor, .y = endY}, palette.accent, 1.5F);
  });

  renderer.drawRectFilled({.x = cursor - 5, .y = bounds.y + 55, .width = 10, .height = 6}, palette.accent, 3);
  renderer.pushClipRect(body);
  for (int row = firstRow; row < last; ++row) {
    const auto& actions = rows.at(static_cast<std::size_t>(row)).actions;
    const auto first = std::ranges::lower_bound(actions, m_first, {}, &Action::frame);
    const auto lane = rowRect(row);
    for (auto it = first; it != actions.end() && it->frame < end; ++it) {
      const bool grabbed = m_grab && it->kind == m_grab->kind && it->slot == m_grab->slot && it->index == m_grab->index;
      const int frame = grabbed && m_drag == Drag::Key ? m_target : it->frame;
      const float centerX = position(frame) + (m_step * .5F);
      const float centerY = lane.bottom() - 7.5F;
      const bool hot = rowAt(m_pointer.position.y) == row && keyBounds(row, it->frame).contains(m_pointer.position);
      const bool current = grabbed || selected(*it) || frame == m_frame;
      const float resting = current ? 3.6F : 3.F;
      const float radius = util::min(hot || grabbed ? 4.5F : resting, m_step * .43F);
      const auto ink = hot || current ? palette.textPrimary : trackColor(it->kind, palette);
      const float size = 2 * radius;
      renderer.drawRect({.x = centerX - radius, .y = centerY - radius, .width = size, .height = size}, ink, palette.base, radius, util::min(1.F, radius * .35F));
    }
  }

  renderer.popClipRect();
  renderer.popClipRect();
  // Dim only the strip. The visibility eye, property editors and key targets
  // stay available when a component is excluded from the preview.
  renderer.pushClipRect(body);
  auto dim = palette.base;
  dim.a = .54F;
  for (int row = firstRow; row < last; ++row) {
    if (!trackVisible(row)) {
      renderer.drawRectFilled(rowRect(row), dim);
    }
  }

  renderer.popClipRect();
  const auto details = m_details->styled(theme, m_details->styleType(), {.foreground = palette.textPrimary, .background = Color::rgba(0, 0, 0, 0), .border = palette.border});
  renderer.pushClipRect(body);
  for (int row = firstRow; row < last; ++row) {
    if (!expanded(row)) {
      continue;
    }

    const auto panel = m_panels.at(static_cast<std::size_t>(row));
    const auto color = trackColor(rows.at(static_cast<std::size_t>(row)).kind, palette);
    if (details.background.a > 0 || details.borderWidth > 0) {
      renderer.drawRect(panel, details.background, details.border, details.radius, details.borderWidth);
    }

    renderer.drawRectFilled(visualRect({.x = bounds.x + 15, .y = panel.y, .width = 2, .height = panel.height - 2}), util::colorLerp(palette.surface, color, .55F), 1);
  }

  renderer.popClipRect();
  m_scroll.paint(renderer, theme, scrollTrack(), m_scrollY);
}
} // namespace editor
