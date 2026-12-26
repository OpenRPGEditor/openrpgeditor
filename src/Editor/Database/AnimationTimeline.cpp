#include "AnimationTimeline.hpp"

#include "Editor/App/Translation.hpp"
#include "Editor/Graphics/CellAnimation.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Utilities.hpp"
#include <chrono>
#include <cmath>
#include <cstdint>
#include <ratio>

namespace editor {
using Json = nlohmann::ordered_json;

namespace {
constexpr float STEP = 13;
constexpr float GUTTER = 118;
constexpr float HEADER = 63;

int frameNumber(const Json& key) {
  const auto it = key.find("frame");
  if (it == key.end() || !it->is_number_integer() || *it < 0 || *it > 999999) {
    return -1;
  }

  return it->get<int>();
}
} // namespace

AnimationTimeline::AnimationTimeline() {
  setTabStop(true);
  visibilityChanged.connect([this](bool visible) {
    if (!visible) {
      cancelDrag();
      setPlaying(false);
      setFocused(false);
      m_count = 0;
    }
  });

  m_play = emplaceChild<glacier::PushButton>(glacier::tr("Play"));
  m_previous = emplaceChild<glacier::PushButton>("<");
  m_next = emplaceChild<glacier::PushButton>(">");
  m_remove = emplaceChild<glacier::PushButton>(glacier::tr("Delete key"));
  m_remove->setEnabled(false);
  m_play->clicked.connect([this] {
    setPlaying(!m_playing);
  });

  m_previous->clicked.connect([this] {
    stepKey(-1);
  });

  m_next->clicked.connect([this] {
    stepKey(1);
  });

  m_remove->clicked.connect([this] {
    deleteKey();
  });

  for (int i = 0; i < 2; ++i) {
    auto* button = emplaceChild<glacier::PushButton>("+");
    button->clicked.connect([this, i] {
      addKey(i);
    });

    m_lanes[i].add = button;
    button->setVisible(false);
  }
}

void AnimationTimeline::setRecord(const Json& record, std::string_view slot) {
  if (m_drag != Drag::None || m_pressed) {
    cancelDrag();
  }

  const auto frames = record.find("frames");
  const bool cells = frames != record.end() && frames->is_array();
  const auto id = record.find("id");
  const Json identity = !slot.empty() || id == record.end() ? Json(slot) : *id;
  const int length = cells ? int(glacier::util::clamp<size_t>(frames->size(), 1, 1000000)) : 999;
  const bool reset = !m_count || m_id != identity || m_cells != cells;
  bool changed = reset || length != m_length;
  m_count = cells ? 1 : 2;
  m_cells = cells;
  m_id = identity;
  m_length = length;
  for (int lane = 0; lane < m_count; ++lane) {
    auto& track = m_lanes[lane];
    track.key = cells ? "timings" : lane == 0 ? "soundTimings" : "flashTimings";
    track.label = cells ? glacier::tr("Timing") : lane == 0 ? glacier::tr("Sound") : glacier::tr("Flash");
    const auto it = record.find(track.key);
    const bool missing = it == record.end();
    track.add->setEnabled(missing || it->is_array());
    if (!missing && track.entries == *it) {
      continue;
    }

    if (missing && track.entries.is_array() && track.entries.empty()) {
      continue;
    }

    track.entries = missing ? Json::array() : *it;
    changed = true;
  }

  if (!changed) {
    return;
  }

  setPlaying(false);
  selectKey(-1, -1);
  if (reset) {
    m_first = 0;
  }

  setFrame(reset ? 0 : m_frame);
  setGeometry(geometry());
}

int AnimationTimeline::visibleFrames() const {
  return glacier::util::max(1, int((geometry().width - GUTTER - 8) / STEP));
}

int AnimationTimeline::frameAt(float x) const {
  return glacier::util::clamp(m_first + int(std::floor((x - geometry().x - GUTTER) / STEP)), 0, m_length - 1);
}

float AnimationTimeline::frameX(int frame) const {
  return geometry().x + GUTTER + (frame - m_first + 0.5f) * STEP;
}

glacier::Rect AnimationTimeline::laneRect(int lane) const {
  const auto g = geometry();
  const float height = (g.height - HEADER - 5) / glacier::util::max(1, m_count);
  return {g.x + GUTTER, g.y + HEADER + height * lane, g.width - GUTTER - 8, height};
}

void AnimationTimeline::setGeometry(const glacier::Rect& rect) {
  glacier::Widget::setGeometry(rect);
  m_play->setGeometry({rect.x + 8, rect.y + 6, 76, 26});
  m_previous->setGeometry({rect.x + 90, rect.y + 6, 28, 26});
  m_next->setGeometry({rect.x + 122, rect.y + 6, 28, 26});
  m_remove->setGeometry({rect.right() - 108, rect.y + 6, 100, 26});
  for (int lane = 0; lane < 2; ++lane) {
    auto* button = m_lanes[lane].add;
    button->setVisible(lane < m_count);
    if (lane < m_count) {
      button->setGeometry({rect.x + GUTTER - 34, glacier::util::rectCenter(laneRect(lane)).y - 12, 26, 24});
    }
  }

  m_first = glacier::util::clamp(m_first, 0, glacier::util::max(0, m_length - visibleFrames()));
}

void AnimationTimeline::setFrame(int frame) {
  if (m_finished || m_playing) {
    playbackCancelled.emit();
  }

  m_finished = false;
  m_resume = false;
  movePlayhead(frame);

  if (m_playing) {
    m_from = m_frame;
    m_start = {};
  }
}

void AnimationTimeline::movePlayhead(int frame) {
  const int old = m_frame;
  m_frame = glacier::util::clamp(frame, 0, m_length - 1);
  m_first = glacier::util::clamp(m_first, m_frame - visibleFrames() + 1, m_frame);
  if (old != m_frame) {
    frameChanged.emit(m_frame);
  }
}

void AnimationTimeline::setPlaying(bool playing) {
  if (m_playing == playing) {
    return;
  }

  m_play->setText(playing ? glacier::tr("Pause") : glacier::tr("Play"));
  if (!playing) {
    m_playing = false;
    m_resume = true;
    playbackCancelled.emit();
    return;
  }

  if (m_finished || (!m_resume && m_frame == m_length - 1)) {
    setFrame(0);
  }

  m_playing = true;
  m_from = m_frame;
  m_start = {};

  if (!m_resume) {
    framesPlayed.emit(m_frame, m_frame);
  }
}

void AnimationTimeline::advance(std::chrono::steady_clock::time_point now) {
  if (!m_playing) {
    return;
  }

  if (!m_start) {
    m_start = now;
  }

  using Ticks = std::chrono::duration<std::int64_t, std::ratio<1, 60>>;
  const auto ticks = std::chrono::duration_cast<Ticks>(now - *m_start).count();
  const auto elapsed = ticks / (m_cells ? CellAnimation::TICKS_PER_FRAME : 1);
  if (elapsed < 0) {
    return;
  }

  const int remaining = m_length - m_from;
  const int target = elapsed >= remaining ? m_length - 1 : m_from + static_cast<int>(elapsed);
  if (target > m_frame) {
    const int first = m_frame + 1;
    movePlayhead(target);
    framesPlayed.emit(first, target);
  }

  // Let a final-frame sound finish naturally until the user seeks or restarts.
  if (elapsed >= remaining) {
    m_finished = true;
    m_playing = false;
    m_resume = false;
    m_play->setText(glacier::tr("Play"));
  }
}

int AnimationTimeline::keyAt(int lane, int frame) const {
  const auto& entries = m_lanes[lane].entries;
  if (!entries.is_array()) {
    return -1;
  }

  for (int i = 0; i < int(entries.size()); ++i) {
    if (frameNumber(entries[i]) == frame) {
      return i;
    }
  }

  return -1;
}

void AnimationTimeline::selectKey(int lane, int index) {
  m_lane = lane;
  m_index = index;
  m_remove->setEnabled(index >= 0);
  if (index >= 0) {
    keySelected.emit(m_lanes[lane].key, index);
  }
}

void AnimationTimeline::stepKey(int direction) {
  setPlaying(false);
  int target = direction > 0 ? m_length - 1 : 0;
  for (int lane = 0; lane < m_count; ++lane) {
    const auto& entries = m_lanes[lane].entries;
    if (!entries.is_array()) {
      continue;
    }

    for (const auto& key : entries) {
      const int frame = frameNumber(key);
      if ((frame - m_frame) * direction > 0 && (target - frame) * direction > 0) {
        target = frame;
      }
    }
  }

  setFrame(target);
}

bool AnimationTimeline::addKey(int lane) {
  if (lane < 0 || lane >= m_count || !m_lanes[lane].entries.is_array()) {
    return false;
  }

  setPlaying(false);
  Json key = {{"frame", m_frame}};
  if (m_cells || lane == 0) {
    key["se"] = {{"name", ""}, {"pan", 0}, {"pitch", 100}, {"volume", 90}};
  }

  if (m_cells) {
    key["flashColor"] = {255, 255, 255, 255};
    key["flashDuration"] = 2;
    key["flashScope"] = 0;
  } else if (lane == 1) {
    key["duration"] = 30;
    key["color"] = {255, 255, 255, 255};
  }

  auto& track = m_lanes[lane];
  track.entries.push_back(std::move(key));
  const auto index = int(track.entries.size()) - 1;
  trackChanged.emit(track.key, track.entries);
  selectKey(lane, index);
  return true;
}

bool AnimationTimeline::deleteKey() {
  if (m_index < 0) {
    return false;
  }

  auto& track = m_lanes[m_lane];
  track.entries.erase(size_t(m_index));
  m_drag = Drag::None;
  selectKey(-1, -1);
  trackChanged.emit(track.key, track.entries);
  return true;
}

void AnimationTimeline::moveKey() {
  if (m_index < 0) {
    return;
  }

  auto& track = m_lanes[m_lane];
  auto& entry = track.entries[m_index];
  if (frameNumber(entry) == m_frame) {
    return;
  }

  entry["frame"] = m_frame;
  trackChanged.emit(track.key, track.entries);
}

void AnimationTimeline::cancelDrag() {
  if (m_drag == Drag::Key && m_index >= 0) {
    setFrame(frameNumber(m_lanes[m_lane].entries[m_index]));
  }

  m_drag = Drag::None;
  if (m_pressed) {
    m_pressed->setPressed(false);
  }

  m_pressed = nullptr;
}

bool AnimationTimeline::handleEvent(const glacier::render::InputEvent& event) {
  using enum glacier::render::InputEventType;
  if (!isVisible() || !isEnabled()) {
    return false;
  }

  if (event.type == FocusLost || event.type == KeyEscape) {
    const bool stop = event.type == KeyEscape && (m_playing || m_finished);
    if (stop) {
      setPlaying(false);
      setFrame(m_frame);
    }

    const bool active = stop || m_drag != Drag::None || m_pressed != nullptr;
    cancelDrag();
    setFocused(false);
    return active;
  }

  if (event.type == MouseDown || event.type == MouseMove || event.type == MouseUp) {
    m_cursor = {event.x, event.y};
  }

  const auto g = geometry();
  const bool hit = g.contains(m_cursor);
  if (event.type == MouseDown) {
    setFocused(hit);
  }

  if (event.type == MouseUp && m_pressed) {
    auto* button = m_pressed;
    m_pressed = nullptr;
    button->setPressed(false);
    if (button->geometry().contains(m_cursor)) {
      button->click();
    }

    return true;
  }

  if ((event.type == MouseMove || event.type == MouseUp) && m_drag != Drag::None) {
    setFrame(frameAt(event.x));
    if (event.type == MouseUp || event.leftButtonHeld == false) {
      const auto mode = m_drag;
      m_drag = Drag::None;
      if (mode == Drag::Key) {
        moveKey();
      }
    }

    return true;
  }

  for (auto* button : {m_play, m_previous, m_next, m_remove, m_lanes[0].add, m_lanes[1].add}) {
    if (!button->isVisible()) {
      continue;
    }

    const bool over = hit && button->geometry().contains(m_cursor);
    if (event.type == MouseMove || event.type == MouseLeave) {
      button->setHovered(event.type == MouseMove && over);
    }

    if (event.type == MouseDown && event.button == 1 && over && button->isEnabled()) {
      m_pressed = button;
      button->setPressed(true);
      return true;
    }
  }

  if (event.type == MouseWheel && hit) {
    m_first = glacier::util::clamp(m_first - int(event.y * 5), 0, glacier::util::max(0, m_length - visibleFrames()));
    return true;
  }

  if (event.type == MouseDown && event.button == 1 && hit) {
    if (event.x < g.x + GUTTER || event.y < g.y + 34) {
      return true;
    }

    setPlaying(false);
    setFrame(frameAt(event.x));
    for (int lane = 0; lane < m_count; ++lane) {
      if (!laneRect(lane).contains(m_cursor)) {
        continue;
      }

      int index = keyAt(lane, m_frame);
      if (index >= 0 && lane == m_lane && m_index >= 0) {
        const auto& entries = m_lanes[lane].entries;
        if (frameNumber(entries[m_index]) == m_frame) {
          for (int i = m_index + 1; i < int(entries.size()); ++i) {
            if (frameNumber(entries[i]) == m_frame) {
              index = i;
              break;
            }
          }
        }
      }

      if (index >= 0) {
        selectKey(lane, index);
        m_drag = Drag::Key;
        return true;
      }

      if (event.clicks >= 2) {
        return addKey(lane);
      }
    }

    m_drag = Drag::Scrub;
    selectKey(-1, -1);
    return true;
  }

  if (!isFocused()) {
    return false;
  }

  if (event.type == KeySpace) {
    setPlaying(!m_playing);
    return true;
  }

  if (event.type == KeyDelete || event.type == KeyBackspace) {
    return deleteKey();
  }

  if (event.type == KeyLeft || event.type == KeyRight || event.type == KeyHome || event.type == KeyEnd) {
    setPlaying(false);
    const int delta = event.type == KeyLeft ? -1 : 1;
    setFrame(event.type == KeyHome ? 0 : event.type == KeyEnd ? m_length - 1 : m_frame + delta);
    if (event.shift) {
      moveKey();
    }

    return true;
  }

  return false;
}

void AnimationTimeline::paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  advance(renderer.frameTime());
  const auto g = geometry();
  const auto& p = theme.palette;
  renderer.drawRect(g, p.surface, p.border, theme.metrics.cornerRadius);
  renderer.pushClipRect(g);
  const auto caption = glacier::trFormat("Frame {}", m_frame + 1);
  renderer.drawCenteredText({g.x + 150, g.y + 6, g.width - 258, 26}, caption, p.textPrimary);
  const float end = glacier::util::min(g.right() - 8, frameX(m_length) - STEP * 0.5f);
  for (int lane = 0; lane < m_count; ++lane) {
    const auto row = laneRect(lane);
    auto& track = m_lanes[lane];
    renderer.drawCenteredText({g.x + 4, row.y, GUTTER - 40, row.height}, track.label, p.textPrimary);
    renderer.drawRect(row, p.base, p.border, 4);
  }

  renderer.pushClipRect({g.x + GUTTER, g.y + 35, g.width - GUTTER - 8, g.height - 38});
  for (int frame = m_first; frame < glacier::util::min(m_first + visibleFrames() + 1, m_length); ++frame) {
    const float x = frameX(frame);
    if (frame % 5 == 0) {
      renderer.drawCenteredText({x - 21, g.y + 35, 42, 20}, std::to_string(frame + 1), p.textSecondary);
      renderer.drawLine({x, g.y + 57}, {x, g.bottom() - 6}, p.border, 1);
    } else {
      renderer.drawLine({x, g.y + 58}, {x, g.y + 62}, p.textSecondary, 1);
    }
  }

  for (int lane = 0; lane < m_count; ++lane) {
    const auto& entries = m_lanes[lane].entries;
    if (!entries.is_array()) {
      continue;
    }

    const auto row = laneRect(lane);
    const float y = glacier::util::rectCenter(row).y;
    for (int i = 0; i < int(entries.size()); ++i) {
      const bool selected = lane == m_lane && i == m_index;
      const auto& key = entries[i];
      const int frame = selected && m_drag == Drag::Key ? m_frame : frameNumber(key);
      if (frame < 0 || frame >= m_length) {
        continue;
      }

      const float x = frameX(frame);
      const auto color = selected ? p.accent : lane == 0 ? p.success : p.warning;
      const auto duration = key.find(m_cells ? "flashDuration" : "duration");
      if (duration != key.end() && duration->is_number_integer() && *duration > 0 && *duration <= 200) {
        const float start = glacier::util::max(x, row.x);
        const float stop = glacier::util::min(end, x + duration->get<int>() * STEP);
        if (stop > start) {
          renderer.drawRectFilled({start, y - 2, stop - start, 4}, color, 2);
        }
      }

      if (x < row.x || x > end) {
        continue;
      }

      renderer.drawRect({x - 5, y - 7, 10, 14}, color, selected ? p.textPrimary : p.border, 3);
    }
  }

  const float cursor = frameX(m_frame);
  renderer.drawLine({cursor, g.y + 55}, {cursor, g.bottom() - 5}, p.accent, 2);
  renderer.drawRectFilled({cursor - 5, g.y + 55, 10, 6}, p.accent, 3);
  renderer.popClipRect();
  renderer.popClipRect();
}
} // namespace editor
