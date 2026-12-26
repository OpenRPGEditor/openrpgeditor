#ifndef ORE_EDITOR_MAP_PREVIEW_STATE_CONTROLLER_HPP
#define ORE_EDITOR_MAP_PREVIEW_STATE_CONTROLLER_HPP

#include "Editor/Map/EventPreviewPages.hpp"
#include "Editor/Project/Project.hpp"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace editor {
class PreviewStateController final {
public:
  using Kind = EventPreviewPages::Kind;

  explicit PreviewStateController(MapState& map)
  : m_map(&map) {}

  bool sync() {
    const auto next = m_map->previewState();
    if (next == m_state) {
      return false;
    }

    m_state = next;
    m_ids.clear();
    return true;
  }

  [[nodiscard]] static std::optional<std::int64_t> number(std::string_view text) {
    if (text.empty()) {
      return std::nullopt;
    }

    std::int64_t result{};
    const char* begin = &text.front();
    const auto* end = begin + text.size();
    const auto parsed = std::from_chars(begin, end, result);
    if (parsed.ec != std::errc{} || parsed.ptr != end) {
      return std::nullopt;
    }

    return result;
  }

  void filter(Kind kind, std::string_view search) {
    m_kind = kind;
    m_ids.clear();
    if (!m_state) {
      return;
    }

    const auto& entries = m_state->entries(m_kind);
    for (std::size_t id = 1; id < entries.size(); ++id) {
      if (search.empty() || entries.at(id).name.contains(search) || label(id).contains(search)) {
        m_ids.push_back(id);
      }
    }
  }

  [[nodiscard]] static std::string label(std::size_t id) {
    return std::format("{:04}", id);
  }

  [[nodiscard]] const std::vector<std::size_t>& ids() const {
    return m_ids;
  }

  [[nodiscard]] std::size_t idAt(int row) const {
    return row >= 0 && static_cast<std::size_t>(row) < m_ids.size() ? m_ids.at(static_cast<std::size_t>(row)) : 0;
  }

  [[nodiscard]] const EventPreviewPages::Entry& entry(std::size_t id) const {
    return m_state->entries(m_kind).at(id);
  }

  bool apply(int row, std::string_view text) {
    const auto id = idAt(row);
    // A pending edit belongs to the map session that supplied the rows.
    if (id == 0 || m_state != m_map->previewState()) {
      return false;
    }

    if (m_kind == Kind::Switch) {
      return m_map->setPreviewValue(m_kind, id, entry(id).value == 0 ? 1 : 0);
    }

    const auto value = number(text);
    return value && m_map->setPreviewValue(m_kind, id, *value);
  }

private:
  MapState* m_map;
  std::shared_ptr<const EventPreviewPages::State> m_state;
  std::vector<std::size_t> m_ids;
  Kind m_kind{Kind::Switch};
};
} // namespace editor

#endif
