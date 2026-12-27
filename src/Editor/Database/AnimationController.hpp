#ifndef ORE_ANIMATION_CONTROLLER_HPP
#define ORE_ANIMATION_CONTROLLER_HPP

#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include "Editor/Graphics/AnimationType.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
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
    m_id = integer(row(), "id");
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
    const auto& value = row();
    return m_type != AnimationType::Unknown && m_file == m_selected.pages.file() && animationType(value) == m_type && integer(value, "id") == m_id;
  }

  [[nodiscard]] bool begin() {
    m_watch = m_selected.pages.watchRecord(m_selected.path);
    return current();
  }

  void cancel() {
    m_watch = {};
  }

  [[nodiscard]] bool current() const {
    return m_watch.valid() && canEdit();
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
  static constexpr int ANIMATIONS_CATEGORY = 9;

  Selection m_selected;
  DatabasePages::RecordWatch m_watch;
  std::filesystem::path m_file;
  AnimationType m_type{AnimationType::Unknown};
  int m_id{};
};
} // namespace editor::record

#endif
