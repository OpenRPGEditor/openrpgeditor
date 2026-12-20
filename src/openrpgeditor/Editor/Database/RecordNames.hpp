#pragma once

#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

namespace editor {
// Read-only picker data. Keep the original array slots, including nulls,
// since some catalogues use the array index and others use the stored id.
inline nlohmann::ordered_json readRecordNames(const std::filesystem::path& path) {
  using Json = nlohmann::ordered_json;
  std::ifstream input(path, std::ios::binary);
  if (!input)
    return {};
  const auto keep = [](int depth, Json::parse_event_t event, const Json& key) { return depth != 2 || event != Json::parse_event_t::key || key == "id" || key == "name"; };
  auto rows = Json::parse(input, keep, false);
  // A filtered subtree still has to parse, and an embedded NUL is not EOF.
  if (!input.eof() || !rows.is_array())
    return {};
  return rows;
}
} // namespace editor
