#ifndef ORE_RECORD_SELECTION_HPP
#define ORE_RECORD_SELECTION_HPP

#include "Database/DatabaseField.hpp"
#include "Database/JsonInteger.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include <cstddef>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace editor::record {
using Json = DatabasePages::Json;

inline const Json& field(const Json& obj, std::string_view key) {
  static const Json empty;
  const auto it = obj.find(key);
  return it == obj.end() ? empty : *it;
}

inline const Json& lookup(const Json& object, std::string_view key) {
  if (!key.contains('/')) {
    return field(object, key);
  }

  static const Json empty;
  const auto* value = rpgm::databaseField(object, std::format("/{}", key));
  return value == nullptr ? empty : *value;
}

inline const Json& at(const Json& array, std::size_t index) {
  static const Json empty;
  return array.is_array() && index < array.size() ? array.at(index) : empty;
}

inline int number(const Json& val, int fallback = 0) {
  return rpgm::fitsInt(val) ? val.get<int>() : fallback;
}

inline int integer(const Json& obj, std::string_view key, int fallback = 0) {
  return number(field(obj, key), fallback);
}

inline std::string text(const Json& obj, std::string_view key) {
  const auto& value = field(obj, key);
  return value.is_string() ? value.get<std::string>() : std::string{};
}

inline bool flag(const Json& obj, std::string_view key) {
  return field(obj, key) == true;
}

struct Selection {
  // A selection stays bound to the same page cache for its entire lifetime.
  DatabasePages& pages; // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members)
  int category;
  std::string path;

  [[nodiscard]] const Json& value() const {
    static const Json empty;
    if (path.empty() || pages.category() != category) {
      return empty;
    }

    const auto* selected = rpgm::databaseField(pages.document(), path);
    return selected == nullptr ? empty : *selected;
  }

  [[nodiscard]] bool setCommands(std::string_view key, Json data, std::shared_ptr<const CommandHistory> history) const {
    return value().is_object() && pages.set(std::format("{}/{}", path, key), std::move(data), std::nullopt, std::move(history));
  }

  [[nodiscard]] bool set(std::string_view key, Json data, std::optional<DatabasePages::RowHistory> rows = {}) const {
    return value().is_object() && pages.set(std::format("{}/{}", path, key), std::move(data), rows);
  }
};
} // namespace editor::record

#endif
