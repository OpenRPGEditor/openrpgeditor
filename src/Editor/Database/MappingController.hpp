#ifndef ORE_MAPPING_CONTROLLER_HPP
#define ORE_MAPPING_CONTROLLER_HPP

#include "Database/DatabaseFiles.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/ExtensionFiles.hpp"
#include "Editor/Database/ImportMappings.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace editor {
class MappingController {
public:
  enum class Result : std::uint8_t {
    Applied,
    Confirm,
    DuplicateId,
    InvalidName,
    Stale,
    Failed,
  };

  struct Entry {
    int sourceId{1};
    int targetId{};
    std::string sourceName;
    std::string targetName;
  };

  explicit MappingController(DatabasePages& pages)
  : m_pages(&pages) {}

  static constexpr int IMPORT_TAB = 3;
  static constexpr int EVENT_TAB = 2;

  [[nodiscard]] static std::string_view catalogue(int tab) {
    constexpr std::array names{"variables", "switches", "commonEvents"};
    return names.at(static_cast<std::size_t>(tab));
  }

  [[nodiscard]] int maximum(int tab) const {
    const auto count = record::field(m_pages->document(), catalogue(tab)).size();
    return count > 1 ? static_cast<int>(count - 1) : 1;
  }

  void cancelResize() {
    m_pending = nullptr;
    m_count = 0;
  }

  Result resize(int tab, int count) {
    if (count <= 0 || tab < 0 || tab >= EVENT_TAB || !active(rpgm::files::SYSTEM)) {
      return Result::Stale;
    }

    const auto key = catalogue(tab);
    const auto& current = record::field(m_pages->document(), key);
    const auto size = static_cast<std::size_t>(count) + 1;
    if (current.size() > size && (m_count != count || m_pending != current)) {
      m_pending = current;
      m_count = count;
      return Result::Confirm;
    }

    cancelResize();
    auto names = current.is_null() ? Json::array() : current;
    if (!names.is_array()) {
      return Result::Stale;
    }

    names.get_ref<Json::array_t&>().resize(size, "");
    return write(key, std::move(names));
  }

  Result rename(int tab, int id, std::string_view before, std::string_view name) {
    const bool event = tab == EVENT_TAB;
    if (tab < 0 || tab >= IMPORT_TAB || id <= 0 || !active(event ? rpgm::files::COMMON_EVENTS : rpgm::files::SYSTEM)) {
      return Result::Stale;
    }

    const auto& data = m_pages->document();
    const auto slot = static_cast<std::size_t>(id);
    const auto& entry = record::at(event ? data : record::field(data, catalogue(tab)), slot);
    const auto& value = event ? record::field(entry, "name") : entry;
    if (entry.is_null() || (value.is_string() ? value != before : !before.empty())) {
      return Result::Stale;
    }

    const auto path = event ? std::format("/{}/name", id) : std::format("/{}/{}", catalogue(tab), id);
    return m_pages->set(path, std::string(name)) ? Result::Applied : Result::Failed;
  }

  [[nodiscard]] std::vector<Entry> imports(const imports::Group& group) const {
    std::vector<Entry> rows;
    const auto& entries = record::field(m_pages->document(), group.key);
    rows.reserve(entries.size());
    if (group.catalogue != nullptr) {
      for (const auto& pair : entries) {
        rows.push_back({.sourceId = record::number(pair.at(0)), .targetId = record::number(pair.at(1)), .sourceName = {}, .targetName = {}});
      }
    } else {
      for (const auto& [key, value] : entries.items()) {
        rows.push_back({.sourceName = key, .targetName = value.get<std::string>()});
      }
    }

    return rows;
  }

  Result edit(const imports::Group& group, const Entry* original, const Entry* replacement) const {
    if (!active(extensionFiles::MAPPINGS) || (original == nullptr && replacement == nullptr)) {
      return Result::Stale;
    }

    auto entries = record::field(m_pages->document(), group.key);
    const auto result = group.catalogue != nullptr ? editIds(entries, original, replacement) : editFiles(entries, original, replacement);
    return result == Result::Applied ? write(group.key, std::move(entries)) : result;
  }

private:
  using Json = DatabasePages::Json;

  [[nodiscard]] bool active(std::string_view file) const {
    return m_pages->category() == DatabasePages::MAPPINGS_CATEGORY && m_pages->file().filename() == file;
  }

  [[nodiscard]] Result write(std::string_view key, Json entries) const {
    return m_pages->set(std::format("/{}", key), std::move(entries)) ? Result::Applied : Result::Failed;
  }

  static Result editIds(Json& entries, const Entry* original, const Entry* replacement) {
    if (entries.is_null()) {
      entries = Json::array();
    }

    // An import can reorder the rows while the editor still displays the old order.
    auto found = entries.end();
    for (auto it = entries.begin(); it != entries.end(); ++it) {
      if (original != nullptr && it->at(0) == original->sourceId) {
        found = it;
      } else if (replacement != nullptr && it->at(0) == replacement->sourceId) {
        return Result::DuplicateId;
      }
    }

    if (original != nullptr && (found == entries.end() || found->at(1) != original->targetId)) {
      return Result::Stale;
    }

    if (replacement == nullptr) {
      entries.erase(found);
    } else {
      auto pair = Json::array({replacement->sourceId, replacement->targetId});
      if (found == entries.end()) {
        entries.push_back(std::move(pair));
      } else {
        *found = std::move(pair);
      }
    }

    return Result::Applied;
  }

  static Result editFiles(Json& entries, const Entry* original, const Entry* replacement) {
    if (entries.is_null()) {
      entries = Json::object();
    }

    if (original != nullptr) {
      const auto found = entries.find(original->sourceName);
      if (found == entries.end() || *found != original->targetName) {
        return Result::Stale;
      }

      if (replacement != nullptr && original->sourceName == replacement->sourceName) {
        *found = replacement->targetName;
        return Result::Applied;
      }

      entries.erase(found);
    }

    if (replacement != nullptr) {
      if (replacement->sourceName.empty() || entries.contains(replacement->sourceName)) {
        return Result::InvalidName;
      }

      entries.emplace(replacement->sourceName, replacement->targetName);
    }

    return Result::Applied;
  }

  DatabasePages* m_pages;
  Json m_pending;
  int m_count{};
};
} // namespace editor

#endif
