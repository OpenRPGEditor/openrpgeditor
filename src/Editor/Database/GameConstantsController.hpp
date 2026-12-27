#ifndef ORE_GAME_CONSTANTS_CONTROLLER_HPP
#define ORE_GAME_CONSTANTS_CONTROLLER_HPP

#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/GameConstantExports.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace editor {
class GameConstantsController {
public:
  static constexpr int CATEGORY = DatabasePages::CONSTANTS_CATEGORY;

  struct Entry {
    int id{};
    std::string number;
    std::string name;
    std::string alias;
  };

  enum class Result : std::uint8_t {
    Applied,
    Stale,
    Invalid,
    Duplicate,
    Failed,
  };

  explicit GameConstantsController(DatabasePages& pages)
  : m_pages(&pages) {}

  [[nodiscard]] bool active() const {
    return m_pages->category() == CATEGORY;
  }

  void load(const constants::Group& group) {
    m_group = &group;
    const auto owner = m_pages->watchField(Json::json_pointer{}).document.lock();
    m_document = std::shared_ptr<const Json>(owner, &m_pages->document());
    m_exportId = 0;
    m_candidateId = 0;
    m_reveal = 0;
    m_adding = false;
    m_names = m_pages->constantNames(group.key);
  }

  [[nodiscard]] const std::string& error() const {
    return m_pages->error();
  }

  [[nodiscard]] bool generate() const {
    return current() && m_pages->generateConstants();
  }

  [[nodiscard]] bool save() const {
    return current() && m_pages->saveConstants();
  }

  [[nodiscard]] bool automatic() const {
    return record::flag(m_pages->document(), "generateJS");
  }

  [[nodiscard]] bool setAutomatic(bool enabled) const {
    return current() && m_pages->set("/generateJS", enabled);
  }

  bool filter(std::string_view text, bool byName) {
    if (text == m_query && byName == m_byName) {
      return false;
    }

    m_reveal = 0;
    m_query = text;
    m_byName = byName;
    return true;
  }

  [[nodiscard]] bool adding() const {
    return m_adding;
  }

  void toggleAdd() {
    m_adding = !m_adding;
    m_candidateId = 0;
  }

  [[nodiscard]] const Entry* select(int row) {
    if (row < 0 || !std::cmp_less(row, m_rows.size())) {
      return nullptr;
    }

    const auto& entry = m_rows.at(static_cast<std::size_t>(row));
    if (m_adding) {
      m_candidateId = entry.id;
    } else {
      m_exportId = entry.id;
    }

    return &entry;
  }

  [[nodiscard]] const std::vector<Entry>& rows() const {
    return m_rows;
  }

  [[nodiscard]] int rebuild(std::string_view missing) {
    m_rows.clear();
    if (!current()) {
      return -1;
    }

    const auto& list = entries();
    std::set<int> used;
    for (const auto& pair : list) {
      const int id = record::number(pair.at(0));
      if (m_adding) {
        used.insert(id);
      } else {
        const auto found = m_names.find(id);
        const std::string_view name = found == m_names.end() ? missing : std::string_view(found->second);
        append(id, name, pair.at(1).get_ref<const std::string&>());
      }
    }

    if (m_adding) {
      const int width = std::string_view(m_group->key) == "maps" ? 3 : 4;
      for (const auto& [id, name] : m_names) {
        if (!used.contains(id)) {
          append(id, name, std::format("{}_{:0{}}", m_group->fallback, id, width));
        }
      }
    }

    if (m_rows.empty()) {
      return -1;
    }

    const auto selected = std::ranges::find(m_rows, m_adding ? m_candidateId : m_exportId, &Entry::id);
    return selected == m_rows.end() ? 0 : static_cast<int>(selected - m_rows.begin());
  }

  [[nodiscard]] Result commit(int row, std::string_view alias, bool remove) {
    if (!current() || (m_adding && remove) || row < 0 || !std::cmp_less(row, m_rows.size())) {
      return Result::Stale;
    }

    const auto& entry = m_rows.at(static_cast<std::size_t>(row));
    auto list = entries();
    auto selected = list.end();
    if (!m_adding) {
      // A filtered row number no longer identifies an export after a reorder.
      selected = std::ranges::find_if(list, [&entry](const Json& pair) {
        return pair.at(0) == entry.id && pair.at(1) == entry.alias;
      });
      if (selected == list.end()) {
        return Result::Stale;
      }
    }

    if (remove) {
      list.erase(selected);
    } else {
      if (!constants::validAlias(alias)) {
        return Result::Invalid;
      }

      for (auto it = list.begin(); it != list.end(); ++it) {
        if (it != selected && (it->at(0) == entry.id || it->at(1) == alias)) {
          return Result::Duplicate;
        }
      }

      if (m_adding) {
        list.push_back(Json::array({entry.id, std::string(alias)}));
      } else {
        selected->at(1) = std::string(alias);
      }
    }

    if (!m_pages->set(std::format("/{}", m_group->key), std::move(list))) {
      return Result::Failed;
    }

    // Keep Apply on the edited export even if the new alias stops matching the search.
    m_adding = false;
    m_exportId = remove ? 0 : entry.id;
    m_reveal = m_exportId;
    return Result::Applied;
  }

private:
  using Json = DatabasePages::Json;

  [[nodiscard]] bool current() const {
    return m_group != nullptr && active() && m_document.lock().get() == &m_pages->document();
  }

  [[nodiscard]] const Json& entries() const {
    static const auto empty = Json::array();
    const auto& list = record::field(m_pages->document(), m_group->key);
    return list.is_array() ? list : empty;
  }

  [[nodiscard]] bool matches(std::string_view value) const {
    return std::ranges::contains_subrange(value, m_query, [](unsigned char left, unsigned char right) {
      return std::tolower(left) == std::tolower(right);
    });
  }

  void append(int id, std::string_view name, std::string_view alias) {
    auto number = std::format("{:04}", id);
    if ((!m_adding && m_reveal == id) || m_query.empty() || matches(name) || (!m_byName && (matches(alias) || matches(number)))) {
      m_rows.push_back({.id = id, .number = std::move(number), .name = std::string(name), .alias = std::string(alias)});
    }
  }

  DatabasePages* m_pages;
  const constants::Group* m_group{};
  std::weak_ptr<const Json> m_document;
  std::vector<Entry> m_rows;
  int m_exportId{};
  int m_candidateId{};
  int m_reveal{};
  bool m_adding{};
  DatabasePages::Names m_names;
  std::string m_query;
  bool m_byName{};
};
} // namespace editor

#endif
