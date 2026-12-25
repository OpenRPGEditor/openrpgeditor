#pragma once

#include "Database/DatabaseDocuments.hpp"
#include "Database/RecordNames.hpp"
#include <filesystem>

namespace editor {
inline nlohmann::ordered_json readRecordNames(const std::filesystem::path& path) {
  return rpgm::recordNames(path);
}
} // namespace editor
