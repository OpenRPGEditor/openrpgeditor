#pragma once

#include "Database/EditStamp.hpp"

#include <limits>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace rpgm {
// Remember only the original slots removed or replaced by structural edits.
// Existing rows track their own field edits through IModifiable.
template <class Row>
class RecordChanges {
public:
  template <class Initialize>
  bool resize(std::vector<Row>& rows, int count, bool track, Initialize initialize) {
    if (count < 0 || count == std::numeric_limits<int>::max()) {
      return false;
    }

    const auto size = static_cast<size_t>(count) + 1;
    const auto previous = rows.size();
    if (size == previous || size > rows.max_size()) {
      return false;
    }

    if (track) {
      rememberSize(previous);
      for (auto i = size; i < previous && i < *m_size; ++i) {
        m_original.try_emplace(i, std::move(rows[i]));
      }
    }

    // Assigning slot IDs and initial command lists is part of a single edit.
    EditStamp::Loading loading;
    rows.resize(size);
    for (auto i = previous; i < size; ++i) {
      if (i != 0) {
        initialize(rows[i], static_cast<int>(i));
      }
    }

    return true;
  }

  void remember(const std::vector<Row>& rows, size_t index) {
    rememberSize(rows.size());
    if (index < *m_size) {
      m_original.try_emplace(index, rows[index]);
    }
  }

  void accept() {
    m_original.clear();
    m_size.reset();
  }

  void restore(std::vector<Row>& rows) {
    if (!m_size) {
      return;
    }

    rows.resize(*m_size);
    for (auto& [index, row] : m_original) {
      // A row can have pending edits from before it left the collection.
      if constexpr (requires { row.restoreOriginal(); }) {
        row.restoreOriginal();
      } else if (row) {
        row->restoreOriginal();
      }

      rows[index] = std::move(row);
    }

    accept();
  }

private:
  void rememberSize(size_t size) {
    if (!m_size) {
      m_size = size;
    }
  }

  std::optional<size_t> m_size;
  std::map<size_t, Row> m_original;
};
} // namespace rpgm
