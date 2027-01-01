#ifndef ORE_ANIMATION_CONTROLLER_HPP
#define ORE_ANIMATION_CONTROLLER_HPP

#include "Database/Audio.hpp"
#include "Editor/Database/DatabaseCategory.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/RecordBindingPriv.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include "Editor/Graphics/AnimationType.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace editor::record {
class AnimationController {
public:
  enum class Resize : std::uint8_t {
    Ready,
    Stale,
    InvalidCount,
    TimingConflict,
  };

  explicit AnimationController(DatabasePages& pages)
  : m_selected{.pages = pages, .category = ANIMATIONS_CATEGORY, .path = {}} {}

  [[nodiscard]] bool select(std::string path) {
    cancel();
    const bool changed = path != m_selected.path || m_file != m_selected.pages.file();
    m_file = m_selected.pages.file();
    m_selected.path = std::move(path);
    m_type = animationType(row());
    m_binding = RecordBinding(m_selected);
    return changed;
  }

  [[nodiscard]] const Json& row() const {
    return m_selected.value();
  }

  [[nodiscard]] std::filesystem::path project() const {
    return m_file.parent_path().parent_path();
  }

  [[nodiscard]] bool cells() const {
    return m_type == AnimationType::Cells;
  }

  [[nodiscard]] bool canEdit() const {
    return m_type != AnimationType::Unknown && m_binding.matches(m_selected) && animationType(row()) == m_type;
  }

  [[nodiscard]] bool rebind() {
    if (m_file != m_selected.pages.file() || !row().is_object()) {
      return false;
    }

    static_cast<void>(select(m_selected.path));
    return true;
  }

  [[nodiscard]] bool begin() {
    m_watch = m_selected.pages.watchRecord(m_selected.path);
    return current();
  }

  void cancel() {
    m_watch = {};
    m_sound.clear();
  }

  [[nodiscard]] bool current() const {
    return m_watch.valid() && canEdit();
  }

  [[nodiscard]] std::optional<Json> beginSound(int index, const Json& cue) {
    const bool empty = cells() && cue.is_null();
    if (index < 0 || (!empty && !field(cue, "name").is_string()) || !begin()) {
      return {};
    }

    m_sound = std::format("{}/{}", cells() ? "timings" : "soundTimings", index);
    const auto& timing = lookup(row(), m_sound);
    if (!timing.is_object() || field(timing, "se") != cue) {
      cancel();
      return {};
    }

    if (empty) {
      return std::make_optional<Json>(Audio{});
    }

    return std::make_optional(cue);
  }

  [[nodiscard]] bool acceptSound(const Json& cue, const Json& initial) {
    const auto path = std::exchange(m_sound, {});
    if (path.empty() || !current()) {
      return false;
    }

    const auto name = text(cue, "name");
    if (!field(cue, "name").is_string() || (!name.empty() && !ResourceManager::validSoundName(name))) {
      return false;
    }

    // Picker defaults are for preview. Preserve sparse and plugin-defined fields.
    const auto& timing = lookup(row(), path);
    const auto& original = field(timing, "se");
    if (original.is_null()) {
      if (!cells() || name.empty()) {
        return false;
      }

      auto updated = timing;
      updated.update(Json{{"se", cue}});
      return m_selected.set(path, std::move(updated));
    }

    auto updated = original;
    for (const auto* key : {"name", "volume", "pitch", "pan"}) {
      if (cue.contains(key) && field(cue, key) != field(initial, key)) {
        updated.update(Json{{key, cue.at(key)}});
      }
    }

    return updated != original && m_selected.set(path + "/se", std::move(updated));
  }

  [[nodiscard]] bool write(std::string_view key, Json value) const {
    return canEdit() && field(row(), key) != value && m_selected.set(key, std::move(value));
  }

  [[nodiscard]] bool rotate(const char* axis, double value) const {
    if (cells() || !canEdit()) {
      return false;
    }

    auto angles = field(row(), "rotation");
    if (row().contains("rotation") && !angles.is_object()) {
      return false;
    }

    angles.update(Json{{axis, value}});
    return write("rotation", std::move(angles));
  }

  [[nodiscard]] Resize checkFrames(int count) const {
    const auto& frames = field(row(), "frames");
    if (!current() || !cells() || !frames.is_array()) {
      return Resize::Stale;
    }

    if (count < 1 || count > MAX_CELL_FRAMES) {
      return Resize::InvalidCount;
    }

    if (std::cmp_less(count, frames.size()) && row().contains("timings")) {
      const auto& keys = row().at("timings");
      if (!keys.is_array() || std::ranges::any_of(keys, [count](const auto& key) {
            const int frame = integer(key, "frame", -1);
            return frame < 0 || frame >= count;
          })) {
        return Resize::TimingConflict;
      }
    }

    return Resize::Ready;
  }

  [[nodiscard]] bool resize(int count) const {
    if (checkFrames(count) != Resize::Ready || std::cmp_equal(count, row().at("frames").size())) {
      return false;
    }

    auto frames = row().at("frames");
    frames.get_ref<Json::array_t&>().resize(static_cast<std::size_t>(count), Json::array());
    return write("frames", std::move(frames));
  }

private:
  static constexpr int ANIMATIONS_CATEGORY = categoryId(DatabaseCategory::Animation);

  Selection m_selected;
  DatabasePages::RecordWatch m_watch;
  std::string m_sound;
  std::filesystem::path m_file;
  AnimationType m_type{AnimationType::Unknown};
  RecordBinding m_binding;
};
} // namespace editor::record

#endif
