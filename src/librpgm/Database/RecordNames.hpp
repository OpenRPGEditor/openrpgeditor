#pragma once

#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string>
#include <unordered_map>
#include <utility>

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

    if (!row.is_object() || (row.contains("name") && !row.at("name").is_string())) {
      return false;
    }

    int id = 0;
    if (const auto key = row.find("id"); key != row.end()) {
      using Json = nlohmann::ordered_json;
      if (!key->is_number_integer()) {
        return false;
      }

      // Check the stored sign before narrowing so an oversized ID cannot
      // alias an earlier record and silently change command references.
      const bool fits = key->is_number_unsigned() ? std::in_range<int>(key->get<Json::number_unsigned_t>()) : std::in_range<int>(key->get<Json::number_integer_t>());
      if (!fits) {
        return false;
      }

      id = key->get<int>();
    }

    staged.try_emplace(id, row.value("name", ""));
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
