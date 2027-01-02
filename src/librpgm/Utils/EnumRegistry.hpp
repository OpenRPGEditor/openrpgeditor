#pragma once

#include "Utils/EnumEntry.hpp"

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeindex>
#include <utility>
#include <vector>

#include <magic_enum/magic_enum.hpp>

namespace rpgm {
class EnumDefinition {
public:
  [[nodiscard]] const std::vector<EnumEntry>& entries() const {
    return m_entries;
  }

  [[nodiscard]] const EnumEntry* find(int value) const;
  [[nodiscard]] const EnumEntry* find(std::string_view key) const;

private:
  friend class EnumRegistry;
  std::vector<EnumEntry> m_entries;
  std::map<int, std::size_t> m_numbers;
  std::map<std::string, std::size_t, std::less<>> m_keys;
};

// Published definitions are immutable. Pointers remain valid for the registry's lifetime.
class EnumRegistry {
public:
  [[nodiscard]] static EnumRegistry& instance();

  // Publish a generated collection only when every definition can be registered.
  [[nodiscard]] bool registerBatch(bool (*populate)(EnumRegistry&));

  // Runtime-only types need no corresponding C++ declaration.
  [[nodiscard]] bool registerEnum(std::string name, std::vector<EnumEntry> entries) {
    return insert(std::move(name), std::move(entries), std::nullopt);
  }

  template <typename Enum>
    requires std::is_enum_v<Enum>
  [[nodiscard]] bool registerEnum(std::string name, std::vector<EnumEntry> entries) {
    for (const auto& entry : entries) {
      if (!std::in_range<std::underlying_type_t<Enum>>(entry.value)) {
        return false;
      }
    }

    return insert(std::move(name), std::move(entries), typeid(Enum));
  }

  [[nodiscard]] std::vector<std::string> names() const;
  [[nodiscard]] const EnumDefinition* find(std::string_view name) const;

  template <typename Enum>
    requires std::is_enum_v<Enum>
  [[nodiscard]] const EnumDefinition* find() const {
    return lookup(typeid(Enum));
  }

  template <typename Enum>
    requires std::is_enum_v<Enum>
  [[nodiscard]] const EnumEntry* find(Enum value) const {
    const auto number = magic_enum::enum_integer(value);
    const auto* type = find<Enum>();
    return type != nullptr && std::in_range<int>(number) ? type->find(static_cast<int>(number)) : nullptr;
  }

private:
  bool insert(std::string name, std::vector<EnumEntry> entries, std::optional<std::type_index> type);
  [[nodiscard]] const EnumDefinition* lookup(std::type_index type) const;

  mutable std::shared_mutex m_mutex;
  std::map<std::string, EnumDefinition, std::less<>> m_definitions;
  std::map<std::type_index, const EnumDefinition*> m_types;
};
} // namespace rpgm
