#include "Utils/EnumRegistry.hpp"

#include "Database/Enums.hpp"
#include "Utils/EnumEntry.hpp"
#include "Utils/Translation.hpp"

#include <cstddef>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <typeindex>
#include <utility>
#include <vector>

namespace rpgm {
std::string EnumEntry::label() const {
  return i18n::tr(source);
}

std::string EnumEntry::description() const {
  return i18n::tr(detail);
}

const EnumEntry* EnumDefinition::find(int value) const {
  const auto item = m_numbers.find(value);
  return item == m_numbers.end() ? nullptr : &m_entries.at(item->second);
}

const EnumEntry* EnumDefinition::find(std::string_view key) const {
  const auto item = m_keys.find(key);
  return item == m_keys.end() ? nullptr : &m_entries.at(item->second);
}

EnumRegistry& EnumRegistry::instance() {
  static EnumRegistry registry;
  [[maybe_unused]] static const bool skInitialized = registerEnums(registry);
  return registry;
}

bool EnumRegistry::registerBatch(bool (*populate)(EnumRegistry&)) {
  EnumRegistry batch;
  if (populate == nullptr || !populate(batch)) {
    return false;
  }

  const std::unique_lock lock(m_mutex);
  for (const auto& item : batch.m_definitions) {
    if (m_definitions.contains(item.first)) {
      return false;
    }
  }

  for (const auto& item : batch.m_types) {
    if (m_types.contains(item.first)) {
      return false;
    }
  }

  // Transferring map nodes preserves the definition addresses held by the type index.
  m_definitions.merge(batch.m_definitions);
  m_types.merge(batch.m_types);
  return true;
}

bool EnumRegistry::insert(std::string name, std::vector<EnumEntry> entries, std::optional<std::type_index> type) {
  if (name.empty() || entries.empty()) {
    return false;
  }

  EnumDefinition definition;
  definition.m_entries = std::move(entries);
  std::size_t index = 0;
  for (auto& entry : definition.m_entries) {
    if (entry.name.empty() || !definition.m_numbers.emplace(entry.value, index).second || !definition.m_keys.emplace(entry.name, index).second) {
      return false;
    }

    if (entry.identifier.empty()) {
      entry.identifier = entry.name;
    } else if (entry.identifier != entry.name && !definition.m_keys.emplace(entry.identifier, index).second) {
      return false;
    }

    if (entry.source.empty()) {
      entry.source = entry.name;
    }

    if (entry.detail.empty()) {
      entry.detail = entry.source;
    }

    ++index;
  }

  const std::unique_lock lock(m_mutex);
  if (type && m_types.contains(*type)) {
    return false;
  }

  const auto [item, added] = m_definitions.try_emplace(std::move(name), std::move(definition));
  if (added && type) {
    m_types.emplace(*type, &item->second);
  }

  return added;
}

std::vector<std::string> EnumRegistry::names() const {
  const std::shared_lock lock(m_mutex);
  std::vector<std::string> result;
  result.reserve(m_definitions.size());
  for (const auto& [name, definition] : m_definitions) {
    result.push_back(name);
  }

  return result;
}

const EnumDefinition* EnumRegistry::find(std::string_view name) const {
  const std::shared_lock lock(m_mutex);
  const auto item = m_definitions.find(name);
  return item == m_definitions.end() ? nullptr : &item->second;
}

const EnumDefinition* EnumRegistry::lookup(std::type_index type) const {
  const std::shared_lock lock(m_mutex);
  const auto item = m_types.find(type);
  return item == m_types.end() ? nullptr : item->second;
}
} // namespace rpgm
