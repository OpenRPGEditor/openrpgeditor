#include "Editor/Database/AnimationTimeline.hpp"

#include "Editor/Graphics/AnimationPlayback.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/containers/ScrollArea.hpp"
#include "glacier/widgets/core/Widget.hpp"

#include <algorithm>
#include <cstddef>
#include <format>
#include <string>
#include <utility>
#include <vector>

namespace editor {
namespace {
using glacier::CheckBox;
using glacier::CheckState;
using glacier::Rect;
using glacier::tr;
using glacier::trFormat;
namespace util = glacier::util;

constexpr float SPACING = 26;
constexpr float INSET = 5;
} // namespace

class AnimationTrackChoices final : public glacier::Widget {
public:
  explicit AnimationTrackChoices(AnimationTimeline& timeline)
  : m_timeline(timeline) {}

  [[nodiscard]] glacier::Size sizeHint() const override {
    return {.width = 188, .height = (2 * INSET) + (SPACING * static_cast<float>(m_count))};
  }

  void setGeometry(const Rect& bounds) override {
    Widget::setGeometry(bounds);
    for (int index = 0; index < m_count; ++index) {
      const float indent = index == 0 ? 8 : 18;
      auto* box = choice(index);
      const float top = bounds.y + INSET + (SPACING * static_cast<float>(index));
      box->setGeometry(visualRect({.x = bounds.x + indent, .y = top, .width = bounds.width - indent - 4, .height = SPACING}));
    }
  }

  void updateChoices() {
    const auto& rows = m_timeline.actions().rows();
    m_count = static_cast<int>(rows.size()) + 1;
    while (m_boxes.size() < static_cast<std::size_t>(m_count)) {
      auto* box = emplaceChild<CheckBox>();
      box->setTabStop(false);
      box->setObjectName(std::format("showTrack{}", m_boxes.size()));
      box->setIndicatorScale(.85f);
      m_boxes.push_back(box);
    }

    int visible = 0;
    for (int index = 1; std::cmp_less(index, m_boxes.size()); ++index) {
      auto* box = choice(index);
      box->setVisible(index < m_count);
      if (index < m_count) {
        const auto& row = rows.at(static_cast<std::size_t>(index - 1));
        box->setText(row.label);
        box->setToolTip(row.kind == AnimationActions::Kind::Cell ? trFormat("Cell {} · {}", row.slot + 1, row.label) : row.label);
        box->setChecked(m_timeline.trackVisible(index - 1));
        if (box->isChecked()) {
          ++visible;
        }
      }
    }

    auto* all = choice(0);
    all->setText(tr("All tracks"));
    const auto state = visible == m_count - 1 ? CheckState::Checked : CheckState::PartiallyChecked;
    all->setCheckState(visible == 0 ? CheckState::Unchecked : state);
    setGeometry(geometry());
    focus(util::clamp(m_current, 0, m_count - 1));
  }

  void reset() {
    m_current = 0;
    m_pressed = -1;
    for (auto* box : m_boxes) {
      box->setHovered(false);
      box->setPressed(false);
      box->setFocused(false);
    }
  }

  bool handle(const glacier::render::InputEvent& event, glacier::Vec2 cursor, glacier::ScrollArea& area) {
    using enum glacier::render::InputEventType;
    const auto bounds = area.geometry();
    const bool inside = bounds.contains(cursor);
    if (area.handleScrollBarEvent(event)) {
      return true;
    }

    if (event.type == MouseWheel && inside) {
      area.handleWheel(event.y, cursor);
      return true;
    }

    if (event.type == MouseMove || event.type == MouseLeave || event.type == MouseDown || event.type == MouseUp) {
      const int index = static_cast<int>((cursor.y - geometry().y - INSET) / SPACING);
      const bool hit = inside && index >= 0 && index < m_count && choice(index)->geometry().contains(cursor);
      for (int row = 0; row < m_count; ++row) {
        auto* box = choice(row);
        box->setHovered(hit && row == index);
        box->setPressed(hit && row == index && m_pressed == row);
      }

      if (event.type == MouseDown && event.button == 1 && hit) {
        focus(index);
        m_pressed = index;
        choice(index)->setPressed(true);
      }

      if (event.type == MouseUp && m_pressed >= 0) {
        const int pressed = std::exchange(m_pressed, -1);
        choice(pressed)->setPressed(false);
        if (hit && pressed == index && event.button == 1) {
          toggle(index);
        }

        return true;
      }

      return inside || m_pressed >= 0;
    }

    if (event.type == KeySpace || event.type == KeyEnter) {
      toggle(m_current);
      return true;
    }

    int next = m_current;
    switch (event.type) {
    case KeyDown:
      ++next;
      break;
    case KeyUp:
      --next;
      break;
    case KeyHome:
      next = 0;
      break;
    case KeyEnd:
      next = m_count - 1;
      break;
    case KeyTab:
      next = (m_current + (event.shift ? -1 : 1) + m_count) % m_count;
      break;
    default:
      return false;
    }

    focus(util::clamp(next, 0, m_count - 1));
    const auto item = choice(m_current)->geometry();
    if (item.y < bounds.y + INSET) {
      area.setScrollOffsetY(area.scrollOffsetY() + item.y - bounds.y - INSET);
    } else if (item.bottom() > bounds.bottom() - INSET) {
      area.setScrollOffsetY(area.scrollOffsetY() + item.bottom() - bounds.bottom() + INSET);
    }

    return true;
  }

private:
  [[nodiscard]] CheckBox* choice(int index) const {
    return m_boxes.at(static_cast<std::size_t>(index));
  }

  void focus(int index) {
    choice(m_current)->setFocused(false);
    m_current = index;
    choice(index)->setFocused(true);
  }

  void toggle(int index) {
    if (index == 0) {
      m_timeline.setAllTracksVisible(choice(0)->checkState() != CheckState::Checked);
    } else {
      m_timeline.setTrackVisible(index - 1, !m_timeline.trackVisible(index - 1));
    }
  }

  AnimationTimeline& m_timeline;
  std::vector<CheckBox*> m_boxes;
  int m_count{};
  int m_current{};
  int m_pressed{-1};
};

void AnimationTimeline::setupTrackList() {
  m_trackList = emplaceChild<glacier::ScrollArea>();
  m_trackList->setObjectName("trackList");
  m_trackList->setVisible(false);
  m_choices = m_trackList->emplaceChild<AnimationTrackChoices>(*this);
  m_trackList->setContentWidget(m_choices);
  m_tracks->toggled.connect([this](bool open) {
    m_choices->reset();
    m_trackList->setVisible(open);
    if (open) {
      m_trackList->setScrollOffsetY(0);
      syncTrackList();
    }
  });
}

void AnimationTimeline::syncTrackList() {
  if (m_trackList == nullptr) {
    return;
  }

  const auto total = m_trackKeys.size();
  const auto hidden = std::ranges::count_if(m_trackKeys, [this](const TrackKey& key) {
    return m_hidden.contains(key);
  });
  m_tracks->setEnabled(total > 0);
  m_tracks->setText(hidden == 0 || geometry().width < 625 ? tr("Tracks") : trFormat("Tracks {}/{}", total - hidden, total));
  if (m_trackList->isVisible()) {
    m_choices->updateChoices();
    placeTrackList();
  }
}

void AnimationTimeline::placeTrackList() {
  if (m_trackList == nullptr || !m_trackList->isVisible()) {
    return;
  }

  const auto bounds = geometry();
  const auto anchor = m_tracks->geometry();
  const auto size = m_choices->sizeHint();
  const float width = util::min(size.width, util::max(0.F, bounds.width - 8));
  const float top = anchor.bottom() + 3;
  const float edge = isRightToLeft() ? anchor.right() - width : anchor.x;
  const float left = util::clamp(edge, bounds.x + 4, util::max(bounds.x + 4, bounds.right() - width - 4));
  const float height = util::min(size.height, util::max(0.F, bounds.bottom() - top - 5));
  m_trackList->setGeometry({.x = left, .y = top, .width = width, .height = height});
}

void AnimationTimeline::closeTrackList() {
  if (m_tracks != nullptr) {
    m_tracks->setChecked(false);
  }
}

bool AnimationTimeline::handleTrackList(const glacier::render::InputEvent& event) {
  using enum glacier::render::InputEventType;
  if (!m_trackList->isVisible()) {
    return false;
  }

  if (event.type == KeyEscape || event.type == FocusLost) {
    closeTrackList();
    return event.type == KeyEscape;
  }

  if (m_choices->handle(event, m_pointer.position, *m_trackList)) {
    return true;
  }

  if (event.type == MouseDown && !m_tracks->geometry().contains(m_pointer.position)) {
    closeTrackList();
    return geometry().contains(m_pointer.position);
  }

  return false;
}

bool AnimationTimeline::trackVisible(int row) const {
  return row >= 0 && static_cast<std::size_t>(row) < m_trackKeys.size() && !m_hidden.contains(m_trackKeys.at(static_cast<std::size_t>(row)));
}

void AnimationTimeline::setTrackVisible(int row, bool visible) {
  if (row < 0 || static_cast<std::size_t>(row) >= m_trackKeys.size() || visible == trackVisible(row) || !commitProperty()) {
    return;
  }

  const auto key = m_trackKeys.at(static_cast<std::size_t>(row));
  if (visible) {
    m_hidden.erase(key);
  } else {
    m_hidden.insert(key);
  }

  visibilityEdited();
}

void AnimationTimeline::setAllTracksVisible(bool visible) {
  if (!commitProperty()) {
    return;
  }

  m_hidden.clear();
  if (!visible) {
    m_hidden.insert(m_trackKeys.begin(), m_trackKeys.end());
  }

  visibilityEdited();
}

void AnimationTimeline::visibilityEdited() {
  updatePlayback();
  syncTrackList();
}

void AnimationTimeline::updatePlayback() {
  AnimationPlayback disabled;
  for (std::size_t index = 0; index < m_trackKeys.size(); ++index) {
    if (!m_hidden.contains(m_trackKeys.at(index))) {
      continue;
    }

    const auto& row = m_actions.rows().at(index);
    switch (row.kind) {
    case Kind::Cell:
      if (row.slot >= 0 && std::cmp_less(row.slot, disabled.hiddenCells.size())) {
        disabled.hiddenCells.set(static_cast<std::size_t>(row.slot));
      }

      break;
    case Kind::Effect:
      disabled.hideEffect = true;
      break;
    case Kind::Flash:
    case Kind::Sound: {
      auto& entries = row.kind == Kind::Flash ? disabled.hiddenFlashes : disabled.mutedSounds;
      for (const auto& action : row.actions) {
        if (action.index >= 0) {
          entries.insert(static_cast<std::size_t>(action.index));
        }
      }

      break;
    }
    case Kind::Timing:
      // Unassigned timings have no visual or audio component.
      break;
    }
  }

  if (m_playback != disabled) {
    m_playback = std::move(disabled);
    playbackChanged.emit();
  }
}
} // namespace editor
