#include "Editor/Database/AnimationActions.hpp"
#include "Database/Globals.hpp"
#include "Editor/Graphics/AnimationType.hpp"
#include "Editor/Graphics/CellAnimation.hpp"
#include "Editor/Graphics/FlashScopePriv.hpp"
#include "glacier/core/Translation.hpp"
#include <magic_enum/magic_enum.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <iterator>
#include <limits>
#include <optional>
#include <queue>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace editor {
namespace {
using Action = AnimationActions::Action;
using Change = AnimationActions::Change;
using Json = AnimationActions::Json;
using Kind = AnimationActions::Kind;
using Row = AnimationActions::Row;
using glacier::tr;
using glacier::trFormat;

constexpr int MAX_FRAME = MAX_CELL_FRAMES - 1;
constexpr int EFFECT_FRAMES = 999;
constexpr int CELL_COUNT = 16;
constexpr int SHEET_SIZE = 100;

const Json& field(const Json& object, const char* name) {
  static const Json missing;
  const auto found = object.find(name);
  return found == object.end() ? missing : *found;
}

int count(const Json& entries) {
  return entries.is_array() ? static_cast<int>(std::min<std::size_t>(entries.size(), std::numeric_limits<int>::max())) : 0;
}

int number(const Json& value, int limit) {
  if (!value.is_number_integer()) {
    return -1;
  }

  const auto raw = value.get<double>();
  return raw >= 0 && raw <= limit ? static_cast<int>(raw) : -1;
}

std::string text(const Json& entry, const char* name) {
  const auto& value = field(entry, name);
  return value.is_string() ? value.get<std::string>() : std::string{};
}

int cellPattern(const Json& cell) {
  return cell.is_array() && !cell.empty() ? number(cell.front(), (2 * SHEET_SIZE) - 1) : -1;
}

void groupResourceKeys(Row& row, const Json& record) {
  if (row.kind != Kind::Cell && row.kind != Kind::Sound) {
    return;
  }

  const auto sheet = [&](const char* name) -> std::string_view {
    const auto& value = field(record, name);
    return value.is_string() ? value.get_ref<const std::string&>() : std::string_view{};
  };

  const std::array names{sheet("animation1Name"), sheet("animation2Name")};
  std::string_view previous;
  int first = -1;
  int end = -1;
  for (const auto& action : row.actions) {
    const std::string_view name = row.kind == Kind::Cell ? names.at(static_cast<std::size_t>(action.pattern / SHEET_SIZE)) : std::string_view(action.label);
    if (row.kind == Kind::Cell && row.firstSheet < 0 && !name.empty()) {
      row.firstSheet = action.pattern / SHEET_SIZE;
      row.label = name;
    }

    if (name.empty() || name != previous || action.frame != end) {
      first = action.frame;
    } else if (first + 1 == end) {
      row.resourceRuns.push_back({.first = first, .end = action.frame + 1});
    } else {
      row.resourceRuns.back().end = action.frame + 1;
    }

    previous = name;
    end = action.frame + 1;
  }
}

void cells(std::vector<Row>& rows, const Json& frames) {
  std::array<std::vector<Action>, CELL_COUNT> slots;
  const int size = std::min(count(frames), MAX_FRAME + 1);
  for (int frame = 0; frame < size; ++frame) {
    const auto& parts = frames[frame];
    const int end = std::min(count(parts), CELL_COUNT);
    for (int slot = 0; slot < end; ++slot) {
      const int pattern = cellPattern(parts[slot]);
      if (pattern >= 0) {
        slots.at(static_cast<std::size_t>(slot)).push_back({.kind = Kind::Cell, .index = frame, .slot = slot, .frame = frame, .pattern = pattern, .label = trFormat("Pattern {}", pattern + 1)});
      }
    }
  }

  for (int slot = 0; slot < CELL_COUNT; ++slot) {
    if (!slots.at(static_cast<std::size_t>(slot)).empty()) {
      rows.push_back({.kind = Kind::Cell, .slot = slot, .label = trFormat("Cell {}", slot + 1), .actions = std::move(slots.at(static_cast<std::size_t>(slot))), .intervals = {}, .resourceRuns = {}});
    }
  }
}

bool timingKind(bool cells, Kind kind) {
  return cells ? kind == Kind::Timing : (kind == Kind::Sound || kind == Kind::Flash);
}

const char* track(bool legacy, Kind kind) {
  if (legacy) {
    return "timings";
  }

  return kind == Kind::Sound ? "soundTimings" : "flashTimings";
}

std::optional<Action> timing(const Json& entry, int index, bool legacy, Kind kind) {
  const int frame = number(field(entry, "frame"), MAX_FRAME);
  if (frame < 0) {
    return {};
  }

  // Empty named MZ entries remain selectable. An MV entry carrying neither
  // component belongs only on the Timing row, including disabled flashes.
  const auto sound = text(field(entry, "se"), "name");
  const auto scope = legacy ? flashScope(field(entry, "flashScope")) : FlashScope::Target;
  Action action{.kind = kind, .index = index, .frame = frame, .label = {}};
  switch (kind) {
  case Kind::Timing:
    if (!legacy || !sound.empty() || scope > FlashScope::None) {
      return {};
    }

    action.label = trFormat("Timing {}", index + 1);
    break;
  case Kind::Sound:
    if (legacy && sound.empty()) {
      return {};
    }

    action.label = sound.empty() ? trFormat("Sound {}", index + 1) : sound;
    break;
  case Kind::Flash:
    if (scope <= FlashScope::None) {
      return {};
    }

    // A malformed or missing duration has a selectable start marker only.
    action.length = std::max(1, number(field(entry, legacy ? "flashDuration" : "duration"), MAX_FRAME + 1));
    if (!legacy) {
      action.label = trFormat("Flash {}", index + 1);
    } else if (scope == FlashScope::Hide_Target) {
      action.label = tr("Hide target");
    } else {
      action.label = scope == FlashScope::Screen ? tr("Screen") : tr("Target");
    }
    break;
  default:
    return {};
  }

  return action;
}

std::string title(Kind kind, int lane) {
  switch (kind) {
  case Kind::Sound:
    return lane == 0 ? tr("Sound") : trFormat("Sound {}", lane + 1);
  case Kind::Flash:
    return lane == 0 ? tr("Flash") : trFormat("Flash {}", lane + 1);
  default:
    return lane == 0 ? tr("Timing") : trFormat("Timing {}", lane + 1);
  }
}

void timings(std::vector<Row>& rows, const Json& record, bool legacy, Kind kind) {
  std::vector<Action> actions;
  const auto& entries = field(record, track(legacy, kind));
  const int size = count(entries);
  for (int index = 0; index < size; ++index) {
    if (auto action = timing(entries[index], index, legacy, kind)) {
      actions.push_back(std::move(*action));
    }
  }

  if (actions.empty()) {
    if (!legacy || kind == Kind::Timing) {
      rows.push_back({.kind = kind, .label = title(kind, 0), .actions = {}, .intervals = {}, .resourceRuns = {}});
    }

    return;
  }

  // Stable ordering leaves simultaneous cues in their original playback
  // order. Reuse the lowest free row even when older rows end out of order.
  std::ranges::stable_sort(actions, {}, &Action::frame);
  using End = std::pair<int, int>;
  std::priority_queue<End, std::vector<End>, std::greater<>> busy;
  std::priority_queue<int, std::vector<int>, std::greater<>> available;
  const auto first = rows.size();
  for (auto& action : actions) {
    while (!busy.empty() && busy.top().first <= action.frame) {
      available.push(busy.top().second);
      busy.pop();
    }

    int lane = static_cast<int>(rows.size() - first);
    if (available.empty()) {
      rows.push_back({.kind = kind, .label = title(kind, lane), .actions = {}, .intervals = {}, .resourceRuns = {}});
    } else {
      lane = available.top();
      available.pop();
    }

    busy.emplace(action.frame + action.length, lane);
    rows.at(first + static_cast<std::size_t>(lane)).actions.push_back(std::move(action));
  }
}

bool matchesCell(const Json& frames, const Action& action) {
  return action.kind == Kind::Cell && action.index >= 0 && action.index < count(frames) && action.frame == action.index && action.slot >= 0 && action.slot < CELL_COUNT &&
         action.slot < count(frames[action.index]) && action.pattern >= 0 && cellPattern(frames[action.index][action.slot]) == action.pattern;
}

std::optional<Change> moveCell(const Json& frames, const Action& action, int frame) {
  if (!matchesCell(frames, action) || frame >= count(frames) || !frames[frame].is_array()) {
    return {};
  }

  const int slot = action.slot;
  const auto& target = frames[frame];
  Json gap = Json::array({-1});
  if (slot < count(target) && !target[slot].is_null()) {
    const auto& cell = target[slot];
    if (!cell.is_array() || (!cell.empty() && (!cell.front().is_number_integer() || cell.front().get<double>() >= 0))) {
      return {};
    }

    // Preserve even extension fields on an existing hidden cell.
    gap = cell;
  }

  Change change{.key = "frames", .entries = frames, .index = frame};
  auto& from = change.entries[action.index];
  auto& to = change.entries[frame];
  // The MV player reads cell[0] on every slot before the frame's end.
  // Never insert a null when a shorter frame needs intermediate slots.
  while (count(to) <= slot) {
    to.push_back(Json::array({-1}));
  }

  to[slot] = std::move(from[slot]);
  from[slot] = std::move(gap);
  return change;
}

bool matchesTiming(const Json& entries, const Action& action, bool legacy) {
  if (action.index < 0 || action.index >= count(entries) || action.slot != -1) {
    return false;
  }

  const auto current = timing(entries[action.index], action.index, legacy, action.kind);
  return current && current->frame == action.frame && current->length == action.length && current->label == action.label;
}
} // namespace

void AnimationActions::setRecord(const Json& record, int effectFrames, bool includeEffectSettings) {
  m_rows.clear();
  m_extent = 1;
  const auto type = animationType(record);
  if (type == AnimationType::Unknown) {
    return;
  }

  const bool legacy = type == AnimationType::Cells;
  if (legacy) {
    cells(m_rows, field(record, "frames"));
    m_extent = std::max(1, count(field(record, "frames")));
    timings(m_rows, record, true, Kind::Timing);
  } else {
    const auto name = text(record, "effectName");
    if (effectFrames > 0 && !name.empty()) {
      m_rows.push_back({.kind = Kind::Effect, .label = tr("Effect"), .actions = {{.kind = Kind::Effect, .length = effectFrames, .label = name}}, .intervals = {}, .resourceRuns = {}});
    } else if (includeEffectSettings && std::ranges::any_of(std::array{"effectName", "rotation", "displayType", "scale", "speed", "offsetX", "offsetY", "alignBottom"}, [&](const char* key) {
                 return record.contains(key);
               })) {
      // Settings can be edited before the effect has run. Only an observed
      // endpoint can supply an action and a corresponding time interval.
      m_rows.push_back({.kind = Kind::Effect, .label = tr("Effect"), .actions = {}, .intervals = {}, .resourceRuns = {}});
    }
  }

  timings(m_rows, record, legacy, Kind::Sound);
  timings(m_rows, record, legacy, Kind::Flash);
  for (auto& row : m_rows) {
    if (legacy) {
      groupResourceKeys(row, record);
    }

    // A slot can vanish for several frames and then return. Keep the gaps
    // independent of any values interpolated for the editor.
    for (const auto& action : row.actions) {
      const int end = action.frame + action.length;
      if (!row.intervals.empty() && row.intervals.back().end == action.frame) {
        row.intervals.back().end = end;
      } else {
        row.intervals.push_back({.first = action.frame, .end = end});
      }
    }

    if (!legacy && !row.intervals.empty()) {
      m_extent = std::max(m_extent, row.intervals.back().end);
    }
  }
}

const AnimationActions::Action* AnimationActions::at(int row, int frame) const {
  if (row < 0 || static_cast<std::size_t>(row) >= m_rows.size() || frame < 0) {
    return nullptr;
  }

  const auto& actions = m_rows.at(static_cast<std::size_t>(row)).actions;
  const auto next = std::ranges::upper_bound(actions, frame, {}, &Action::frame);
  if (next == actions.begin()) {
    return nullptr;
  }

  const auto& action = *std::prev(next);
  return frame - action.frame < action.length ? &action : nullptr;
}

int AnimationActions::placeCell(Json& record, int frame, int slot, int pattern, int offsetX, int offsetY) {
  const auto frames = record.find("frames");
  if (frames == record.end() || frame < 0 || frame >= count(*frames) || slot < -1 || slot >= CELL_COUNT || pattern < 0 || pattern >= 2 * SHEET_SIZE) {
    return -1;
  }

  constexpr int halfWidth = CellAnimation::WIDTH / 2;
  constexpr int halfHeight = CellAnimation::HEIGHT / 2;
  if (offsetX < -halfWidth || offsetX > halfWidth || offsetY < -halfHeight || offsetY > halfHeight) {
    return -1;
  }

  auto& cells = frames->at(static_cast<std::size_t>(frame));
  if (!cells.is_array()) {
    return -1;
  }

  const auto freeSlot = [&cells](int index) {
    if (index >= count(cells)) {
      return true;
    }

    const auto& cell = cells.at(static_cast<std::size_t>(index));
    return cell.is_null() || (cell.is_array() && (cell.empty() || (cell.front().is_number_integer() && cell.front() < 0)));
  };

  if (slot == -1) {
    slot = 0;
    while (slot < CELL_COUNT && !freeSlot(slot)) {
      ++slot;
    }

    if (slot == CELL_COUNT) {
      return -1;
    }
  }

  const auto index = static_cast<std::size_t>(slot);
  if (!freeSlot(slot) && cellPattern(cells.at(index)) < 0) {
    return -1;
  }

  // MV reads the pattern of every preceding slot, including empty ones.
  while (cells.size() <= index) {
    cells.push_back(Json::array({-1}));
  }

  auto& cell = cells.at(index);
  if (cell.is_null()) {
    cell = Json::array();
  }

  // Only fill missing fields for a new cell. Moving a sparse authored cell
  // must preserve omitted optional fields and plugin-specific trailing data.
  const bool fresh = freeSlot(slot);
  const auto defaults = Json::array({pattern, offsetX, offsetY, 100, 0, 0, 255, 1});
  const auto required = fresh ? defaults.size() : std::size_t{3};
  while (cell.size() < required) {
    cell.push_back(defaults.at(cell.size()));
  }

  cell.at(0) = pattern;
  cell.at(1) = offsetX;
  cell.at(2) = offsetY;
  return slot;
}

std::optional<AnimationActions::CellSource> AnimationActions::source(const Json& record, const Action& action) {
  if (!matchesCell(field(record, "frames"), action)) {
    return {};
  }

  const bool second = action.pattern >= SHEET_SIZE;
  const auto name = text(record, second ? "animation2Name" : "animation1Name");
  if (name.empty()) {
    return {};
  }

  const int hue = number(field(record, second ? "animation2Hue" : "animation1Hue"), 360);
  const int tile = action.pattern % SHEET_SIZE;
  return CellSource{.name = name, .hue = std::max(0, hue), .x = tile % 5 * CellSource::SIZE, .y = tile / 5 * CellSource::SIZE};
}

bool AnimationActions::canAddTiming(const Json& record, Kind kind, int frame) {
  const bool cells = animationType(record) == AnimationType::Cells;
  if (!record.is_object() || !timingKind(cells, kind)) {
    return false;
  }

  // An empty MV animation still has a playhead, but no frame to own a timing.
  if (frame < 0 || frame > MAX_FRAME || frame >= (cells ? count(field(record, "frames")) : EFFECT_FRAMES)) {
    return false;
  }

  const auto entries = record.find(track(cells, kind));
  return entries == record.end() || entries->is_array();
}

std::optional<AnimationActions::Change> AnimationActions::addTiming(const Json& record, Kind kind, int frame) {
  if (!canAddTiming(record, kind, frame)) {
    return {};
  }

  const bool cells = kind == Kind::Timing;
  const auto* key = track(cells, kind);
  const auto entries = record.find(key);
  Change change{.key = key, .entries = entries == record.end() ? Json::array() : *entries};
  change.index = count(change.entries);
  Json entry = {{"frame", frame}};
  if (kind != Kind::Flash) {
    entry.emplace("se", Json{{"name", ""}, {"pan", 0}, {"pitch", 100}, {"volume", 90}});
  }

  if (cells) {
    entry.emplace("flashColor", Json{255, 255, 255, 255});
    entry.emplace("flashDuration", 2);
    entry.emplace("flashScope", magic_enum::enum_integer(FlashScope::None));
  } else if (kind == Kind::Flash) {
    entry.emplace("duration", 30);
    entry.emplace("color", Json{255, 255, 255, 255});
  }

  change.entries.push_back(std::move(entry));
  return change;
}

std::optional<AnimationActions::Change> AnimationActions::removeTiming(const Json& record, Kind kind, int index) {
  const bool cells = animationType(record) == AnimationType::Cells;
  if (!timingKind(cells, kind)) {
    return {};
  }

  const auto* key = track(cells, kind);
  const auto& entries = field(record, key);
  if (index < 0 || index >= count(entries)) {
    return {};
  }

  Change change{.key = key, .entries = entries};
  change.entries.erase(static_cast<std::size_t>(index));
  return change;
}

std::optional<AnimationActions::Change> AnimationActions::move(const Json& record, const Action& action, int frame) {
  if (frame < 0 || frame > MAX_FRAME || frame == action.frame) {
    return {};
  }

  const auto& frames = field(record, "frames");
  if (action.kind == Kind::Cell) {
    return moveCell(frames, action, frame);
  }

  const bool legacy = animationType(record) == AnimationType::Cells;
  const auto* key = track(legacy, action.kind);
  const auto& entries = field(record, key);
  if (!matchesTiming(entries, action, legacy)) {
    return {};
  }

  return moveTiming(record, legacy ? Kind::Timing : action.kind, action.index, frame);
}

std::optional<AnimationActions::Change> AnimationActions::moveTiming(const Json& record, Kind kind, int index, int frame) {
  if (!canAddTiming(record, kind, frame)) {
    return {};
  }

  const auto* key = track(kind == Kind::Timing, kind);
  const auto& entries = field(record, key);
  if (index < 0 || index >= count(entries)) {
    return {};
  }

  const auto slot = static_cast<std::size_t>(index);
  const auto current = number(field(entries.at(slot), "frame"), MAX_FRAME);
  if (current < 0 || current == frame) {
    return {};
  }

  Change change{.key = key, .entries = entries, .index = index};
  change.entries.at(slot).at("frame") = frame;
  return change;
}

std::optional<AnimationActions::Change> AnimationActions::resize(const Json& record, const Action& action, int length) {
  const bool legacy = animationType(record) == AnimationType::Cells;
  const int limit = legacy ? 200 : 999;
  if (action.kind != Kind::Flash || length < 1 || length > limit || action.length == length) {
    return {};
  }

  const auto* key = track(legacy, action.kind);
  const auto& entries = field(record, key);
  const auto* duration = legacy ? "flashDuration" : "duration";
  if (!matchesTiming(entries, action, legacy) || number(field(entries[action.index], duration), limit) < 1) {
    return {};
  }

  Change change{.key = key, .entries = entries, .index = action.index};
  change.entries[action.index][duration] = length;
  return change;
}

std::optional<AnimationActions::Change> AnimationActions::reorder(const Json& record, const Action& action, int index) {
  if (action.kind != Kind::Sound || index == action.index) {
    return {};
  }

  const bool legacy = animationType(record) == AnimationType::Cells;
  const auto* key = track(legacy, action.kind);
  const auto& entries = field(record, key);
  const auto sound = [&](int slot) {
    return timing(entries[slot], slot, legacy, Kind::Sound).has_value();
  };

  if (index < 0 || index >= count(entries) || !matchesTiming(entries, action, legacy) || !sound(index)) {
    return {};
  }

  // Rotate only actual sound slots. Nulls, unrecognized entries and MV
  // flash-only timings retain their positions. Combined keys stay intact.
  Change change{.key = key, .entries = entries, .index = index};
  const int step = index < action.index ? -1 : 1;
  int current = action.index;
  for (int slot = action.index; slot != index;) {
    slot += step;
    if (sound(slot)) {
      change.entries[current].swap(change.entries[slot]);
      current = slot;
    }
  }

  return change;
}
} // namespace editor
