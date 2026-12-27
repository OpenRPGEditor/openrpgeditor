#ifndef ORE_DATABASE_FIELD_TREE_HPP
#define ORE_DATABASE_FIELD_TREE_HPP

#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/DatabaseSections.hpp"
#include <algorithm>
#include <cstddef>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace editor {
class DatabaseFieldTree {
  using Path = DatabasePages::Json::json_pointer;

public:
  // A section caption and a real property with the same name must never alias.
  using Row = std::variant<Path, std::string>;

  void clearRows() {
    m_rows.clear();
  }

  [[nodiscard]] bool addSection(const std::string& title) {
    m_rows.emplace_back(title);
    return !m_collapsed.contains(title);
  }

  void addField(const Path& path) {
    m_rows.emplace_back(path);
  }

  [[nodiscard]] const Path* field(int row) const {
    return valid(row) ? std::get_if<Path>(&m_rows.at(static_cast<std::size_t>(row))) : nullptr;
  }

  [[nodiscard]] int indexOf(const Row& selected) const {
    const auto found = std::ranges::find(m_rows, selected);
    if (found != m_rows.end()) {
      return static_cast<int>(found - m_rows.begin());
    }

    const auto first = std::ranges::find_if(m_rows, [](const Row& row) {
      return std::holds_alternative<Path>(row);
    });
    return first == m_rows.end() ? -1 : static_cast<int>(first - m_rows.begin());
  }

  [[nodiscard]] std::optional<Row> toggle(int row, bool expanded) {
    if (!valid(row)) {
      return std::nullopt;
    }

    const auto& key = m_rows.at(static_cast<std::size_t>(row));
    if (const auto* path = std::get_if<Path>(&key)) {
      if (expanded) {
        m_expanded.insert(*path);
      } else {
        m_expanded.erase(*path);
      }
    } else if (expanded) {
      m_collapsed.erase(std::get<std::string>(key));
    } else {
      m_collapsed.insert(std::get<std::string>(key));
    }

    return key;
  }

  // Only open ancestors inside the current record. The selected row
  // keeps its own expansion state, including when it is a collection.
  void reveal(Path selected, const Path& record, std::span<const DatabaseSection> sections) {
    while (!selected.empty() && selected != record) {
      auto parent = selected.parent_pointer();
      if (parent == record) {
        for (const auto& section : sections) {
          if (std::ranges::contains(section.keys, selected.back())) {
            m_collapsed.erase(section.title);
            return;
          }
        }

        return;
      }

      m_expanded.insert(parent);
      selected = std::move(parent);
    }
  }

  [[nodiscard]] bool expanded(const Path& path) const {
    return m_expanded.contains(path);
  }

  void remember(const Path& record, const Path& field) {
    m_selection = Selection{.record = record, .field = field};
  }

  void forget() {
    m_selection.reset();
  }

  [[nodiscard]] Path recordOr(const Path& fallback) const {
    return m_selection ? m_selection->record : fallback;
  }

  [[nodiscard]] Path fieldOr(const Path& record, const Path& fallback) const {
    return m_selection && m_selection->record == record ? m_selection->field : fallback;
  }

private:
  struct Selection {
    Path record;
    Path field;
  };

  [[nodiscard]] bool valid(int row) const {
    return row >= 0 && std::cmp_less(row, m_rows.size());
  }

  std::optional<Selection> m_selection;
  std::vector<Row> m_rows;
  std::set<Path> m_expanded;
  std::set<std::string> m_collapsed;
};
} // namespace editor

#endif
