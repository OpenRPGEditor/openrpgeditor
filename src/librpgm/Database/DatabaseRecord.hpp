#pragma once

#include "Database/DatabaseDocuments.hpp"
#include <cstddef>
#include <filesystem>
#include <memory>
#include <string_view>
#include <utility>

namespace rpgm {
// Editable arrays reserve slot zero. Imported records may omit an ID.
[[nodiscard]] bool validRecord(const DatabaseDocuments::Json& record, std::size_t slot);
[[nodiscard]] bool validRecords(const DatabaseDocuments::Json& rows);

// System, Types and Terms edit the same document. Imported fields may be absent.
[[nodiscard]] bool validSystem(const DatabaseDocuments::Json& system);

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
