#include "Editor/Database/AnimationActions.hpp"

#include "Editor/Graphics/AnimationType.hpp"
#include "Editor/Graphics/CellAnimation.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <nlohmann/json.hpp>
#include <optional>
#include <utility>

namespace editor {
namespace {
using Action = AnimationActions::Action;
using Json = AnimationActions::Json;
using Kind = AnimationActions::Kind;

const char* timingKey(Kind kind, bool legacy) {
  if (legacy) {
    return "timings";
  }

  return kind == Kind::Flash ? "flashTimings" : "soundTimings";
}

const Json* element(const Json& array, int index) {
  if (!array.is_array() || index < 0 || static_cast<std::size_t>(index) >= array.size()) {
    return nullptr;
  }

  return &array[static_cast<std::size_t>(index)];
}

const Json* data(const Json& record, const Action& action, bool legacy) {
  if (action.kind == Kind::Effect) {
    return &record;
  }

  const bool cell = action.kind == Kind::Cell;
  const auto found = record.find(cell ? "frames" : timingKey(action.kind, legacy));
  if (found == record.end()) {
    return nullptr;
  }

  const auto* value = element(*found, action.index);
  if (value == nullptr) {
    return nullptr;
  }

  return cell ? element(*value, action.slot) : value;
}

void interpolate(Json& value, const Json& next, double fraction) {
  if (!value.is_number() || !next.is_number()) {
    return;
  }

  const double number = std::lerp(value.get<double>(), next.get<double>(), fraction);
  if (!std::isfinite(number) || number < std::numeric_limits<int>::min() || number > std::numeric_limits<int>::max()) {
    return;
  }

  if (value.is_number_integer() && next.is_number_integer()) {
    value = std::lround(number);
  } else {
    value = number;
  }
}

void tween(Json& value, const Json& next, Kind kind, double fraction) {
  if (kind == Kind::Cell) {
    // Pattern, mirror and blend are discrete. Unknown fields stay intact.
    for (const std::size_t field : {1U, 2U, 3U, 4U, 6U}) {
      if (field < value.size() && field < next.size() && value.is_array() && next.is_array()) {
        interpolate(value[field], next[field], fraction);
      }
    }
  } else if (kind == Kind::Sound && value.contains("se") && next.contains("se")) {
    for (const auto* field : {"volume", "pitch", "pan"}) {
      auto& sound = value["se"];
      const auto& after = next["se"];
      if (sound.contains(field) && after.contains(field)) {
        interpolate(sound[field], after[field], fraction);
      }
    }
  }
}

void fade(Json& timing, int elapsed, int duration, bool legacy) {
  const auto color = timing.find(legacy ? "flashColor" : "color");
  if (color == timing.end() || !color->is_array() || color->size() < 4 || !(*color)[3].is_number()) {
    return;
  }

  const double alpha = (*color)[3].get<double>();
  if (alpha >= 0 && alpha <= 255) {
    (*color)[3] = std::lround(alpha * AnimationActions::flashOpacity(elapsed, duration, legacy));
  }
}

bool validFrame(const Json& value) {
  return value.is_number_integer() && value >= 0 && value < 10000;
}
} // namespace

float AnimationActions::flashOpacity(int elapsed, int duration, bool cells) {
  if (elapsed < 0 || elapsed >= duration || duration <= 0) {
    return 0.F;
  }

  // Both players update the flash on its starting tick. Their successive
  // ratios telescope to remaining ticks divided by the original duration.
  const int ticks = cells ? CellAnimation::TICKS_PER_FRAME : 1;
  const auto total = static_cast<std::int64_t>(duration) * ticks;
  const auto passed = (static_cast<std::int64_t>(elapsed) * ticks) + 1;
  return static_cast<float>(total - passed) / static_cast<float>(total);
}

std::optional<AnimationActions::Sample> AnimationActions::sample(const Json& record, int row, int frame) const {
  if (row < 0 || static_cast<std::size_t>(row) >= m_rows.size() || frame < 0) {
    return {};
  }

  const auto& actions = m_rows.at(static_cast<std::size_t>(row)).actions;
  const auto after = std::ranges::upper_bound(actions, frame, {}, &Action::frame);
  if (after == actions.begin()) {
    return {};
  }

  const auto& before = *std::prev(after);
  if (before.kind == Kind::Cell && after == actions.end() && before.frame < frame) {
    return {};
  }

  const bool legacy = animationType(record) == AnimationType::Cells;
  if (before.kind == Kind::Effect) {
    return Sample{.key = before, .value = nullptr, .keyed = true, .frame = frame};
  }

  const auto* value = data(record, before, legacy);
  if (value == nullptr) {
    return {};
  }

  Sample result{.key = before, .value = *value, .keyed = before.frame == frame, .frame = frame};
  if (before.kind == Kind::Flash) {
    fade(result.value, frame - before.frame, before.length, legacy);
  } else if (!result.keyed && after != actions.end()) {
    if (const auto* next = data(record, *after, legacy)) {
      const auto fraction = static_cast<double>(frame - before.frame) / (after->frame - before.frame);
      tween(result.value, *next, before.kind, fraction);
    }
  }

  return result;
}

std::optional<AnimationActions::Insertion> AnimationActions::insert(const Json& record, int row, int frame) const {
  const bool legacy = animationType(record) == AnimationType::Cells;
  if (frame < 0 || frame >= (legacy ? 10000 : 999)) {
    return {};
  }

  const auto active = sample(record, row, frame);
  if (legacy && (row < 0 || (active && active->key.kind == Kind::Cell))) {
    const auto& source = record.at("frames");
    if (source.is_array() && source.empty() && frame == 0) {
      Insertion first{.record = record, .frame = 0};
      first.record.at("frames").push_back(Json::array());
      return first;
    }

    if (!source.is_array() || source.size() >= 10000 || static_cast<std::size_t>(frame) >= source.size() || !source[frame].is_array()) {
      return {};
    }

    Insertion result{.record = record, .frame = frame + 1};
    Json values = source[frame];
    for (std::size_t index = 0; index < m_rows.size(); ++index) {
      const auto& track = m_rows[index];
      if (track.kind != Kind::Cell) {
        continue;
      }

      const auto cell = sample(record, static_cast<int>(index), frame);
      if (!cell || cell->keyed) {
        continue;
      }

      const auto slot = static_cast<std::size_t>(track.slot);
      while (values.size() <= slot) {
        values.push_back(Json::array({-1}));
      }

      values[slot] = cell->value;
    }

    auto& frames = result.record["frames"];
    frames.insert(frames.begin() + result.frame, std::move(values));
    const auto timings = result.record.find("timings");
    if (timings != result.record.end() && timings->is_array()) {
      for (auto& cue : *timings) {
        const auto start = cue.find("frame");
        if (start != cue.end() && validFrame(*start) && *start >= result.frame) {
          *start = start->get<int>() + 1;
        }
      }
    }

    return result;
  }

  if (!active || !active->value.is_object() || active->key.kind == Kind::Effect) {
    return {};
  }

  const int target = frame + (active->keyed ? 1 : 0);
  if (target >= (legacy ? static_cast<int>(record["frames"].size()) : 999)) {
    return {};
  }

  Insertion result{.record = record, .frame = target};
  auto& entries = result.record[timingKey(active->key.kind, legacy)];
  auto cue = active->value;
  cue["frame"] = target;
  entries.push_back(std::move(cue));
  return result;
}
} // namespace editor
