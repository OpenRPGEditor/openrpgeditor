#ifndef ORE_GAME_CONSTANTS_CONTROLLER_HPP
#define ORE_GAME_CONSTANTS_CONTROLLER_HPP

#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/GameConstantExports.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <format>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace editor {
class GameConstantsController {
public:
  static constexpr int CATEGORY = 15;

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
    m_file = m_pages->file();
    m_names = m_pages->constantNames(group.key);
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

    m_query = text;
    m_byName = byName;
    return true;
  }

  [[nodiscard]] std::vector<Entry> rows(bool adding, std::string_view missing) const {
    std::vector<Entry> result;
    if (!current()) {
      return result;
    }

    const auto& list = entries();
    std::set<int> used;
    for (const auto& pair : list) {
      const int id = record::number(pair.at(0));
      if (adding) {
        used.insert(id);
      } else {
        const auto found = m_names.find(id);
        const std::string_view name = found == m_names.end() ? missing : std::string_view(found->second);
        append(result, id, name, pair.at(1).get_ref<const std::string&>());
      }
    }

    if (adding) {
      const int width = std::string_view(m_group->key) == "maps" ? 3 : 4;
      for (const auto& [id, name] : m_names) {
        if (!used.contains(id)) {
          append(result, id, name, std::format("{}_{:0{}}", m_group->fallback, id, width));
        }
      }
    }

    return result;
  }

  [[nodiscard]] Result commit(const Entry& entry, std::string_view alias, bool adding, bool remove) const {
    if (!current() || (adding && remove)) {
      return Result::Stale;
    }

    auto list = entries();
    auto selected = list.end();
    if (!adding) {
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

      if (adding) {
        list.push_back(Json::array({entry.id, std::string(alias)}));
      } else {
        selected->at(1) = std::string(alias);
      }
    }

    return m_pages->set(std::format("/{}", m_group->key), std::move(list)) ? Result::Applied : Result::Failed;
  }

private:
  using Json = DatabasePages::Json;

  [[nodiscard]] bool current() const {
    return m_group != nullptr && active() && m_pages->file() == m_file;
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

  void append(std::vector<Entry>& result, int id, std::string_view name, std::string_view alias) const {
    auto number = std::format("{:04}", id);
    if (m_query.empty() || matches(name) || (!m_byName && (matches(alias) || matches(number)))) {
      result.push_back({.id = id, .number = std::move(number), .name = std::string(name), .alias = std::string(alias)});
    }
  }

  DatabasePages* m_pages;
  const constants::Group* m_group{};
  std::filesystem::path m_file;
  DatabasePages::Names m_names;
  std::string m_query;
  bool m_byName{};
};
} // namespace editor

#endif
