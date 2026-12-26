#ifndef ORE_EDITOR_DATABASE_RECORD_FILTER_HPP
#define ORE_EDITOR_DATABASE_RECORD_FILTER_HPP

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace editor {
// A filtered table row is not a document slot. Keep the last slot while the list is empty.
class RecordFilter {
public:
  bool setQuery(std::string_view query, bool nameOnly) {
    if (m_query == query && m_nameOnly == nameOnly) {
      return false;
    }

    m_query = query;
    m_nameOnly = nameOnly;
    return true;
  }

  void begin(int preferred) {
    m_slots.clear();
    m_selected = -1;
    m_preferred = preferred;
  }

  bool append(int slot, std::string_view name, std::string_view label) {
    const auto match = [](unsigned char left, unsigned char right) {
      return std::tolower(left) == std::tolower(right);
    };

    if (!m_query.empty() && std::ranges::search(m_nameOnly ? name : label, m_query, match).empty()) {
      return false;
    }

    if (m_selected < 0 || slot == m_preferred) {
      m_selected = static_cast<int>(m_slots.size());
    }

    m_slots.push_back(slot);
    return true;
  }

  bool select(int row) {
    if (row < 0 || std::cmp_greater_equal(row, m_slots.size())) {
      return false;
    }

    m_selected = row;
    return true;
  }

  [[nodiscard]] int row() const {
    return m_selected;
  }

  [[nodiscard]] int slot() const {
    return m_selected < 0 ? -1 : m_slots.at(static_cast<std::size_t>(m_selected));
  }

  [[nodiscard]] int preferred() const {
    return m_selected < 0 ? m_preferred : slot();
  }

  template <class Predicate>
  [[nodiscard]] int find(Predicate matches) const {
    const auto found = std::ranges::find_if(m_slots, matches);
    return found == m_slots.end() ? -1 : static_cast<int>(found - m_slots.begin());
  }

private:
  std::vector<int> m_slots;
  std::string m_query;
  int m_selected{-1};
  int m_preferred{-1};
  bool m_nameOnly{};
};
} // namespace editor

#endif
