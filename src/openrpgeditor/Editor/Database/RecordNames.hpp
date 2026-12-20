#pragma once

#include "Database/RecordNames.hpp"
#include <filesystem>

namespace editor {
inline nlohmann::ordered_json readRecordNames(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  return rpgm::readRecordNames(input);
}
} // namespace editor
