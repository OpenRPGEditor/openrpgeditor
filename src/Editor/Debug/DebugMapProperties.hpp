#ifndef ORE_DEBUG_MAP_PROPERTIES_HPP
#define ORE_DEBUG_MAP_PROPERTIES_HPP

#include <algorithm>
#include <cstddef>
#include <format>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <utility>
#include <vector>

namespace editor::debug {
class DebugMapProperties {
public:
  struct Property {
    std::string path;
    std::string label;
    nlohmann::json value;
  };

  struct Selection {
    int row = -1;
    bool sameType = false;
  };

  void clear() {
    m_rows.clear();
  }

  [[nodiscard]] const std::vector<Property>& rows() const {
    return m_rows;
  }

  [[nodiscard]] const Property* at(int row) const {
    if (row < 0 || static_cast<std::size_t>(row) >= m_rows.size()) {
      return nullptr;
    }

    return &m_rows.at(static_cast<std::size_t>(row));
  }

  [[nodiscard]] Selection refresh(int eventId, const nlohmann::json& details, int row) {
    const auto* current = at(row);
    const auto path = current != nullptr ? current->path : std::string{};
    const auto type = current != nullptr ? current->value.type() : nlohmann::json::value_t::null;
    clear();
    flatten(details, std::format("$gameMap._events[{}]", eventId));
    const auto next = std::ranges::find(m_rows, path, &Property::path);
    if (next == m_rows.end()) {
      return {};
    }

    return {.row = static_cast<int>(next - m_rows.begin()), .sameType = next->value.type() == type};
  }

private:
  static constexpr std::size_t MAX_DEPTH = 12;
  static constexpr std::size_t MAX_PROPERTIES = 4096;

  struct Branch {
    const nlohmann::json* object;
    std::string path;
    std::string label;
    nlohmann::json::const_iterator next;
    std::size_t index{};
  };

  static bool leaf(const nlohmann::json& value) {
    return !value.is_structured() || value.contains("__type") || value.contains("__ref");
  }

  void flatten(const nlohmann::json& details, std::string root) {
    if (leaf(details)) {
      m_rows.push_back({.path = std::move(root), .label = "", .value = details});
      return;
    }

    // Keep one iterator per ancestor even when a game exposes a very wide array.
    std::vector<Branch> stack;
    stack.reserve(MAX_DEPTH);
    stack.push_back({.object = &details, .path = std::move(root), .label = "", .next = details.begin()});
    while (!stack.empty() && m_rows.size() < MAX_PROPERTIES) {
      auto& parent = stack.back();
      if (parent.next == parent.object->end()) {
        stack.pop_back();
        continue;
      }

      const auto child = parent.next++;
      std::string path = parent.path;
      std::string label = parent.label;
      if (parent.object->is_array()) {
        const auto suffix = std::format("[{}]", parent.index++);
        path += suffix;
        label += suffix;
      } else {
        const auto& key = child.key();
        if (key == "__class" || key == "__proto__" || key == "constructor" || key == "prototype") {
          continue;
        }

        path += std::format("[{}]", nlohmann::json(key).dump());
        if (!label.empty()) {
          label += '.';
        }

        label += key;
      }

      if (leaf(*child)) {
        m_rows.push_back({.path = std::move(path), .label = std::move(label), .value = *child});
      } else if (stack.size() < MAX_DEPTH) {
        stack.push_back({.object = &*child, .path = std::move(path), .label = std::move(label), .next = child->begin()});
      }
    }
  }

  std::vector<Property> m_rows;
};
} // namespace editor::debug

#endif
