#pragma once

#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <unordered_map>

namespace rpgm {
using RecordNames = std::unordered_map<int, std::string>;

// Commands use the first matching stored ID, which can differ from the slot.
inline bool indexRecordNames(const nlohmann::ordered_json* rows, RecordNames& names) {
  if (!rows || !rows->is_array()) {
    return false;
  }

  rpgm::RecordNames staged;
  for (const auto& row : *rows) {
    if (row.is_null()) {
      continue;
    }

    if (!row.is_object() || (row.contains("id") && !row.at("id").is_number_integer()) || (row.contains("name") && !row.at("name").is_string())) {
      return false;
    }

    staged.try_emplace(row.value("id", 0), row.value("name", ""));
  }

  names.swap(staged);
  return true;
}

// Keep list positions and nulls for consumers using slot numbers. The parser
// still checks skipped subtrees and must consume the entire file.
inline nlohmann::ordered_json readRecordNames(std::ifstream& input) {
  using Json = nlohmann::ordered_json;
  if (!input) {
    return {};
  }

  const auto keep = [](int depth, Json::parse_event_t event, const Json& key) {
    return depth != 2 || event != Json::parse_event_t::key || key == "id" || key == "name";
  };

  auto rows = Json::parse(input, keep, false);
  if (!input.eof() || !rows.is_array()) {
    return {};
  }

  return rows;
}

inline nlohmann::ordered_json recordNames(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  return readRecordNames(input);
}
} // namespace rpgm
