#include "Editor/Database/AnimationTimeline.hpp"
#include "Editor/Graphics/AnimationType.hpp"
#include "glacier/widgets/input/LineEdit.hpp"

#include "Editor/App/FormBindings.hpp"
#include "Editor/Database/AnimationControls.ui.hpp"
#include "Editor/Database/AnimationDetails.hpp"
#include "Editor/Graphics/CellAnimation.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/SizePolicy.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <ratio>
#include <string>
#include <utility>
#include <vector>

namespace editor {
namespace render = glacier::render;
namespace util = glacier::util;
using glacier::PushButton;
using glacier::Rect;
using glacier::Theme;
using glacier::tr;
using glacier::trFormat;
using glacier::Widget;
using Json = nlohmann::ordered_json;

namespace {
constexpr float ROW_HEIGHT = 34;

void replaceTrack(Json& record, const std::string& key, const Json& entries) {
  if (const auto track = record.find(key); track != record.end()) {
    *track = entries;
  } else {
    record.emplace(key, Json(entries));
  }
}

} // namespace

AnimationTimeline::AnimationTimeline() {
  auto* controls = emplaceChild<glacier::JsonLayout>();
  FormBindings form(*controls, "AnimationControls");
  Widget* steps{};
  if (form.load<glacier::generated::ANIMATION_CONTROLS>()) {
    form.bind(m_play, "playAnimation");
    form.bind(steps, "stepKeys");
    form.bind(m_previous, "previousKey");
    form.bind(m_next, "nextKey");
    form.bind(m_loop, "loopPlayback");
    form.bind(m_toggle, "toggleFrameDetails");
    form.bind(m_tracks, "trackVisibility");
    form.bind(m_insert, "insertFrame");
    form.bind(m_remove, "deleteKey");
  }

  if (!form.valid()) {
    controls->setVisible(false);
    setEnabled(false);
    return;
  }

  m_controls = controls;
  // The timeline advances towards the right in every locale.
  steps->setLayoutDirection(glacier::LayoutDirection::LeftToRight);
  for (auto* button : {m_play, m_loop, m_toggle, m_tracks, m_insert, m_remove}) {
    button->setSizePolicy(glacier::SizePolicy::preferred());
  }

  m_play->setMinimumSize({.width = 64, .height = 26});
  setTabStop(true);
  visibilityChanged.connect([this](bool visible) {
    if (!visible) {
      closeTrackList();
      clearPointer();
      m_details->cancelEdit();
      cancelDrag();
      setPlaying(false);
      setFocused(false);
      m_count = 0;
    }
  });

  m_loop->toggled.connect([this](bool loop) {
    if (!loop && m_finished) {
      finishPlayback();
    }
  });

  m_details = emplaceChild<AnimationDetails>();
  m_details->setObjectName("frameDetails");
  m_details->setVisible(false);
  m_toggle->toggled.connect([this](bool) {
    m_overrides.clear();
    changeExpansion();
  });

  m_insert->clicked.connect([this] {
    insertFrame(m_cells ? -1 : m_selectedTrack);
  });
  m_insert->setEnabled(false);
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
    auto* button = emplaceChild<PushButton>("+");
    button->setObjectName(i == 0 ? "addTiming" : "addFlash");
    button->clicked.connect([this, i] {
      const auto row = rowAt(util::rectCenter(m_lanes.at(static_cast<std::size_t>(i)).add->geometry()).y);
      if (row >= 0 && expanded(row) && m_writeRecord && m_actions.sample(m_record, row, m_frame)) {
        insertFrame(row);
      } else {
        addKey(i);
      }
    });

    m_lanes.at(static_cast<std::size_t>(i)).add = button;
    button->setVisible(false);
  }

  setupTrackList();
  refreshLabels();
  m_translation = glacier::translations().changed.connectScoped([this] {
    refreshLabels();
    rebuildRows();
    m_details->setHeaders({tr("Property"), tr("Value")});
    updateDetails();
    setGeometry(geometry());
  });
}

void AnimationTimeline::refreshLabels() {
  m_play->setText(m_playing ? tr("Pause") : tr("Play"));
  m_previous->setToolTip(tr("Previous key"));
  m_next->setToolTip(tr("Next key"));
  m_toggle->setToolTip(tr("Expand or collapse all track properties"));
  m_tracks->setToolTip(tr("Choose which tracks play in the preview"));
  m_insert->setText(m_cells ? tr("Insert frame") : tr("Insert key"));
  m_insert->setToolTip(m_cells ? tr("Insert the values at the playhead as a new frame") : tr("Insert a timing with the current values"));
  m_lanes.front().add->setToolTip(m_cells ? tr("Add timing") : tr("Add sound key"));
  m_lanes.back().add->setToolTip(tr("Add flash key"));
}

glacier::LineEdit* AnimationTimeline::propertyInput() const {
  return detailsVisible() ? m_details->activeInput() : nullptr;
}

bool AnimationTimeline::editingProperty() const {
  return propertyInput() != nullptr;
}

bool AnimationTimeline::hasPendingProperty() const {
  return editingProperty() && m_details->hasPendingEdit();
}

bool AnimationTimeline::commitProperty() {
  return !editingProperty() || m_details->commitEdit();
}

void AnimationTimeline::setFlashPicker(FlashPicker picker) {
  if (m_details == nullptr) {
    return;
  }

  if (!picker) {
    m_details->setFlashPicker({});
    return;
  }

  m_details->setFlashPicker([this, picker = std::move(picker)](const std::string& path, const Json& color) {
    if (isVisible() && detailsVisible() && !m_playing && m_drag == Drag::None) {
      picker(m_record, path, color);
    }
  });
}

void AnimationTimeline::setSoundPicker(SoundPicker picker) {
  if (m_details == nullptr) {
    return;
  }

  if (!picker) {
    m_details->setSoundPicker({});
    return;
  }

  m_details->setSoundPicker([this, picker = std::move(picker)](int index, const Json& cue) {
    if (isVisible() && detailsVisible() && !m_playing && m_drag == Drag::None) {
      picker(index, cue);
    }
  });
}

void AnimationTimeline::setPropertyWriter(PropertyWriter write) {
  if (m_details == nullptr) {
    return;
  }

  if (!write) {
    m_details->setWriter({});
    return;
  }

  m_details->setWriter([this, write = std::move(write)](const std::string& path, Json value, int lane, int key) {
    if (!isVisible() || !detailsVisible() || m_count == 0 || m_drag != Drag::None || m_playing) {
      return false;
    }

    const auto id = m_id;
    const int nextFrame = path.ends_with("/frame") && value.is_number_integer() ? value.get<int>() : m_frame;
    if (!write(m_record, path, std::move(value))) {
      return false;
    }

    // The host reloads the preview and the lane snapshots synchronously.
    // Re-select the exact key, including duplicate starts on a single frame.
    if (isVisible() && m_id == id && lane >= 0 && lane < m_count && key >= 0 && static_cast<size_t>(key) < m_lanes.at(static_cast<std::size_t>(lane)).entries.size()) {
      setFrame(nextFrame);
      selectKey(lane, key);
    }

    return true;
  });
}

void AnimationTimeline::setRecord(const Json& record, std::string_view slot) {
  if (m_controls == nullptr) {
    return;
  }

  if (m_drag != Drag::None || (m_pressed != nullptr)) {
    cancelDrag();
  }

  const bool recordChanged = record != m_record;
  const auto changedProperty = [&](const char* key) {
    const auto old = m_record.find(key);
    const auto value = record.find(key);
    return old == m_record.end() ? value != record.end() : value == record.end() || *old != *value;
  };

  const bool effectChanged = changedProperty("effectName") || changedProperty("speed") || changedProperty("scale") || changedProperty("rotation");
  m_record = record;
  const auto frames = record.find("frames");
  const bool cells = frames != record.end() && frames->is_array();
  const auto id = record.find("id");
  const Json identity = !slot.empty() || id == record.end() ? Json(slot) : *id;
  const int length = cells ? static_cast<int>(util::clamp<size_t>(frames->size(), 1, MAX_CELL_FRAMES)) : 999;
  const bool reset = (m_count == 0) || m_id != identity || m_cells != cells;
  bool changed = reset || length != m_length;
  m_count = cells ? 1 : 2;
  m_cells = cells;
  m_id = identity;
  m_length = length;
  for (int lane = 0; lane < m_count; ++lane) {
    auto& track = m_lanes.at(static_cast<std::size_t>(lane));
    track.key = lane == 0 ? "soundTimings" : "flashTimings";
    if (cells) {
      track.key = "timings";
    }
    const auto it = record.find(track.key);
    const bool missing = it == record.end();
    track.add->setEnabled(AnimationActions::canAddTiming(record, timingKind(lane), 0));
    if (!missing && track.entries == *it) {
      continue;
    }

    if (missing && track.entries.is_array() && track.entries.empty()) {
      continue;
    }

    track.entries = missing ? Json::array() : *it;
    changed = true;
  }

  if (reset) {
    m_scrollY = 0;
    m_playbackTrack = -1;
    closeTrackList();
    m_hidden.clear();
    m_overrides.clear();
    m_arrows.clear();
    m_selectedTrack = -1;
    m_fit = true;
    m_scroll = {};
    m_cell = -1;
  }

  if (reset || effectChanged) {
    m_lifetime = {};
  }

  if (changed || recordChanged) {
    rebuildRows();
  }

  if (!changed) {
    updateDetails();
    return;
  }

  if (reset) {
    refreshLabels();
    m_details->resetRecord();
  }

  setPlaying(false);
  selectKey(-1, -1);
  if (reset) {
    m_first = 0;
  }

  setFrame(reset ? 0 : m_frame);
  setGeometry(geometry());
}

bool AnimationTimeline::detailsVisible() const {
  return (m_details != nullptr) && m_details->isVisible();
}

bool AnimationTimeline::looping() const {
  return (m_controls != nullptr) && m_loop->isChecked();
}

void AnimationTimeline::setLooping(bool loop) {
  if (m_controls != nullptr) {
    m_loop->setChecked(loop);
  }
}

void AnimationTimeline::setRecordWriter(RecordWriter write) {
  m_writeRecord = std::move(write);
  if (m_insert != nullptr) {
    updateDetails();
  }
}

bool AnimationTimeline::insertFrame(int row) {
  if (!m_writeRecord || !commitProperty()) {
    return false;
  }

  const auto next = m_actions.insert(m_record, row, m_frame);
  if (!next) {
    return false;
  }

  setPlaying(false);
  const auto id = m_id;
  const auto write = m_writeRecord;
  const auto snapshot = m_record;
  if (!write(snapshot, next->record)) {
    return false;
  }

  // The host can select another animation while committing the previous one.
  if (m_id != id) {
    return true;
  }

  if (m_record != next->record) {
    // A writer may save without reloading. Keep the database slot that owns the track settings.
    setRecord(next->record, m_id.is_string() ? m_id.get<std::string>() : std::string{});
  }

  setFrame(next->frame);
  return true;
}

int AnimationTimeline::placeCell(int slot, int pattern, int offsetX, int offsetY) {
  if (!m_cells || m_playing || m_drag != Drag::None || !m_writeRecord || !commitProperty()) {
    return -1;
  }

  auto next = m_record;
  const int target = AnimationActions::placeCell(next, m_frame, slot, pattern, offsetX, offsetY);
  if (target < 0) {
    return -1;
  }

  if (next != m_record) {
    // The database writer may replace itself and reload the record synchronously.
    const auto id = m_id;
    const auto write = m_writeRecord;
    const auto snapshot = m_record;
    if (!write(snapshot, next)) {
      return -1;
    }

    if (m_id != id) {
      return target;
    }

    if (m_record == snapshot) {
      const auto frame = m_frame;
      setRecord(next, m_id.is_string() ? m_id.get<std::string>() : std::string{});
      setFrame(frame);
    }
  }

  selectCell(target);
  return target;
}

bool AnimationTimeline::selectCell(int slot) {
  if (!m_cells || slot < 0 || m_drag != Drag::None || !commitProperty()) {
    return false;
  }

  const auto track = std::ranges::find(m_trackKeys, TrackKey{Kind::Cell, slot});
  if (track == m_trackKeys.end()) {
    return false;
  }

  const auto row = static_cast<int>(track - m_trackKeys.begin());
  if (m_actions.at(row, m_frame) == nullptr) {
    return false;
  }

  m_selectedTrack = row;
  selectKey(-1, -1);
  m_cell = slot;
  setExpanded(row, true);
  const auto index = static_cast<std::size_t>(row);
  if (index < m_panels.size() && (rowRect(row).y < geometry().y + HEADER || m_panels.at(index).bottom() > geometry().bottom())) {
    m_scrollY = m_tops.at(index);
    layoutRows();
  }

  return true;
}

bool AnimationTimeline::expanded(int row) const {
  if (row < 0 || row >= std::ssize(m_trackKeys)) {
    return false;
  }

  return m_toggle->isChecked() != m_overrides.contains(m_trackKeys.at(static_cast<size_t>(row)));
}

void AnimationTimeline::changeExpansion() {
  m_details->cancelEdit();
  m_details->clearPointer();
  m_details->setFocused(false);
  updateDetails();
  detailsToggled.emit();
  setGeometry(geometry());
}

void AnimationTimeline::setExpanded(int row, bool open) {
  if (row < 0 || static_cast<std::size_t>(row) >= m_trackKeys.size() || open == expanded(row) || !commitProperty()) {
    return;
  }

  const auto key = m_trackKeys.at(static_cast<size_t>(row));
  if (open == m_toggle->isChecked()) {
    m_overrides.erase(key);
  } else {
    m_overrides.insert(key);
  }

  m_selectedTrack = row;
  changeExpansion();
  if (open && row < std::ssize(m_panels)) {
    const float extra = m_panels.at(static_cast<size_t>(row)).bottom() - geometry().bottom() + 6;
    if (extra > 0) {
      m_scrollY = util::min(m_tops.at(static_cast<size_t>(row)), m_scrollY + static_cast<int>(std::ceil(extra)));
      layoutRows();
    }
  }
}

bool AnimationTimeline::scrollToProperty(int row) {
  if (!detailsVisible()) {
    return false;
  }

  const auto box = m_details->fieldBounds(row);
  const auto panel = m_details->geometry();
  if (box.height <= 0 || panel.height < box.height) {
    return false;
  }

  if (box.y < panel.y) {
    m_scrollY -= static_cast<int>(std::ceil(panel.y - box.y));
  } else if (box.bottom() > panel.bottom()) {
    m_scrollY += static_cast<int>(std::ceil(box.bottom() - panel.bottom()));
  } else {
    return true;
  }

  layoutRows();
  return panel.contains(util::rectCenter(m_details->fieldBounds(row)));
}

void AnimationTimeline::updateDetails() {
  if (m_details == nullptr) {
    return;
  }

  std::vector<int> tracks;
  for (int row = 0; row < std::ssize(m_trackKeys); ++row) {
    if (expanded(row)) {
      tracks.push_back(row);
    }
  }

  m_details->setVisible(!tracks.empty() || (m_trackKeys.empty() && m_toggle->isChecked()));
  if (detailsVisible()) {
    m_details->showTracks(m_record, m_frame, m_actions, tracks);
  }

  if (m_selectedTrack < 0 || static_cast<std::size_t>(m_selectedTrack) >= m_trackKeys.size()) {
    m_selectedTrack = -1;
    for (int row = 0; row < std::ssize(m_trackKeys); ++row) {
      if ((m_actions.at(row, m_frame) != nullptr) && laneFor(m_trackKeys.at(static_cast<std::size_t>(row)).first) >= 0) {
        m_selectedTrack = row;
        break;
      }
    }
  }

  m_insert->setEnabled(m_writeRecord && (m_cells || (m_selectedTrack >= 0 && laneFor(m_trackKeys.at(static_cast<std::size_t>(m_selectedTrack)).first) >= 0 &&
                                                     m_actions.sample(m_record, m_selectedTrack, m_frame).has_value())));
  layoutRows();
}

void AnimationTimeline::setSheets(const std::array<glacier::Image, 2>& sheets) {
  m_sheets = sheets;
}

void AnimationTimeline::setEffectLifetime(EffectLifetime lifetime) {
  if (m_cells || m_grab || m_lifetime == lifetime) {
    return;
  }

  m_lifetime = lifetime;
  rebuildRows();
}

void AnimationTimeline::rebuildRows() {
  std::optional<TrackKey> selected;
  if (m_selectedTrack >= 0 && m_selectedTrack < std::ssize(m_trackKeys)) {
    selected = m_trackKeys.at(static_cast<size_t>(m_selectedTrack));
  }

  m_actions.setRecord(m_record, m_lifetime.frames, true);
  m_trackKeys.clear();
  m_selectedTrack = -1;
  std::map<Kind, int> next;
  for (const auto& row : m_actions.rows()) {
    const TrackKey key{row.kind, row.kind == Kind::Cell ? row.slot : next[row.kind]++};
    if (selected == key) {
      m_selectedTrack = static_cast<int>(m_trackKeys.size());
    }

    m_trackKeys.push_back(key);
  }

  updatePlayback();
  syncTrackList();
  updateDetails();
}

float AnimationTimeline::trackHeight() const {
  return geometry().height;
}

Rect AnimationTimeline::trackRect() const {
  const auto bounds = geometry();
  // Preserve the time axis when an expansion makes the scrollbar appear.
  constexpr float reserve = 14;
  return visualRect({.x = bounds.x + GUTTER, .y = bounds.y + 35, .width = util::max(0.F, bounds.width - GUTTER - 8 - reserve), .height = util::max(0.F, trackHeight() - 38)});
}

void AnimationTimeline::fitFrames() {
  m_fit = true;
  m_first = 0;
  layoutRows();
}

void AnimationTimeline::setFrameWidth(float width) {
  if (width > 0 && std::isfinite(width)) {
    m_fit = false;
    m_step = util::clamp(width, 1.F, 512.F);
    m_pageFrames = visibleFrames();
    m_first = util::clamp(m_first, util::max(0, m_frame - m_pageFrames + 1), m_frame);
  }
}

int AnimationTimeline::visibleFrames() const {
  return util::max(1, static_cast<int>(std::floor((trackRect().width / m_step) + .001F)));
}

int AnimationTimeline::frameAt(float pointerX) const {
  return util::clamp(m_first + static_cast<int>(std::floor((pointerX - trackRect().x) / m_step)), 0, m_length - 1);
}

AnimationTimeline::Scroll::Track AnimationTimeline::scrollTrack() const {
  const auto bounds = geometry();
  const auto viewport = visualRect({.x = bounds.x, .y = bounds.y, .width = bounds.width - 8, .height = bounds.height - 5});
  const int page = util::max(1, static_cast<int>(viewport.height - HEADER));
  return Scroll::track(viewport, HEADER, m_height, page, isRightToLeft());
}

int AnimationTimeline::firstVisibleRow() const {
  const auto top = std::ranges::upper_bound(m_tops, m_scrollY);
  return util::max(0, static_cast<int>(top - m_tops.begin()) - 1);
}

int AnimationTimeline::lastVisibleRow() const {
  const auto bottom = m_scrollY + static_cast<int>(trackHeight() - HEADER - 5);
  return static_cast<int>(std::ranges::lower_bound(m_tops, bottom) - m_tops.begin());
}

Rect AnimationTimeline::rowRect(int row) const {
  if (row < 0 || row >= std::ssize(m_tops)) {
    return {};
  }

  const auto track = trackRect();
  return {.x = track.x, .y = geometry().y + HEADER + static_cast<float>(m_tops.at(static_cast<size_t>(row)) - m_scrollY), .width = track.width, .height = ROW_HEIGHT};
}

int AnimationTimeline::rowAt(float pointerY) const {
  const float top = geometry().y + HEADER;
  if (m_tops.empty() || pointerY < top || pointerY >= geometry().bottom() - 5) {
    return -1;
  }

  const auto next = std::ranges::upper_bound(m_tops, m_scrollY + static_cast<int>(pointerY - top));
  const int row = static_cast<int>(next - m_tops.begin()) - 1;
  return row >= 0 && pointerY < rowRect(row).bottom() ? row : -1;
}

int AnimationTimeline::detailRow(glacier::Vec2 cursor) const {
  const int row = rowAt(cursor.y);
  return row >= 0 && disclosureBounds(row).contains(cursor) ? row : -1;
}

Rect AnimationTimeline::disclosureBounds(int row) const {
  if (row < 0 || row >= std::ssize(m_tops)) {
    return {};
  }

  return visualRect({.x = geometry().x + 4, .y = rowRect(row).y + 3, .width = 25, .height = ROW_HEIGHT - 6});
}

Rect AnimationTimeline::eyeBounds(int row) const {
  if (row < firstVisibleRow() || row >= lastVisibleRow()) {
    return {};
  }

  return visualRect({.x = geometry().x + 29, .y = rowRect(row).y + 3, .width = 26, .height = ROW_HEIGHT - 6});
}

Rect AnimationTimeline::keyBounds(int row, int frame) const {
  const auto* action = m_actions.at(row, frame);
  if (action == nullptr || action->frame != frame || row < firstVisibleRow() || row >= lastVisibleRow()) {
    return {};
  }

  const auto lane = rowRect(row);
  const float center = lane.x + ((static_cast<float>(frame - m_first) + .5F) * m_step);
  const float width = util::min(16.F, m_step);
  if (center < lane.x || center > lane.right()) {
    return {};
  }

  return {.x = center - (width * .5F), .y = lane.bottom() - 15, .width = width, .height = 15};
}

Rect AnimationTimeline::actionBounds(int row, int frame) const {
  const auto* action = m_actions.at(row, frame);
  if (action == nullptr || row < firstVisibleRow() || row >= lastVisibleRow()) {
    return {};
  }

  auto bounds = rowRect(row);
  bounds.x += (static_cast<float>(action->frame - m_first) * m_step) + 1;
  bounds.width = util::max(2.F, (static_cast<float>(action->length) * m_step) - 2);
  bounds.y += 3;
  bounds.height -= 6;
  return bounds;
}

int AnimationTimeline::laneFor(Kind kind) const {
  if (kind == Kind::Cell || kind == Kind::Effect) {
    return -1;
  }

  return !m_cells && kind == Kind::Flash ? 1 : 0;
}

void AnimationTimeline::layoutRows() {
  if (m_details == nullptr) {
    return;
  }

  const auto bounds = geometry();
  m_height = 0;
  m_tops.clear();
  m_panels.assign(m_trackKeys.size(), {});
  const float width = util::max(0.F, bounds.width - 42);
  for (int row = 0; row < std::ssize(m_trackKeys); ++row) {
    m_tops.push_back(m_height);
    m_height += static_cast<int>(ROW_HEIGHT);
    if (expanded(row)) {
      m_height += m_details->trackHeight(row, width);
    }
  }

  m_scrollY = util::clamp(m_scrollY, 0, scrollTrack().maximum);
  m_details->setGeometry({.x = bounds.x + 4, .y = bounds.y + HEADER, .width = util::max(0.F, bounds.width - 8), .height = util::max(0.F, bounds.height - HEADER - 5)});
  const int first = firstVisibleRow();
  const int last = lastVisibleRow();
  for (int row = 0; row < std::ssize(m_trackKeys); ++row) {
    if (expanded(row)) {
      const auto height = static_cast<float>(m_details->trackHeight(row, width));
      m_panels.at(static_cast<size_t>(row)) = visualRect({.x = bounds.x + 20, .y = rowRect(row).bottom(), .width = width, .height = height});
    }
  }

  if (detailsVisible()) {
    m_details->arrangeTracks(m_panels);
  }

  for (int lane = 0; lane < 2; ++lane) {
    auto* button = m_lanes.at(static_cast<std::size_t>(lane)).add;
    if (button == nullptr) {
      continue;
    }

    int target = -1;
    for (int row = first; row < last; ++row) {
      const auto& track = m_actions.rows().at(static_cast<std::size_t>(row));
      const auto box = rowRect(row);
      if (laneFor(track.kind) == lane && box.y + 5 >= bounds.y + HEADER && box.bottom() - 5 <= bounds.bottom() - 5) {
        target = row;
        break;
      }
    }

    button->setVisible(lane < m_count && target >= 0);
    if (button->isVisible()) {
      const float center = util::rectCenter(rowRect(target)).y;
      button->setGeometry(visualRect({.x = bounds.x + GUTTER - 32, .y = center - 12, .width = 24, .height = 24}));
    }
  }

  if (m_fit && !m_grab) {
    const int extent = util::clamp(m_actions.extent(), 1, m_length);
    m_step = util::max(1.F, trackRect().width / static_cast<float>(extent));
    m_pageFrames = visibleFrames();
    m_first = util::clamp(m_first, util::max(0, m_frame - m_pageFrames + 1), m_frame);
    if (m_frame < m_pageFrames) {
      m_first = 0;
    }
  }
}

void AnimationTimeline::setGeometry(const Rect& rect) {
  Widget::setGeometry(rect);
  if (m_controls == nullptr) {
    return;
  }

  if (m_rtl != isRightToLeft()) {
    m_rtl = isRightToLeft();
    cancelDrag();
    clearPointer();
  }

  const bool compact = rect.width < 625;
  m_tracks->setFixedWidth(compact ? 56 : 96);
  const auto toggleText = m_toggle->isChecked() ? tr("Collapse all") : tr("Expand all");
  m_toggle->setText(compact ? "±" : toggleText);
  m_toggle->setFixedWidth(compact ? 28 : 108);
  const auto insertText = m_cells ? tr("Insert frame") : tr("Insert key");
  m_insert->setText(compact ? "+" : insertText);
  m_remove->setText(compact ? "−" : tr("Delete key"));
  m_controls->setGeometry({.x = rect.x + 8, .y = rect.y + 6, .width = util::max(0.F, rect.width - 16), .height = 26});
  placeTrackList();
  layoutRows();

  const bool inView = m_frame >= m_first && m_frame < m_first + m_pageFrames;
  m_pageFrames = visibleFrames();
  if (inView) {
    m_first = util::max(m_first, m_frame - m_pageFrames + 1);
  }

  m_first = util::clamp(m_first, 0, util::max(0, m_length - m_pageFrames));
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
  m_frame = util::clamp(frame, 0, m_length - 1);
  m_first = util::clamp(m_first, m_frame - visibleFrames() + 1, m_frame);
  updateDetails();

  if (old != m_frame) {
    frameChanged.emit(m_frame);
  }
}

void AnimationTimeline::setPlaying(bool playing) {
  if ((m_controls == nullptr) || m_playing == playing) {
    return;
  }

  m_play->setText(playing ? tr("Pause") : tr("Play"));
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

// A final-frame sound may outlast the visual effect. Let it finish unless
// the user pauses, scrubs, changes the record or explicitly cancels.
void AnimationTimeline::finishPlayback() {
  if (m_controls == nullptr) {
    return;
  }

  m_finished = true;
  m_resume = false;

  // Do not spin on an empty or unavailable effect at frame zero.
  if (!looping() || (!m_cells && m_frame == 0)) {
    m_playing = false;
    m_play->setText(tr("Play"));
  }
}

void AnimationTimeline::advance(std::chrono::steady_clock::time_point now) {
  if (!m_playing) {
    return;
  }

  if (m_finished) {
    m_finished = false;
    m_from = 0;
    m_cycle = 0;
    m_start = now;
    movePlayhead(0);
    framesPlayed.emit(0, 0);
    return;
  }

  if (!m_start) {
    m_start = now;
    m_cycle = 0;
  }

  // Measure whole engine ticks from one epoch. Rounding the remainder back
  // to a clock duration at each wrap loses a tick at exact frame boundaries.
  using Ticks = std::chrono::duration<std::int64_t, std::ratio<1, 60>>;
  const auto ticks = std::chrono::duration_cast<Ticks>(now - *m_start).count();
  const auto elapsed = ticks / (m_cells ? CellAnimation::TICKS_PER_FRAME : 1);
  const auto absolute = m_from + elapsed;
  const auto cycle = absolute / m_length;
  const int previous = m_frame;
  const bool ended = cycle > m_cycle;
  const int target = ended ? m_length - 1 : static_cast<int>(absolute % m_length);

  if (cycle < m_cycle || now < *m_start) {
    return;
  }

  if (target > previous) {
    movePlayhead(target);
    framesPlayed.emit(previous + 1, target);
  }

  if (ended && m_cells && looping()) {
    // Skip whole stale cycles if the window was suspended.
    m_cycle = cycle;
    movePlayhead(static_cast<int>(absolute % m_length));
    framesPlayed.emit(0, m_frame);
  } else if (ended) {
    finishPlayback();
  }
}

bool AnimationTimeline::selected(const Action& action) const {
  if (action.kind == Kind::Cell) {
    return action.slot == m_cell && action.frame == m_frame;
  }

  return m_index >= 0 && laneFor(action.kind) == m_lane && m_index == action.index;
}

bool AnimationTimeline::onHandle(const Action& action, float pointerX) const {
  if (action.kind != Kind::Flash) {
    return false;
  }

  const float right = trackRect().x + (static_cast<float>(action.frame + action.length - m_first) * m_step);
  return pointerX >= right - util::min(7.F, static_cast<float>(action.length) * m_step * .4F) && pointerX < right;
}

void AnimationTimeline::selectKey(int lane, int index) {
  m_cell = -1;
  m_lane = lane;
  m_index = index;
  m_remove->setEnabled(index >= 0);
  updateDetails();
  if (index >= 0) {
    keySelected.emit(m_lanes.at(static_cast<std::size_t>(lane)).key, index);
  }
}

void AnimationTimeline::stepKey(int direction) {
  setPlaying(false);
  int target = direction > 0 ? m_length - 1 : 0;
  for (const auto& row : m_actions.rows()) {
    if (direction > 0) {
      const auto next = std::ranges::upper_bound(row.actions, m_frame, {}, &Action::frame);
      if (next != row.actions.end()) {
        target = util::min(target, next->frame);
      }
    } else {
      const auto current = std::ranges::lower_bound(row.actions, m_frame, {}, &Action::frame);
      if (current != row.actions.begin()) {
        target = util::max(target, std::prev(current)->frame);
      }
    }
  }

  setFrame(target);
}

void AnimationTimeline::setTrackWriter(PropertyWriter write) {
  m_writeTrack = std::move(write);
}

bool AnimationTimeline::writeTrack(const std::string& key, const Json& entries) const {
  // A rejected write can reload the panel and replace its callbacks.
  const auto write = m_writeTrack;
  return !write || write(m_record, "/" + key, entries);
}

AnimationTimeline::Kind AnimationTimeline::timingKind(int lane) const {
  if (m_cells) {
    return Kind::Timing;
  }

  return lane == 0 ? Kind::Sound : Kind::Flash;
}

bool AnimationTimeline::addKey(int lane) {
  if (lane < 0 || lane >= m_count) {
    return false;
  }

  auto change = AnimationActions::addTiming(m_record, timingKind(lane), m_frame);
  if (!change) {
    return false;
  }

  setPlaying(false);
  return applyChange(std::move(change));
}

bool AnimationTimeline::deleteKey() {
  if (m_index < 0) {
    return false;
  }

  return applyChange(AnimationActions::removeTiming(m_record, timingKind(m_lane), m_index));
}

void AnimationTimeline::moveKey() {
  if (m_index < 0) {
    return;
  }

  applyChange(AnimationActions::moveTiming(m_record, timingKind(m_lane), m_index, m_frame));
}

void AnimationTimeline::clearPointer() {
  m_pointer = {};
  m_playbackTrack = -1;
  m_pressedTrack = -1;
  m_pressedEye = -1;
  m_hoverEye = -1;
  m_hoverTrack = -1;
  m_scroll = {};
  m_details->clearPointer();
  for (auto* button : {m_play, m_previous, m_next, m_loop, m_toggle, m_tracks, m_insert, m_remove, m_lanes.front().add, m_lanes.back().add}) {
    button->setHovered(false);
  }
}

void AnimationTimeline::cancelDrag() {
  if (m_grab) {
    setFrame(m_origin);
  }

  m_grab.reset();
  m_drag = Drag::None;
  if (m_pressed != nullptr) {
    m_pressed->setPressed(false);
  }

  m_pressed = nullptr;
}

bool AnimationTimeline::applyChange(std::optional<AnimationActions::Change> change) {
  const auto id = m_id;
  if (!change || !writeTrack(change->key, change->entries)) {
    return false;
  }

  if (m_id != id) {
    return true;
  }

  const int timingLane = change->key == "flashTimings" ? 1 : 0;
  const int lane = change->key == "frames" ? -1 : timingLane;
  if (lane >= 0) {
    m_lanes.at(static_cast<std::size_t>(lane)).entries = change->entries;
  }

  replaceTrack(m_record, change->key, change->entries);
  rebuildRows();
  if (lane >= 0 && change->index < 0) {
    m_drag = Drag::None;
    selectKey(-1, -1);
  }

  trackChanged.emit(change->key, std::move(change->entries));
  if (m_id == id && m_count > 0) {
    if (lane >= 0 && lane < m_count && change->index >= 0 && change->index < std::ssize(m_lanes.at(static_cast<std::size_t>(lane)).entries)) {
      selectKey(lane, change->index);
    } else {
      updateDetails();
    }
  }

  return true;
}

void AnimationTimeline::dragTo(float pointerX, float pointerY) {
  const int frame = frameAt(pointerX);
  if (!m_grab) {
    setFrame(frame);
    return;
  }

  const auto& action = *m_grab;
  m_targetRow = rowAt(pointerY);
  if (m_drag == Drag::Resize) {
    m_target = util::clamp(frame + 1 - action.frame, 1, m_cells ? 200 : 999);
    setFrame(action.frame + m_target - 1);
    return;
  }

  m_target = util::clamp(frame - m_offset, 0, m_length - 1);
  setFrame(m_target + m_offset);
}

void AnimationTimeline::dropAction() {
  const auto mode = std::exchange(m_drag, Drag::None);
  const auto action = std::exchange(m_grab, {});
  if (!action) {
    return;
  }

  if (mode == Drag::Resize) {
    applyChange(AnimationActions::resize(m_record, *action, m_target));
    return;
  }

  if (action->kind == Kind::Sound && action->frame == m_target) {
    const auto* other = m_actions.at(m_targetRow, m_target);
    if (other != nullptr && other->kind == Kind::Sound) {
      applyChange(AnimationActions::reorder(m_record, *action, other->index));
    }
  } else if (!applyChange(AnimationActions::move(m_record, *action, m_target)) && action->kind == Kind::Cell) {
    setFrame(m_origin);
  }
}

bool AnimationTimeline::handleEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  if ((m_controls == nullptr) || !isVisible() || !isEnabled()) {
    return false;
  }

  if (m_rtl != isRightToLeft()) {
    setGeometry(geometry());
  }

  m_pointer.update(event);
  const bool tracking = m_pressed != nullptr || m_pressedTrack >= 0 || m_pressedEye >= 0 || m_playbackTrack >= 0 || m_drag != Drag::None;
  if (tracking && event.type == MouseUp && event.button != 1) {
    return false;
  }

  if (tracking && ((event.type == MouseDown && event.button == 1) || (event.type == MouseMove && event.leftButtonHeld == false))) {
    // A native popup or another window can consume the previous release.
    m_pressedTrack = -1;
    m_pressedEye = -1;
    m_playbackTrack = -1;
    cancelDrag();
  }

  if (handleTrackList(event)) {
    return true;
  }

  if (editingProperty() && m_details->editInput(event, m_pointer.position)) {
    return true;
  }

  if (event.type == FocusLost || event.type == KeyEscape) {
    const bool captured = detailsVisible() && m_details->handle(event, m_pointer.position);
    const bool active = captured || m_drag != Drag::None || (m_pressed != nullptr) || m_playing;
    if (m_playing) {
      setPlaying(false);
    } else if (m_finished) {
      playbackCancelled.emit();
    }

    m_details->setFocused(false);
    clearPointer();
    cancelDrag();
    setFocused(false);
    return active;
  }

  const auto cursor = m_pointer.position;
  const auto bounds = geometry();
  const bool hit = bounds.contains(cursor);
  if (event.type == MouseMove || event.type == MouseLeave) {
    const auto* action = trackRect().contains(cursor) ? m_actions.at(rowAt(cursor.y), frameAt(cursor.x)) : nullptr;
    std::string hint;
    if (action != nullptr) {
      if (action->kind == Kind::Effect) {
        hint = trFormat("{} · {} playback frames · authored ticks {}–{}", action->label, action->length, m_lifetime.minTicks, m_lifetime.maxTicks);
      } else if (onHandle(*action, cursor.x)) {
        hint = tr("Drag to change the flash duration");
      } else {
        hint = trFormat("{} · Frame {}", action->label, action->frame + 1);
      }
    }

    if (hint != toolTip()) {
      setToolTip(std::move(hint));
    }
  }

  const bool overDetails = detailsVisible() && m_details->overTrack(cursor);
  const int disclosure = hit ? detailRow(cursor) : -1;
  const int pointed = hit ? rowAt(cursor.y) : -1;
  const int eye = pointed >= 0 && eyeBounds(pointed).contains(cursor) ? pointed : -1;
  if (event.type == MouseMove || event.type == MouseLeave) {
    m_hoverTrack = disclosure;
    m_hoverEye = eye;
    if (disclosure >= 0) {
      setToolTip(expanded(disclosure) ? tr("Hide track properties") : tr("Show track properties"));
    } else if (eye >= 0) {
      setToolTip(trackVisible(eye) ? tr("Disable this track in playback") : tr("Enable this track in playback"));
    } else if (pointed >= 0 && !trackRect().contains(cursor)) {
      const auto& row = m_actions.rows().at(static_cast<std::size_t>(pointed));
      if (row.kind == Kind::Cell && row.firstSheet >= 0) {
        setToolTip(trFormat("Cell {} · {}", row.slot + 1, row.label));
      }
    }
  }

  if (event.type == MouseDown && event.button == 1 && eye >= 0) {
    m_pressedEye = eye;
    return true;
  }

  if (event.type == MouseUp && m_pressedEye >= 0) {
    const int row = std::exchange(m_pressedEye, -1);
    if (row == eye) {
      setTrackVisible(row, !trackVisible(row));
    }

    return true;
  }

  if (event.type == MouseDown && event.button == 1 && disclosure >= 0) {
    m_pressedTrack = disclosure;
    return true;
  }

  // Select a key during playback without seeking, replaying its audio, or
  // changing which property panels the user has opened.
  if (m_playbackTrack >= 0 && event.type == MouseUp) {
    const int row = std::exchange(m_playbackTrack, -1);
    if (keyBounds(row, m_playbackFrame).contains(cursor)) {
      if (const auto* key = m_actions.at(row, m_playbackFrame)) {
        const int lane = laneFor(key->kind);
        const int slot = key->slot;
        m_selectedTrack = row;
        selectKey(lane, lane >= 0 ? key->index : -1);
        m_cell = slot;
      }
    }

    return true;
  }

  if (m_playing && event.type == MouseDown && event.button == 1 && trackRect().contains(cursor)) {
    const int row = rowAt(cursor.y);
    const int frame = frameAt(cursor.x);
    if (row >= 0 && keyBounds(row, frame).contains(cursor)) {
      m_playbackTrack = row;
      m_playbackFrame = frame;
      return true;
    }
  }

  if (event.type == MouseUp && m_pressedTrack >= 0) {
    const int row = std::exchange(m_pressedTrack, -1);
    if (row == disclosure) {
      setExpanded(row, !expanded(row));
    }

    return true;
  }

  if (event.type == MouseDown) {
    if (overDetails && event.button == 1 && m_details->editableAt(cursor)) {
      setPlaying(false);
    }

    setFocused(hit && !overDetails);
    m_details->setFocused(overDetails);
  }

  if (event.type == MouseUp && (m_pressed != nullptr)) {
    auto* button = m_pressed;
    m_pressed = nullptr;
    button->setPressed(false);
    if (button->geometry().contains(cursor)) {
      button->click();
    }

    return true;
  }

  if ((event.type == MouseMove || event.type == MouseUp) && m_drag != Drag::None) {
    dragTo(event.x, event.y);
    if (event.type == MouseUp) {
      dropAction();
    }

    return true;
  }

  if (m_scroll.handle(scrollTrack(), event, m_scrollY)) {
    layoutRows();
    return true;
  }

  for (auto* button : {m_play, m_previous, m_next, m_loop, m_toggle, m_tracks, m_insert, m_remove, m_lanes.front().add, m_lanes.back().add}) {
    if (!button->isVisible()) {
      continue;
    }

    const bool over = hit && button->geometry().contains(cursor);
    if (event.type == MouseMove || event.type == MouseLeave) {
      button->setHovered(event.type == MouseMove && over);
    }

    if (event.type == MouseDown && event.button == 1 && over && button->isEnabled()) {
      m_pressed = button;
      button->setPressed(true);
      return true;
    }
  }

  if (detailsVisible() && (event.type != MouseWheel || overDetails) && m_details->handle(event, cursor)) {
    if (event.type == KeyTab || event.type == KeyUp || event.type == KeyDown) {
      scrollToProperty(m_details->selectedRow());
    }

    return true;
  }

  if (overDetails && (event.type == MouseDown || event.type == MouseUp)) {
    return true;
  }

  if (event.type == MouseWheel && hit) {
    const auto track = trackRect();
    if (event.control && track.contains(cursor)) {
      const float position = cursor.x - track.x;
      const float anchor = static_cast<float>(m_first) + (position / m_step);
      m_fit = false;
      m_step = util::clamp(m_step * std::pow(1.25F, event.y), 1.F, util::max(512.F, track.width));
      m_first = util::clamp(static_cast<int>(std::round(anchor - (position / m_step))), 0, util::max(0, m_length - visibleFrames()));
      m_pageFrames = visibleFrames();
    } else if (!event.shift && scrollTrack().maximum > 0 && cursor.y >= bounds.y + HEADER) {
      m_scrollY = util::clamp(m_scrollY - static_cast<int>(std::round(event.y * ROW_HEIGHT)), 0, scrollTrack().maximum);
      layoutRows();
    } else {
      m_first = util::clamp(m_first - static_cast<int>(event.y * 5), 0, util::max(0, m_length - visibleFrames()));
    }

    return true;
  }

  if (event.type == MouseDown && event.button == 1 && hit) {
    if (!trackRect().contains(cursor)) {
      return true;
    }

    const int row = rowAt(cursor.y);
    if (cursor.y >= bounds.y + HEADER && row < 0) {
      return true;
    }

    setPlaying(false);
    if (event.clicks >= 2 && cursor.y < bounds.y + HEADER) {
      fitFrames();
      return true;
    }

    const int frame = frameAt(event.x);
    m_selectedTrack = row;
    const bool onKey = row >= 0 && keyBounds(row, frame).contains(cursor);
    m_origin = frame;
    if (const auto* found = m_actions.at(row, frame); found != nullptr && found->kind != Kind::Effect) {
      const auto action = *found;
      const int lane = laneFor(action.kind);
      const bool resize = !onKey && onHandle(action, cursor.x);
      setFrame(frame);
      selectKey(lane, lane >= 0 ? action.index : -1);
      m_cell = action.slot;
      m_drag = resize ? Drag::Resize : Drag::Key;
      m_grab = action;
      m_offset = frame - action.frame;
      m_target = resize ? action.length : action.frame;
      m_targetRow = row;
      return true;
    }

    setFrame(frame);
    if (row >= 0 && event.clicks >= 2) {
      const int lane = laneFor(m_actions.rows().at(static_cast<std::size_t>(row)).kind);
      if (lane >= 0) {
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
    const int target = event.type == KeyEnd ? m_length - 1 : m_frame + delta;
    setFrame(event.type == KeyHome ? 0 : target);
    if (event.shift) {
      moveKey();
    }

    return true;
  }

  return false;
}

void AnimationTimeline::paint(render::Renderer& renderer, const Theme& theme) {
  if (m_controls == nullptr) {
    return;
  }

  if (m_rtl != isRightToLeft()) {
    setGeometry(geometry());
  }

  advance(renderer.frameTime());
  const auto bounds = geometry();
  const auto& palette = theme.palette;
  renderer.drawRect(bounds, palette.surface, palette.border, theme.metrics.cornerRadius);
  renderer.pushClipRect(bounds);
  paintActions(renderer, theme);
  renderer.popClipRect();
}
} // namespace editor
