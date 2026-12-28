#ifndef ORE_MAPPING_CONTROLLER_HPP
#include "Editor/Project/ObjectLimitsPriv.hpp"
#define ORE_MAPPING_CONTROLLER_HPP

#include "Database/DatabaseFiles.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/ExtensionFiles.hpp"
#include "Editor/Database/ImportMappings.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include "Editor/Database/SystemController.hpp"
#include "glacier/core/Translation.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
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
    LimitExceeded,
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

  static constexpr int VARIABLE_TAB = 0;
  static constexpr int SWITCH_TAB = 1;
  static constexpr int IMPORT_TAB = 3;
  static constexpr int EVENT_TAB = 2;

  [[nodiscard]] bool active() const {
    return m_pages->category() == DatabasePages::MAPPINGS_CATEGORY;
  }

  [[nodiscard]] const std::string& error() const {
    return m_pages->error();
  }

  [[nodiscard]] bool open(int tab) const {
    constexpr std::array categories{SystemController::SYSTEM, SystemController::SYSTEM, DatabasePages::COMMON_EVENTS_CATEGORY, DatabasePages::MAPPINGS_CATEGORY};
    return active() && tab >= 0 && std::cmp_less(tab, categories.size()) && m_pages->selectMapping(categories.at(static_cast<std::size_t>(tab)));
  }

  [[nodiscard]] int tabForDocument(int previous) const {
    const auto file = m_pages->file().filename();
    if (file == extensionFiles::MAPPINGS) {
      return IMPORT_TAB;
    }

    if (file == rpgm::files::COMMON_EVENTS) {
      return EVENT_TAB;
    }

    return previous == SWITCH_TAB ? SWITCH_TAB : VARIABLE_TAB;
  }

  [[nodiscard]] static std::string_view catalogue(int tab) {
    constexpr std::array names{"variables", "switches", "commonEvents"};
    return names.at(static_cast<std::size_t>(tab));
  }

  [[nodiscard]] int maximum(int tab) const {
    const auto count = record::field(m_pages->document(), catalogue(tab)).size();
    return count > 1 ? static_cast<int>(count - 1) : 1;
  }

  [[nodiscard]] int ceiling(int tab) const {
    const auto limit = ObjectLimits(m_pages->file().parent_path()).maximum(catalogue(tab));
    return std::max(maximum(tab), limit);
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
    if (count > ceiling(tab)) {
      cancelResize();
      return Result::LimitExceeded;
    }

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

  void filter(std::string_view query, bool byName) {
    m_filter = query;
    m_byName = byName;
  }

  [[nodiscard]] const Entry* entry(int row) const {
    return row >= 0 && std::cmp_less(row, m_visible.size()) ? &m_visible.at(static_cast<std::size_t>(row)) : nullptr;
  }

  void select(int row) {
    if (const auto* item = entry(row)) {
      m_selection.at(m_section) = *item;
      if (m_section == EVENT_TAB) {
        const auto owner = m_pages->watchRecord(std::format("/{}", item->sourceId)).document.lock();
        m_document = std::shared_ptr<const Json>(owner, &m_pages->document());
      }
    }
  }

  // The three catalogues and each LCF group have independent source keys.
  template <typename Append>
  [[nodiscard]] int rebuild(int tab, std::size_t groupIndex, const Entry* preferred, Append append) {
    cancelResize();
    const auto& group = imports::GROUPS.at(groupIndex);
    const bool importing = tab == IMPORT_TAB;
    const bool files = importing && group.catalogue == nullptr;
    m_section = importing ? IMPORT_TAB + groupIndex : static_cast<std::size_t>(tab);
    m_visible.clear();
    const auto& previous = m_selection.at(m_section);
    const auto* target = preferred;
    if (target == nullptr && previous) {
      target = &*previous;
    }

    const auto owner = m_pages->watchField(Json::json_pointer{}).document.lock();
    m_document = std::shared_ptr<const Json>(owner, &m_pages->document());
    int selected = -1;
    const auto include = [&](const Entry& item, bool visible) {
      const bool match = target != nullptr && (files ? item.sourceName == target->sourceName : item.sourceId == target->sourceId);
      if (!visible && (!match || preferred == nullptr)) {
        return false;
      }

      if (match) {
        selected = static_cast<int>(m_visible.size());
      }

      return true;
    };

    if (!importing) {
      const auto names = m_pages->constantNames(catalogue(tab));
      m_visible.reserve(names.size());
      for (const auto& [id, name] : names) {
        Entry item{.sourceId = id, .sourceName = {}, .targetName = {}};
        auto label = std::format("#{:04}", id);
        if (include(item, m_byName || m_filter.empty() ? matches(name) : matches(std::format("{} {}", label, name)))) {
          append(std::vector<std::string>{std::move(label), name});
          m_visible.push_back(std::move(item));
        }
      }
    } else {
      const auto& entries = record::field(m_pages->document(), group.key);
      m_visible.reserve(entries.size());
      if (files) {
        for (const auto& [key, value] : entries.items()) {
          Entry item{.sourceName = key, .targetName = value.get<std::string>()};
          if (include(item, m_filter.empty() || matches(std::format("{} {}", item.sourceName, item.targetName)))) {
            append(std::vector<std::string>{item.sourceName, item.targetName});
            m_visible.push_back(std::move(item));
          }
        }
      } else {
        const auto names = m_pages->constantNames(group.catalogue);
        for (const auto& pair : entries) {
          Entry item{.sourceId = record::number(pair.at(0)), .targetId = record::number(pair.at(1)), .sourceName = {}, .targetName = {}};
          const auto found = names.find(item.targetId);
          auto label = item.targetId == 0 ? glacier::tr("Unassigned") : glacier::tr("Missing target");
          if (item.targetId != 0 && found != names.end()) {
            label = found->second;
          }

          const auto source = std::to_string(item.sourceId);
          const auto destination = std::to_string(item.targetId);
          if (include(item, m_byName || m_filter.empty() ? matches(label) : matches(std::format("{} {} {}", label, source, destination)))) {
            append(std::vector<std::string>{source, destination, std::move(label)});
            m_visible.push_back(std::move(item));
          }
        }
      }
    }

    return m_visible.empty() ? -1 : std::max(selected, 0);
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

  [[nodiscard]] bool matches(std::string_view text) const {
    return m_filter.empty() || std::ranges::contains_subrange(text, m_filter, [](unsigned char left, unsigned char right) {
             return std::tolower(left) == std::tolower(right);
           });
  }

  [[nodiscard]] bool active(std::string_view file) const {
    return active() && m_document.lock().get() == &m_pages->document() && m_pages->file().filename() == file;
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
  std::weak_ptr<const Json> m_document;
  std::array<std::optional<Entry>, IMPORT_TAB + imports::GROUPS.size()> m_selection;
  std::size_t m_section{};
  std::vector<Entry> m_visible;
  std::string m_filter;
  bool m_byName{};
  Json m_pending;
  int m_count{};
};
} // namespace editor

#endif
