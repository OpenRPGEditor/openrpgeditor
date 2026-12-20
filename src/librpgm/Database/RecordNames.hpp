#pragma once

#include <fstream>
#include <nlohmann/json.hpp>
#include <unordered_map>

namespace rpgm {
using RecordNames = std::unordered_map<int, std::string>;

// Keep list positions and nulls for consumers using slot numbers. The parser
// still checks skipped subtrees and must consume the entire file.
inline nlohmann::ordered_json readRecordNames(std::ifstream& input) {
  using Json = nlohmann::ordered_json;
  if (!input)
    return {};
  const auto keep = [](int depth, Json::parse_event_t event, const Json& key) { return depth != 2 || event != Json::parse_event_t::key || key == "id" || key == "name"; };
  auto rows = Json::parse(input, keep, false);
  if (!input.eof() || !rows.is_array())
    return {};
  return rows;
}
} // namespace rpgm
