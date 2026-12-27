#ifndef ORE_ANIMATION_TIMELINE_CONTROLLER_HPP
#define ORE_ANIMATION_TIMELINE_CONTROLLER_HPP

#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>

namespace editor {
class AnimationTimelineController {
  using Json = DatabasePages::Json;
  using Path = Json::json_pointer;

public:
  static constexpr int CATEGORY = 9;

  enum class Result : std::uint8_t {
    Applied,
    Stale,
    Invalid,
    Failed,
  };

  AnimationTimelineController(DatabasePages& pages, Path slot)
  : m_pages(&pages)
  , m_file(pages.file())
  , m_slot(std::move(slot)) {}

  [[nodiscard]] bool active(const Path& slot) const {
    return slot == m_slot && m_pages->category() == CATEGORY && m_pages->file() == m_file && m_pages->document().contains(slot);
  }

  [[nodiscard]] Result replace(const Json& snapshot, Json value) const {
    // Frame insertion can shift several timings. Keep the entire change in one undo step.
    if (!active(m_slot) || m_pages->document().at(m_slot) != snapshot) {
      return Result::Stale;
    }

    return save(m_slot, std::move(value));
  }

  [[nodiscard]] Result edit(const Json& snapshot, const std::string& relative, Json value) const {
    if (!active(m_slot)) {
      return Result::Stale;
    }

    if (!relative.starts_with('/') || relative.size() == 1 || relative.contains('~')) {
      return Result::Invalid;
    }

    const auto& current = m_pages->document().at(m_slot);
    const Path field(relative);
    const auto component = relative.substr(1, relative.find('/', 1) - 1);
    // A name change can coexist with a drag. Reordering timings or changing
    // frame bounds invalidates the row being moved, even if its index still exists.
    if (!sameField(current, snapshot, "id") || !sameField(current, snapshot, component) || !sameBounds(current, snapshot)) {
      return Result::Stale;
    }

    const bool newTrack = (component == "timings" || component == "soundTimings" || component == "flashTimings") && field.parent_pointer().empty() && value.is_array();
    if (!current.contains(field) && !newTrack) {
      return Result::Invalid;
    }

    if (relative.ends_with("/se/name") && (!value.is_string() || (!value.get_ref<const std::string&>().empty() && !ResourceManager::validSoundName(value.get_ref<const std::string&>())))) {
      return Result::Invalid;
    }

    return save(m_slot / field, std::move(value));
  }

private:
  static bool sameField(const Json& current, const Json& snapshot, const std::string& key) {
    const auto before = snapshot.find(key);
    const auto after = current.find(key);
    if (before == snapshot.end()) {
      return after == current.end();
    }

    return after != current.end() && *before == *after;
  }

  static bool sameBounds(const Json& current, const Json& snapshot) {
    const auto before = snapshot.find("frames");
    const auto after = current.find("frames");
    if (before == snapshot.end()) {
      return after == current.end();
    }

    return after != current.end() && after->is_array() && before->size() == after->size();
  }

  [[nodiscard]] Result save(const Path& path, Json value) const {
    return m_pages->set(path.to_string(), std::move(value)) ? Result::Applied : Result::Failed;
  }

  DatabasePages* m_pages;
  std::filesystem::path m_file;
  Path m_slot;
};
} // namespace editor

#endif
