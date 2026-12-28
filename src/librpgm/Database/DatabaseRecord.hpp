#pragma once

#include "Database/DatabaseDocuments.hpp"
#include <cstddef>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace rpgm {
// Editable arrays reserve slot zero. Imported records may omit an ID.
[[nodiscard]] bool validRecord(const DatabaseDocuments::Json& record, std::size_t slot);
[[nodiscard]] bool validRecords(const DatabaseDocuments::Json& rows);

// Imported records without an embedded ID use their original array slot.
// An invalid explicit ID must never select a different row.
[[nodiscard]] int catalogueId(const DatabaseDocuments::Json& row, std::size_t slot);
[[nodiscard]] std::map<int, std::string> catalogueNames(const DatabaseDocuments::Json& rows);

// Resize operations address physical slots, even if an imported ID differs.
[[nodiscard]] std::map<int, std::string> slotNames(const DatabaseDocuments::Json& rows);

// System, Types and Terms edit the same document. Imported fields may be absent.
[[nodiscard]] bool validSystem(const DatabaseDocuments::Json& system);

// Switches and variables are one-based. Preserve the project’s reserved slot zero.
using SystemNames = std::map<int, std::string>;
[[nodiscard]] bool readSystemNames(const DatabaseDocuments::Json& system, std::string_view key, SystemNames& labels);
[[nodiscard]] std::optional<DatabaseDocuments::Json> replaceSystemNames(const DatabaseDocuments::Json& system, std::string_view key, const SystemNames& before, const SystemNames& after);

// One template per expansion. The caller assigns the destination slot.
[[nodiscard]] DatabaseDocuments::Json blankRecord(std::string_view file, bool mz);

// MV and MZ reference array slots, which may differ from the embedded id.
// An aliasing pointer keeps the original document alive across replacements.
[[nodiscard]] inline std::shared_ptr<const DatabaseDocuments::Json> databaseRecord(const std::filesystem::path& file, int slot) {
  if (slot <= 0) {
    return {};
  }

  auto input = databaseInput(file);
  if (!input) {
    return {};
  }

  const auto& rows = input->value();
  const auto index = static_cast<std::size_t>(slot);
  if (!rows.is_array() || index >= rows.size()) {
    return {};
  }

  const auto& row = rows.at(index);
  if (!row.is_object()) {
    return {};
  }

  return {std::move(input), &row};
}
} // namespace rpgm
