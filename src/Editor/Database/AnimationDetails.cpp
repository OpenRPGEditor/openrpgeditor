#include "Editor/Database/AnimationDetails.hpp"
#include "Database/FlashColor.hpp"
#include "Database/Globals.hpp"
#include "Editor/Database/AnimationActions.hpp"
#include "Editor/Graphics/AnimationType.hpp"
#include "Editor/Graphics/FlashScopePriv.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/views/TreeView.hpp"
#include <magic_enum/magic_enum.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <format>
#include <initializer_list>
#include <iterator>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace editor {
namespace {
namespace render = glacier::render;
namespace util = glacier::util;
using Json = nlohmann::ordered_json;
using glacier::Rect;
using glacier::tr;
using glacier::TreeNode;
using glacier::trFormat;
using glacier::Vec2;

const Json& field(const Json& entry, const char* name) {
  static const Json missing;
  const auto value = entry.find(name);
  return value == entry.end() ? missing : *value;
}

int number(const Json& value, int fallback = 0) {
  if (!value.is_number()) {
    return fallback;
  }

  const auto scalar = value.get<double>();
  return scalar >= -1000000 && scalar <= 1000000 ? static_cast<int>(scalar) : fallback;
}

std::string text(const Json& entry, const char* key) {
  const auto& value = field(entry, key);
  return value.is_string() && !value.get_ref<const std::string&>().empty() ? value.get<std::string>() : tr("None");
}

std::string choice(int value, std::initializer_list<std::string> choices) {
  return value < 0 || static_cast<std::size_t>(value) >= choices.size() ? std::to_string(value) : *(choices.begin() + value);
}

TreeNode& item(std::vector<TreeNode>& entries, std::string title, std::string value) {
  auto& node = entries.emplace_back();
  node.label = std::move(title);
  node.columns.push_back(std::move(value));
  node.expanded = false;
  return node;
}

const Json& part(const Json& value, std::size_t index) {
  static const Json missing;
  return value.is_array() && index < value.size() ? value.at(index) : missing;
}

bool hasSound(const Json& timing) {
  const auto& name = field(field(timing, "se"), "name");
  return name.is_string() && !name.get_ref<const std::string&>().empty();
}

int frameNumber(const Json& timing) {
  const auto& frame = field(timing, "frame");
  return frame.is_number_integer() ? number(frame, -1) : -1;
}

std::string frameCount(int count) {
  return count == 1 ? tr("1 frame") : trFormat("{} frames", count);
}

// Only the inspector holds the nearest endpoint. Playback and insertion
// still see an absent cell before its first key and after its last.
std::optional<AnimationActions::Sample> inspectFrame(const Json& record, const AnimationActions& actions, int track, int frame) {
  const auto& keys = actions.rows().at(static_cast<std::size_t>(track)).actions;
  if (keys.empty()) {
    return {};
  }

  int source = std::max(frame, keys.front().frame);
  if (keys.front().kind == AnimationActions::Kind::Cell) {
    source = std::min(source, keys.back().frame);
  }

  auto sample = actions.sample(record, track, source);
  if (sample && source != frame) {
    sample->keyed = false;
  }

  return sample;
}
} // namespace

// Borrow the frame and lane snapshots only while constructing the rows.
struct AnimationDetails::Builder {
  AnimationDetails* view{};
  const Json* record{};
  const Json* moving{};
  const Json* selected{};
  bool cells{};
  const AnimationActions::Sample* sample{};
  int track{-1};

  void scalar(std::vector<TreeNode>& rows, std::string label, const Json& value, std::string_view suffix = {}) const {
    if (value.is_number()) {
      item(rows, std::move(label), value.dump() + std::string(suffix));
    } else if (sample != nullptr) {
      item(rows, std::move(label), "—");
    }
  }

  [[nodiscard]] int start(const Json& timing) const {
    return &timing == moving ? view->m_frame : frameNumber(timing);
  }

  std::vector<TreeNode>& group(Kind kind, std::size_t index, std::string label, std::string summary, const Json* timing = nullptr) {
    const bool active = (timing != nullptr) && timing == selected;
    const Source source{.kind = kind, .index = index};
    auto& header = item(view->roots(), std::move(label), std::move(summary));
    view->m_sections.push_back({.source = source, .active = active, .fields = {}, .track = track, .sampled = sample != nullptr && !sample->keyed});
    if (track >= 0) {
      header.expanded = true;
      return header.children;
    }

    if (const auto saved = view->m_expanded.find(source); saved != view->m_expanded.end()) {
      header.expanded = saved->second;
    } else if (active) {
      const auto previous = view->m_defaults.find(kind);
      header.expanded = previous == view->m_defaults.end() || previous->second;
    }

    return header.children;
  }

  // Only attach an editor to a source value with the expected type. No
  // control for a missing value can insert a default into a sparse record.
  void target(const Json& value, std::string path, int low, int high, Mode mode = Mode::Integer, int offset = 0) const {
    if (!view->m_writer || (sample != nullptr && !sample->keyed)) {
      return;
    }

    if (mode == Mode::Color) {
      if (!rpgm::readFlashColor(value)) {
        return;
      }
    } else if (mode == Mode::Sound) {
      if (!(cells && value.is_null()) && !field(value, "name").is_string()) {
        return;
      }
    } else if (mode == Mode::Filename) {
      if (!value.is_string()) {
        return;
      }
    } else if ((mode != Mode::Toggle || !value.is_boolean()) && (!(mode == Mode::Decimal ? value.is_number() : value.is_number_integer()) || value < low || value > high)) {
      return;
    }

    auto& section = view->m_sections.back();
    const auto [kind, index] = section.source;
    int lane = -1;
    if (kind == Kind::Sound || kind == Kind::Flash || kind == Kind::Timing) {
      lane = cells || kind != Kind::Flash ? 0 : 1;
      const auto* trackName = lane == 0 ? "soundTimings" : "flashTimings";
      path = std::format("/{}/{}{}", cells ? "timings" : trackName, index, path);
    } else if (kind == Kind::Cell) {
      path = std::format("/frames/{}/{}{}", view->m_frame, index, path);
    }

    const int child = static_cast<int>(view->roots().back().children.size()) - 1;
    section.fields.emplace(child, Target{.path = std::move(path), .original = value, .mode = mode, .low = low, .high = high, .offset = offset, .lane = lane, .key = static_cast<int>(index)});
  }

  void timingFrame(std::vector<TreeNode>& rows, const Json& timing) const {
    item(rows, tr("Start frame"), std::to_string(start(timing) + 1));
    const int last = cells ? static_cast<int>(std::min<std::size_t>(field(*record, "frames").size(), MAX_CELL_FRAMES)) - 1 : 998;
    target(field(timing, "frame"), "/frame", 0, last, Mode::Integer, 1);
  }

  void soundName(std::vector<TreeNode>& rows, const Json& sound) const {
    if (field(sound, "name").is_string()) {
      item(rows, tr("Filename"), text(sound, "name"));
      target(field(sound, "name"), "/se/name", 0, 0, Mode::Filename);
    }

    if (view->m_soundPicker && (field(sound, "name").is_string() || (cells && sound.is_null()))) {
      item(rows, tr("Sound Effect"), tr("Choose…"));
      target(sound, "/se", 0, 0, Mode::Sound);
    }
  }

  void scopeField(std::vector<TreeNode>& rows, const Json& timing, FlashScope scope) const {
    const auto& rawScope = field(timing, "flashScope");
    if (!cells || rawScope != magic_enum::enum_integer(scope)) {
      return;
    }

    const auto& duration = field(timing, "flashDuration");
    const bool editable = view->m_writer && duration.is_number_integer() && duration >= 1 && duration <= 200 && rpgm::readFlashColor(field(timing, "flashColor"));
    if ((scope != FlashScope::None) || editable) {
      item(rows, tr("Scope"), choice(magic_enum::enum_integer(scope), {tr("None"), tr("Target"), tr("Screen"), tr("Hide target")}));
      if (editable) {
        target(rawScope, "/flashScope", magic_enum::enum_integer(FlashScope::None), magic_enum::enum_integer(FlashScope::Hide_Target), Mode::Choice);
      }
    }
  }

  void sounds(const Json& timings) {
    if (!timings.is_array()) {
      return;
    }

    const std::size_t first = (sample != nullptr) ? static_cast<std::size_t>(sample->key.index) : 0;
    const std::size_t end = (sample != nullptr) ? std::min(first + 1, timings.size()) : timings.size();
    for (std::size_t index = first; index < end; ++index) {
      const auto& timing = (sample != nullptr) ? sample->value : timings.at(index);
      if ((sample == nullptr) && start(timing) != view->m_frame) {
        continue;
      }

      // MV stores a timing once, even if it carries neither a sound nor a
      // flash. An empty stock SE name is a placeholder.
      if (!hasSound(timing)) {
        const auto scope = flashScope(field(timing, "flashScope"));
        const bool namedSlot = view->m_writer && field(field(timing, "se"), "name").is_string();
        if (!cells || scope < FlashScope::Target || scope > FlashScope::Hide_Target || namedSlot) {
          auto& rows = group(cells ? Kind::Timing : Kind::Sound, index, cells ? trFormat("Timing {}", index + 1) : trFormat("Sound {}", index + 1), tr("None"), &timing);
          timingFrame(rows, timing);
          soundName(rows, field(timing, "se"));
          scopeField(rows, timing, FlashScope::None);
        }

        continue;
      }

      const auto& sound = field(timing, "se");
      const auto name = text(sound, "name");
      auto& rows = group(Kind::Sound, index, trFormat("Sound {}", index + 1), name, &timing);
      timingFrame(rows, timing);
      soundName(rows, sound);
      scalar(rows, tr("Volume"), field(sound, "volume"), "%");
      target(field(sound, "volume"), "/se/volume", 0, 100);
      scalar(rows, tr("Pitch"), field(sound, "pitch"), "%");
      target(field(sound, "pitch"), "/se/pitch", 50, 150);
      scalar(rows, tr("Pan"), field(sound, "pan"));
      target(field(sound, "pan"), "/se/pan", -100, 100);
      scopeField(rows, timing, FlashScope::None);
    }
  }

  void flashes(const Json& timings) {
    if (!timings.is_array()) {
      return;
    }

    // A flash supersedes the earlier flash of the same scope. Simultaneous
    // starts are all visible on their first frame, in their original order.
    const auto scopeOf = [&](const Json& timing) {
      return cells ? flashScope(field(timing, "flashScope")) : FlashScope::Target;
    };
    std::array<std::pair<int, std::size_t>, magic_enum::enum_integer(FlashScope::Hide_Target) + 1> latest{};
    for (std::size_t index = 0; (sample == nullptr) && index < timings.size(); ++index) {
      const auto& timing = timings.at(index);
      const int first = start(timing);
      const auto scope = scopeOf(timing);
      if (first >= 0 && first <= view->m_frame && scope >= FlashScope::Target && scope <= FlashScope::Hide_Target) {
        latest.at(static_cast<std::size_t>(scope)) = std::max(latest.at(static_cast<std::size_t>(scope)), std::pair{first, index});
      }
    }

    const std::size_t begin = (sample != nullptr) ? static_cast<std::size_t>(sample->key.index) : 0;
    const std::size_t end = (sample != nullptr) ? std::min(begin + 1, timings.size()) : timings.size();
    for (std::size_t index = begin; index < end; ++index) {
      const auto& timing = (sample != nullptr) ? sample->value : timings.at(index);
      const int first = start(timing);
      const auto& rawDuration = field(timing, cells ? "flashDuration" : "duration");
      const int duration = number(rawDuration);
      const auto scope = scopeOf(timing);
      if (scope < FlashScope::Target || scope > FlashScope::Hide_Target || first < 0 || (sample == nullptr && first > view->m_frame) ||
          ((sample == nullptr) && first != view->m_frame && (latest.at(static_cast<std::size_t>(scope)).second != index || first + duration <= view->m_frame))) {
        continue;
      }

      const auto scopeName = choice(magic_enum::enum_integer(scope), {tr("None"), tr("Target"), tr("Screen"), tr("Hide target")});
      const auto& color = field(timing, cells ? "flashColor" : "color");
      const bool hasColor = scope != FlashScope::Hide_Target && color.is_array() && color.size() >= 4 && std::ranges::all_of(color.begin(), color.begin() + 4, [](const auto& channel) {
                              return channel.is_number();
                            });
      const auto rgba = hasColor ? trFormat("RGBA ({}, {}, {}, {})", number(color.at(0)), number(color.at(1)), number(color.at(2)), number(color.at(3))) : std::string{};
      auto& rows = group(Kind::Flash, index, trFormat("Flash {}", index + 1), hasColor ? rgba : scopeName, &timing);
      timingFrame(rows, timing);
      scopeField(rows, timing, scope);
      // A flash can be the only visible track for a shared MV timing.
      if (cells && !hasSound(timing) && view->m_soundPicker) {
        soundName(rows, field(timing, "se"));
      }

      if (rawDuration.is_number()) {
        item(rows, tr("Duration"), frameCount(duration));
        target(rawDuration, cells ? "/flashDuration" : "/duration", 1, cells ? 200 : 999);
        item(rows, tr("Remaining"), frameCount(std::max(0, first + duration - std::max(first, view->m_frame))));
      }

      if (hasColor) {
        item(rows, tr("Color"), rgba);
        if ((sample != nullptr) && view->m_writer) {
          const auto& source = field(timings.at(index), cells ? "flashColor" : "color");
          if (rpgm::readFlashColor(source)) {
            item(rows, tr("Initial color"), trFormat("RGBA ({}, {}, {}, {})", number(source.at(0)), number(source.at(1)), number(source.at(2)), number(source.at(3))));
            target(source, cells ? "/flashColor" : "/color", 0, 255, Mode::Color);
          }
        } else if (sample == nullptr) {
          target(color, cells ? "/flashColor" : "/color", 0, 255, Mode::Color);
        }
      }
    }
  }

  void cellAsset(const AnimationActions::Row& trackRow) {
    const int slot = trackRow.slot;
    const auto* const sheet = trackRow.firstSheet == 1 ? "animation2Name" : "animation1Name";
    const auto name = trackRow.firstSheet < 0 ? tr("None") : text(*record, sheet);
    auto& rows = group(Kind::Cell, static_cast<std::size_t>(slot), trFormat("Cell {}", slot + 1), name);
    item(rows, tr("Sheet"), name);
  }

  void frameCells() {
    const auto& frames = field(*record, "frames");
    const auto& parts = part(frames, static_cast<std::size_t>(view->m_frame));
    const std::size_t begin = (sample != nullptr) ? static_cast<std::size_t>(sample->key.slot) : 0;
    const std::size_t end = (sample != nullptr) ? begin + 1 : std::min<std::size_t>(16, parts.size());
    for (std::size_t index = begin; index < end; ++index) {
      const auto& cell = (sample != nullptr) ? sample->value : part(parts, index);
      const int pattern = number(part(cell, 0), -1);
      if (pattern < 0) {
        continue;
      }

      const int sheetIndex = pattern / 100;
      const auto* const sheet = sheetIndex == 1 ? "animation2Name" : "animation1Name";
      auto name = text(*record, sheet);
      if (sample != nullptr && !sample->keyed && sample->frame != view->m_frame && field(*record, sheet).is_string() && field(*record, sheet).get_ref<const std::string&>().empty()) {
        const auto* const other = sheetIndex == 1 ? "animation1Name" : "animation2Name";
        name = text(*record, other);
      }

      auto& rows = group(Kind::Cell, index, trFormat("Cell {}", index + 1), trFormat("{}   ·   Pattern {}", name, pattern + 1));
      if (view->m_inline || (field(*record, sheet).is_string() && !field(*record, sheet).get_ref<const std::string&>().empty())) {
        item(rows, tr("Sheet"), name);
      }

      item(rows, tr("Pattern"), std::to_string(pattern + 1));
      target(part(cell, 0), "/0", 0, 199, Mode::Integer, 1);
      scalar(rows, tr("X"), part(cell, 1));
      target(part(cell, 1), "/1", -408, 408);
      scalar(rows, tr("Y"), part(cell, 2));
      target(part(cell, 2), "/2", -312, 312);
      scalar(rows, tr("Scale"), part(cell, 3), "%");
      target(part(cell, 3), "/3", 20, 800);
      scalar(rows, tr("Rotation"), part(cell, 4), "°");
      target(part(cell, 4), "/4", 0, 360);
      const auto& mirror = part(cell, 5);
      if (mirror.is_number() || mirror.is_boolean()) {
        item(rows, tr("Mirror"), mirror == true || number(mirror) != 0 ? tr("Yes") : tr("No"));
        target(mirror, "/5", magic_enum::enum_integer(Mirror::No), magic_enum::enum_integer(Mirror::Yes), Mode::Toggle);
      } else if (sample != nullptr) {
        item(rows, tr("Mirror"), "—");
      }

      scalar(rows, tr("Opacity"), part(cell, 6));
      target(part(cell, 6), "/6", 0, 255);
      if (part(cell, 7).is_number()) {
        item(rows, tr("Blend"), choice(number(cell.at(7)), {tr("Normal"), tr("Additive"), tr("Multiply"), tr("Screen")}));
        target(cell.at(7), "/7", magic_enum::enum_integer(Blend::Normal), magic_enum::enum_integer(Blend::Screen), Mode::Choice);
      } else if (sample != nullptr) {
        item(rows, tr("Blend"), "—");
      }
    }

    if (sample == nullptr) {
      animation();
    }
  }

  void animation() {
    const auto& frames = field(*record, "frames");
    if (!frames.is_array()) {
      return;
    }

    auto& rows = group(Kind::Animation, 0, tr("Animation"), trFormat("{}   ·   15 fps", frameCount(static_cast<int>(frames.size()))));
    item(rows, tr("Frames"), std::to_string(frames.size()));
    if (field(*record, "position").is_number()) {
      item(rows, tr("Position"), choice(number(field(*record, "position")), {tr("Head"), tr("Center"), tr("Feet"), tr("Screen")}));
      target(field(*record, "position"), "/position", magic_enum::enum_integer(Position::Head), magic_enum::enum_integer(Position::Screen), Mode::Choice);
    }

    for (int index = 1; index <= 2; ++index) {
      const auto* const name = index == 1 ? "animation1Name" : "animation2Name";
      if (field(*record, name).is_string() && !field(*record, name).get_ref<const std::string&>().empty()) {
        item(rows, trFormat("Sheet {}", index), text(*record, name));
      }

      const auto* const hue = index == 1 ? "animation1Hue" : "animation2Hue";
      scalar(rows, trFormat("Hue {}", index), field(*record, hue), "°");
      target(field(*record, hue), std::format("/{}", hue), 0, 360);
    }
  }

  void effect() {
    constexpr std::array axes{std::pair{"x", "X"}, std::pair{"y", "Y"}, std::pair{"z", "Z"}};
    const auto& rotation = field(*record, "rotation");
    std::string angles;
    for (const auto& [axis, label] : axes) {
      const auto& value = field(rotation, axis);
      if (value.is_number()) {
        if (!angles.empty()) {
          angles += "   ";
        }

        angles += trFormat("{} {}°", label, value.dump());
      }
    }

    if (!field(*record, "effectName").is_string() && angles.empty() && !field(*record, "alignBottom").is_boolean() &&
        std::ranges::none_of(std::array{"displayType", "scale", "speed", "offsetX", "offsetY"}, [&](const char* key) {
          return field(*record, key).is_number();
        })) {
      return;
    }

    const auto name = text(*record, "effectName");
    auto& rows = group(Kind::Effect, 0, tr("Particle effect"), name);
    if (field(*record, "effectName").is_string()) {
      item(rows, tr("Filename"), name);
    }

    if (field(*record, "displayType").is_number()) {
      item(rows, tr("Display type"), choice(number(field(*record, "displayType")), {tr("For each target"), tr("Center of targets"), tr("Center of screen")}));
      target(field(*record, "displayType"), "/displayType", 0, 2, Mode::Choice);
    }

    if (field(*record, "alignBottom").is_boolean()) {
      item(rows, tr("Align bottom"), field(*record, "alignBottom") == true ? tr("Yes") : tr("No"));
      target(field(*record, "alignBottom"), "/alignBottom", 0, 1, Mode::Toggle);
    }

    scalar(rows, tr("Scale"), field(*record, "scale"), "%");
    target(field(*record, "scale"), "/scale", 1, 10000);
    scalar(rows, tr("Speed"), field(*record, "speed"), "%");
    target(field(*record, "speed"), "/speed", 1, 10000);
    if (!angles.empty()) {
      if (!view->m_inline || !view->m_writer) {
        item(rows, tr("Rotation"), angles);
      }

      if (view->m_writer) {
        for (const auto& [axis, label] : axes) {
          const auto& angle = field(rotation, axis);
          scalar(rows, trFormat("Rotation {}", label), angle, "°");
          target(angle, std::format("/rotation/{}", axis), -360, 360, Mode::Decimal);
        }
      }
    }

    scalar(rows, tr("Offset X"), field(*record, "offsetX"));
    target(field(*record, "offsetX"), "/offsetX", -10000, 10000);
    scalar(rows, tr("Offset Y"), field(*record, "offsetY"));
    target(field(*record, "offsetY"), "/offsetY", -10000, 10000);
  }
};

AnimationDetails::AnimationDetails()
: m_input(emplaceChild<glacier::LineEdit>()) {
  setHeaders({tr("Property"), tr("Value")});
  setColumnsResizable(false);
  m_input->setObjectName("framePropertyValue");
  m_input->setTabStop(false);
  m_input->setVisible(false);
  m_input->textChanged.connect([this](std::string_view) {
    m_error.clear();
  });
  expansionChanged.connect([this](int row, bool expanded) {
    const int group = sectionAt(row);
    if (group >= 0) {
      const auto& source = m_sections.at(group).source;
      m_expanded[source] = expanded;
      m_defaults[source.kind] = expanded;
      indexRows();
      clearHover();
    }
  });
}

void AnimationDetails::setWriter(Writer write) {
  cancelEdit();
  m_writer = std::move(write);
}

void AnimationDetails::setFlashPicker(FlashPicker picker) {
  m_flashPicker = std::move(picker);
}

void AnimationDetails::setSoundPicker(SoundPicker picker) {
  m_soundPicker = std::move(picker);
}

bool AnimationDetails::editing() const {
  return m_edit.has_value();
}

void AnimationDetails::cancelEdit() {
  m_edit.reset();
  m_pressedField = -1;
  m_error.clear();
  if (m_input->isVisible()) {
    m_input->handleEvent({.type = render::InputEventType::FocusLost});
    m_input->setVisible(false);
  }
}

void AnimationDetails::setGeometry(const Rect& bounds) {
  TreeView::setGeometry(bounds);
  positionInput();
}

Rect AnimationDetails::valueRect(int row) const {
  if (m_inline) {
    const auto field = std::ranges::find(m_fields, row, &Field::row);
    return field != m_fields.end() ? field->value : Rect{};
  }

  const auto width = util::max(0.F, geometry().width - 10 - scrollTrack().bounds.width);
  const auto split = util::min(width * .4F, 126.F);
  return visualRect({.x = geometry().x + 5 + split, .y = rowRect(row).y, .width = util::max(0.F, width - split - 5), .height = ROW_HEIGHT - 2});
}

void AnimationDetails::positionInput() {
  if (editing()) {
    if (!m_inline) {
      scrollToRow(selectedRow());
    }

    m_input->setGeometry(valueRect(selectedRow()));
  }
}

// Rebuild once per frame or expansion change. Painting and hit testing
// resolve the same visible row without scanning earlier sections.
void AnimationDetails::indexRows() {
  m_rowsBySection.clear();
  int section = 0;
  for (const auto& group : roots()) {
    m_rowsBySection.push_back({.section = section, .child = -1});
    if (group.expanded) {
      for (int child = 0; child < std::ssize(group.children); ++child) {
        m_rowsBySection.push_back({.section = section, .child = child});
      }
    }

    ++section;
  }
}

const AnimationDetails::Target* AnimationDetails::fieldAt(int row) const {
  if (!m_writer || row < 0 || row >= std::ssize(m_rowsBySection)) {
    return nullptr;
  }

  const auto& entry = m_rowsBySection.at(static_cast<std::size_t>(row));
  const auto& fields = m_sections.at(static_cast<std::size_t>(entry.section)).fields;
  const auto found = fields.find(entry.child);
  return found == fields.end() ? nullptr : &found->second;
}

bool AnimationDetails::activate(int row, int direction) {
  const auto* field = fieldAt(row);
  if (field == nullptr) {
    return false;
  }

  if (field->mode == Mode::Toggle) {
    const bool checked = field->original == true || number(field->original) != 0;
    return apply(*field, field->original.is_boolean() ? Json(!checked) : Json(checked ? 0 : 1));
  }

  if (field->mode == Mode::Choice) {
    const int next = number(field->original) + direction;
    if (next < field->low) {
      return apply(*field, field->high);
    }

    return apply(*field, next > field->high ? field->low : next);
  }

  if (field->mode == Mode::Sound) {
    if (!m_soundPicker) {
      return false;
    }

    setSelectedRow(row);
    m_soundPicker(field->key, field->original);
    return true;
  }

  if (field->mode == Mode::Color && m_flashPicker) {
    setSelectedRow(row);
    m_flashPicker(field->path, field->original);
    return true;
  }

  m_edit = *field;
  setSelectedRow(row);
  std::string value;
  if (field->mode == Mode::Color) {
    const auto& channels = field->original;
    value = std::format("{}, {}, {}, {}", number(channels.at(0)), number(channels.at(1)), number(channels.at(2)), number(channels.at(3)));
  } else if (field->mode == Mode::Filename) {
    value = field->original.get<std::string>();
  } else {
    value = (field->offset != 0) ? std::to_string(number(field->original) + field->offset) : field->original.dump();
  }

  m_initialText = std::move(value);
  // Two different properties can have the same displayed value.
  m_input->clearHistory();
  m_input->setText(m_initialText);
  m_input->selectAll();
  m_input->setVisible(true);
  m_input->setFocused(true);
  positionInput();
  return true;
}

bool AnimationDetails::apply(const Target& target, Json value) {
  // A successful write can synchronously rebuild all sections and their
  // editors. Keep only copies until the host returns.
  if (value == target.original) {
    cancelEdit();
    return true;
  }

  const auto path = target.path;
  const int lane = target.lane;
  const int key = target.key;
  const auto write = m_writer;
  cancelEdit();
  if (!write || !write(path, std::move(value), lane, key)) {
    m_error = tr("Unable to apply this value.");
    return false;
  }

  for (int row = 0; row < rowCount(); ++row) {
    if (const auto* field = fieldAt(row); (field != nullptr) && field->path == path) {
      setSelectedRow(row);
      break;
    }
  }

  return true;
}

bool AnimationDetails::commitEdit() {
  if (!m_edit) {
    return true;
  }

  const auto input = m_input->text();
  const auto& target = *m_edit;
  if (target.mode == Mode::Filename) {
    return apply(target, std::string(input));
  }

  if (target.mode == Mode::Color) {
    const auto fields = Json::parse(std::format("[{}]", input), nullptr, false);
    auto color = target.original;
    if (rpgm::setFlashColor(color, fields)) {
      return apply(target, std::move(color));
    }

    m_error = tr("Enter R, G, B, A from 0 to 255.");
    return false;
  }

  const auto parse = [&]<typename Number> {
    Number value{};
    const auto* begin = input.data();
    const auto* end = begin + input.size();
    const auto result = std::from_chars(begin, end, value);
    if (result.ec == std::errc{} && result.ptr == end && value >= target.low + target.offset && value <= target.high + target.offset) {
      return apply(target, value - target.offset);
    }

    m_error = trFormat("Enter {} to {}.", target.low + target.offset, target.high + target.offset);
    return false;
  };

  return target.mode == Mode::Decimal ? parse.operator()<double>() : parse.operator()<int>();
}

bool AnimationDetails::editInput(const render::InputEvent& event, Vec2 cursor) {
  using enum render::InputEventType;
  if (!editing()) {
    return false;
  }

  if (event.type == KeyEscape) {
    cancelEdit();
    return true;
  }

  if (event.type == FocusLost) {
    m_input->handleEvent(event);
    return false;
  }

  if (event.type == KeyEnter || event.type == KeyTab) {
    commitEdit();
    return true;
  }

  if ((event.type == MouseDown && !m_input->geometry().contains(cursor)) || event.type == MouseWheel) {
    return !commitEdit();
  }

  // Window focus changes must leave the draft intact. Restore keyboard
  // input when the next user action arrives after a native interruption.
  if (!m_input->isFocused() && event.type != MouseMove && event.type != MouseLeave && event.type != MouseUp) {
    m_input->setFocused(true);
  }

  return m_input->handleEvent(event) || event.type == KeySpace || event.type == KeyUp || event.type == KeyDown || event.type == KeyCharacter;
}

void AnimationDetails::clearPointer() {
  m_pointed = -1;
  m_pressedField = -1;
  m_pressed.reset();
  m_scroll = {};
  clearHover();
  setToolTip({});
}

void AnimationDetails::resetRecord() {
  clearPointer();
  clear();
  m_sections.clear();
  m_rowsBySection.clear();
  m_expanded.clear();
  m_active.reset();
  m_frame = -1;
}

void AnimationDetails::showTracks(const Json& record, int frame, const AnimationActions& actions, std::span<const int> expanded) {
  cancelEdit();
  m_inline = true;
  m_frame = frame;
  m_pressedField = -1;
  m_pointed = -1;
  m_sections.clear();
  m_rowsBySection.clear();
  m_fields.clear();
  m_counts.assign(actions.rows().size(), 0);
  m_emptyTracks.clear();
  roots().clear();
  setSelectedRow(-1);
  const bool legacy = animationType(record) == AnimationType::Cells;
  const auto& sounds = field(record, legacy ? "timings" : "soundTimings");
  const auto& flashes = field(record, legacy ? "timings" : "flashTimings");
  for (const int track : expanded) {
    if (track < 0 || track >= std::ssize(actions.rows())) {
      continue;
    }

    const auto& row = actions.rows().at(static_cast<std::size_t>(track));
    const auto sample = inspectFrame(record, actions, track, frame);
    Builder builder{.view = this, .record = &record, .moving = nullptr, .selected = nullptr, .cells = legacy, .sample = sample ? &*sample : nullptr, .track = track};
    if (row.kind == AnimationActions::Kind::Timing && row.slot < 1) {
      builder.sample = nullptr;
      builder.animation();
      builder.sample = sample ? &*sample : nullptr;
    }

    if (!sample && row.kind != AnimationActions::Kind::Effect) {
      if (row.kind == AnimationActions::Kind::Cell) {
        builder.cellAsset(row);
      }

      continue;
    }

    switch (row.kind) {
    case AnimationActions::Kind::Timing:
    case AnimationActions::Kind::Sound:
      builder.sounds(sounds);
      break;
    case AnimationActions::Kind::Flash:
      builder.flashes(flashes);
      break;
    case AnimationActions::Kind::Cell:
      builder.frameCells();
      break;
    case AnimationActions::Kind::Effect:
      builder.effect();
      break;
    }
  }

  indexRows();
  int item = 0;
  int animationFields = 0;
  for (std::size_t group = 0; group < roots().size(); ++group) {
    const auto& section = m_sections.at(group);
    if (section.source.kind == Kind::Animation) {
      animationFields = static_cast<int>(roots().at(group).children.size());
    }

    auto& count = m_counts.at(static_cast<std::size_t>(section.track));
    ++item;
    for (std::size_t child = 0; child < roots().at(group).children.size(); ++child) {
      m_fields.push_back({.row = item++, .track = section.track, .column = count++, .sampled = section.sampled, .bounds = {}, .value = {}});
    }
  }

  // Keep subsequent tracks fixed when optional components are missing.
  for (const int track : expanded) {
    if (track < 0 || track >= std::ssize(actions.rows())) {
      continue;
    }

    const auto index = static_cast<std::size_t>(track);
    const auto& row = actions.rows().at(index);
    auto& count = m_counts.at(index);
    if (count == 0) {
      m_emptyTracks.push_back(track);
    }

    if (row.actions.empty()) {
      continue;
    }

    switch (row.kind) {
    case AnimationActions::Kind::Cell:
      // Sheet and the eight entries in an MV cell.
      count = util::max(count, 9);
      break;
    case AnimationActions::Kind::Sound:
      count = util::max(count, (legacy ? 6 : 5) + (m_soundPicker ? 1 : 0));
      break;
    case AnimationActions::Kind::Flash:
      count = util::max(count, legacy && m_soundPicker ? 8 : 6);
      break;
    case AnimationActions::Kind::Timing:
      // The first timing row also owns the animation settings.
      count = util::max(count, 3 + animationFields + (m_soundPicker ? 1 : 0));
      break;
    case AnimationActions::Kind::Effect:
      break;
    }
  }
}

void AnimationDetails::showFrame(const Json& record, int frame, const Json& sounds, const Json& flashes, const Json* moving, const Json* selected) {
  m_inline = false;
  cancelEdit();
  if (m_frame != frame) {
    m_pressed.reset();
    clearHover();
  }

  m_frame = frame;
  m_sections.clear();
  m_rowsBySection.clear();
  roots().clear();
  Builder builder{.view = this, .record = &record, .moving = moving, .selected = selected, .cells = animationType(record) == AnimationType::Cells};
  builder.sounds(sounds);
  builder.flashes(flashes);
  if (builder.cells) {
    builder.frameCells();
  } else {
    builder.effect();
  }

  indexRows();
  setSelectedRow(-1);
  int row = 0;
  std::optional<Source> active;
  for (std::size_t index = 0; index < m_sections.size(); ++index) {
    const auto& section = m_sections.at(index);
    if (section.active) {
      active = section.source;
      if (m_active != active) {
        scrollToRow(row);
      }

      break;
    }

    const auto& node = roots().at(index);
    row += 1 + (node.expanded ? static_cast<int>(node.children.size()) : 0);
  }

  m_active = active;
}

int AnimationDetails::sectionAt(int row) const {
  if (row < 0 || row >= std::ssize(m_rowsBySection)) {
    return -1;
  }

  const auto& entry = m_rowsBySection.at(static_cast<std::size_t>(row));
  return entry.child < 0 ? entry.section : -1;
}

bool AnimationDetails::activeGroup(int row) const {
  const int group = sectionAt(row);
  return group >= 0 && m_sections.at(group).active;
}

glacier::detail::ViewScrollBar::Track AnimationDetails::scrollTrack() const {
  const float header = rowRect(firstVisibleRow()).y - geometry().y;
  return glacier::detail::ViewScrollBar::track(geometry(), header, rowCount(), visibleRowCount(), isRightToLeft());
}

bool AnimationDetails::handle(const render::InputEvent& event, Vec2 cursor) {
  using enum render::InputEventType;
  if (!isVisible() || !isEnabled()) {
    clearPointer();
    return false;
  }

  if (event.type == FocusLost || event.type == KeyEscape) {
    const bool captured = m_pressed || m_pressedField >= 0 || m_scroll.dragging();
    clearPointer();
    setFocused(false);
    return captured;
  }

  if (m_inline) {
    return handleInline(event, cursor);
  }

  if (event.type == MouseLeave || (event.type == MouseMove && event.leftButtonHeld == false)) {
    m_pressedField = -1;
    m_pressed.reset();
    clearHover();
    setToolTip({});
  }

  const int old = firstVisibleRow();
  int first = old;
  if (m_scroll.handle(scrollTrack(), event, first)) {
    if (first != old) {
      scrollToRow(first > old ? first + visibleRowCount() - 1 : first);
    }

    clearHover();
    return true;
  }

  if (event.type == MouseWheel) {
    m_pressedField = -1;
    m_pressed.reset();
    return handleWheel(event.y, cursor);
  }

  if (event.type == MouseMove) {
    const bool hover = handleMouseMove(cursor);
    const auto* field = fieldAt(hoveredRow());
    if ((field != nullptr) && valueRect(hoveredRow()).contains(cursor)) {
      if (field->mode == Mode::Choice) {
        setToolTip(tr("Click to cycle, or use the arrow keys."));
      } else if (field->mode == Mode::Toggle) {
        setToolTip(tr("Click to toggle."));
      } else {
        setToolTip(tr("Click to edit. Enter applies the change. Escape cancels."));
      }
    } else {
      setToolTip(hover ? std::string(cellText(hoveredRow(), 1)) : std::string{});
    }

    return hover || m_pressed || m_pressedField >= 0;
  }

  if (event.type == MouseDown && event.button == 1) {
    m_pressedField = -1;
    m_pressed.reset();
    const int row = rowAt(cursor);
    if (row < 0) {
      return false;
    }

    setFocused(true);
    setSelectedRow(row);
    handleMouseMove(cursor);
    const int group = sectionAt(row);
    if (group >= 0) {
      m_pressed = m_sections.at(group).source;
    } else if ((fieldAt(row) != nullptr) && valueRect(row).contains(cursor)) {
      m_pressedField = row;
    }

    return true;
  }

  if (event.type == MouseUp && event.button == 1 && m_pressedField >= 0) {
    const int row = std::exchange(m_pressedField, -1);
    if (row == rowAt(cursor) && valueRect(row).contains(cursor)) {
      activate(row);
    }

    return true;
  }

  if (event.type == MouseUp && event.button == 1 && m_pressed) {
    const int row = rowAt(cursor);
    const int group = sectionAt(row);
    const auto pressed = std::exchange(m_pressed, std::nullopt);
    if (group >= 0 && pressed == m_sections.at(group).source) {
      setExpanded(row, !roots().at(group).expanded);
    }

    return true;
  }

  if (isFocused()) {
    const auto* field = fieldAt(selectedRow());
    if ((field != nullptr) && (event.type == KeyEnter || event.type == KeySpace)) {
      return activate(selectedRow());
    }

    if ((field != nullptr) && (field->mode == Mode::Toggle || field->mode == Mode::Choice) && (event.type == KeyLeft || event.type == KeyRight)) {
      return activate(selectedRow(), (event.type == KeyLeft) != isRightToLeft() ? -1 : 1);
    }
  }

  return TreeView::handleEvent(event);
}

void AnimationDetails::paint(render::Renderer& renderer, const glacier::Theme& theme) {
  if (m_inline) {
    paintInline(renderer, theme);
    return;
  }

  const auto area = geometry();
  if (area.width <= 0 || area.height <= 0) {
    return;
  }

  const auto& palette = theme.palette;
  const auto style = styled(theme, "TreeView",
                            {
                                .foreground = palette.viewText.value_or(palette.textPrimary),
                                .background = palette.base,
                                .border = palette.border,
                                .borderWidth = theme.metrics.borderWidth,
                                .radius = theme.metrics.cornerRadius,
                            });
  const auto sectionStyle = styled(theme, DESIGNER_TYPE.name, {.foreground = style.foreground, .background = palette.surface, .border = style.border, .borderWidth = style.borderWidth, .radius = 3.F});
  renderer.pushClipRect(area);
  renderer.drawRect(area, style.background, style.border, style.radius, style.borderWidth);
  const bool rtl = isRightToLeft();
  const auto text = [&](Rect logical, std::string_view value, glacier::Color ink, bool trailing = false) {
    if (logical.width <= 0 || value.empty()) {
      return;
    }

    const auto box = visualRect(logical);
    const auto size = renderer.measureText(value);
    const float left = rtl != trailing ? box.right() - size.width : box.x;
    renderer.pushClipRect(box);
    renderer.drawText({.x = left, .y = util::centerTextInRect(box, size).y}, value, ink);
    renderer.popClipRect();
  };

  const int first = firstVisibleRow();
  const auto scroll = scrollTrack();
  const auto top = rowRect(first).y;
  const auto heading = trFormat("Frame {}", std::max(0, m_frame) + 1);
  text({.x = area.x + 8, .y = area.y, .width = area.width - 16, .height = top - area.y}, m_error.empty() ? heading : m_error, m_error.empty() ? style.foreground : palette.danger);
  renderer.pushClipRect({.x = area.x, .y = top, .width = area.width, .height = util::max(0.F, area.bottom() - top)});
  const float width = util::max(0.F, area.width - 10 - scroll.bounds.width);
  if (roots().empty()) {
    text({.x = area.x + 8, .y = top, .width = width, .height = ROW_HEIGHT}, tr("No frame properties"), palette.textSecondary);
  }

  const int last = first + visibleRowCount();
  int row = 0;
  for (std::size_t index = 0; index < roots().size() && row <= last; ++index) {
    const auto& head = roots().at(index);
    const int end = row + 1 + (head.expanded ? static_cast<int>(head.children.size()) : 0);
    if (end <= first) {
      row = end;
      continue;
    }

    const float rowTop = top + (static_cast<float>(row - first) * ROW_HEIGHT);
    const Rect card{.x = area.x + 5, .y = rowTop + 1, .width = width, .height = (static_cast<float>(end - row) * ROW_HEIGHT) - 2};
    const bool active = index < m_sections.size() && m_sections.at(index).active;
    const bool hovered = row == hoveredRow();
    const bool pressed = hovered && index < m_sections.size() && m_pressed == m_sections.at(index).source;
    const bool focused = isFocused() && selectedRow() == row;
    const auto idleEdge = hovered ? palette.hoverBorder.value_or(palette.textSecondary) : sectionStyle.border;
    const auto edge = active || focused ? palette.accent : idleEdge;
    renderer.drawRect(visualRect(card), sectionStyle.background, edge, sectionStyle.radius, active || focused ? 1.5F : sectionStyle.borderWidth);
    const Rect bar{.x = card.x + 2, .y = rowTop + 1, .width = card.width - 4, .height = ROW_HEIGHT - 2};
    if (hovered) {
      renderer.drawRectFilled(visualRect(bar), pressed ? palette.surfaceActive : palette.surfaceHover, sectionStyle.radius);
    }

    const auto ink = pressed || active ? palette.accent : sectionStyle.foreground;
    const float cx = bar.x + 10;
    const float cy = bar.y + (bar.height * .5F);
    const auto arrow = [&](float delta, float offset) {
      return visualPoint({.x = cx + delta, .y = cy + offset});
    };
    if (head.expanded) {
      renderer.drawLine(arrow(-4, -2), arrow(0, 2), ink, 1.75F);
      renderer.drawLine(arrow(0, 2), arrow(4, -2), ink, 1.75F);
    } else {
      renderer.drawLine(arrow(-2, -4), arrow(2, 0), ink, 1.75F);
      renderer.drawLine(arrow(2, 0), arrow(-2, 4), ink, 1.75F);
    }

    const auto title = renderer.measureText(head.label).width;
    const float span = util::min(bar.width - 24.F, title);
    text({.x = bar.x + 20, .y = bar.y, .width = span, .height = bar.height}, head.label, sectionStyle.foreground);
    if (!head.columns.empty()) {
      text({.x = bar.x + 28 + span, .y = bar.y, .width = bar.width - span - 33, .height = bar.height}, head.columns.front(), palette.textSecondary, true);
    }

    const float split = util::clamp(width * .4F, 0.F, 126.F);
    for (int child = util::max(row + 1, first); child < end && child <= last; ++child) {
      const auto& field = head.children.at(static_cast<std::size_t>(child - row - 1));
      const float pos = top + (static_cast<float>(child - first) * ROW_HEIGHT);
      const Rect value{.x = card.x + split, .y = pos, .width = width - split - 5, .height = ROW_HEIGHT - 2};
      const bool selected = isFocused() && selectedRow() == child;
      const bool writable = fieldAt(child) != nullptr;
      const bool over = writable && hoveredRow() == child;
      const auto idleBackground = over ? palette.surfaceHover : style.background;
      const auto background = selected || (over && m_pressedField == child) ? palette.surfaceActive : idleBackground;
      renderer.drawRectFilled(visualRect(value), background, 2);
      if (writable) {
        renderer.drawRectBorder(visualRect(value), over || selected ? palette.accent : style.border, 1, 2);
      }

      text({.x = card.x + 7, .y = value.y, .width = split - 12, .height = value.height}, field.label, sectionStyle.foreground, true);
      if (!field.columns.empty()) {
        text(value.inset({.left = 5, .top = 0, .right = 5, .bottom = 0}), field.columns.front(), style.foreground);
      }
    }

    row = end;
  }

  renderer.popClipRect();
  m_scroll.paint(renderer, theme, scroll, first);
  renderer.popClipRect();
}
} // namespace editor
