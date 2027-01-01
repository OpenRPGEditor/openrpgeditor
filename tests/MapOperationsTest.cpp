#include "Editor/Map/MapOperations.hpp"
#include "Database/MapTransform.hpp"

#include <limits>

int main() {
  using Operations = editor::MapOperations;
  using Json = Operations::Json;
  if (!Operations::valid(Operations::create(1, 1, 10001)) || !Operations::create(1, 1, 0).is_null()) {
    return 101;
  }

  const auto blank = Operations::create();
  if (!Operations::valid(blank) || blank["data"].size() != 17 * 13 * 6 || !blank["events"].empty() || Operations::edit(nullptr, blank) != blank) {
    return 1;
  }

  auto map = Operations::create(3, 2, 7);
  map["events"] = Json::array({nullptr, Json{{"id", 1}, {"x", 2}, {"y", 1}, {"pages", Json::array()}}, nullptr, Json{{"id", 3}, {"x", 0}, {"y", 0}, {"pages", Json::array()}}});
  map["extension"] = 42;
  for (int i = 0; i < 36; ++i) {
    map["data"][i] = i + 1;
  }

  map["data"][24] = -2147483645;
  map["data"][29] = 1073741829;
  auto info = Operations::info(0, 425, 387, "Map");
  info["quick"] = false;
  const auto payload = Operations::clipboard(map, info);
  const auto pasted = Operations::pasted(payload);
  if (!pasted || pasted->map != map || pasted->info != info || !payload.is_array() || payload[0] != map || payload[1] != info) {
    return 2;
  }

  auto shifted = Operations::shift(map, 1, 1);
  if (shifted.is_null() || shifted["events"][1]["x"] != 0 || shifted["events"][1]["y"] != 0 || shifted["events"][3]["x"] != 1 || shifted["events"][3]["y"] != 1 ||
      Operations::shift(shifted, -1, -1) != map || Operations::shift(map, -2, 3) != shifted || Operations::shift(map, std::numeric_limits<int>::min(), 1) != shifted) {
    return 3;
  }

  auto resized = Operations::edit(map, {{"width", 2}, {"height", 3}, {"events", nullptr}, {"data", nullptr}, {"displayName", "Changed"}});
  if (!Operations::valid(resized) || resized["displayName"] != "Changed" || resized["extension"] != 42 || !resized["events"][1].is_null() || resized["events"][3] != map["events"][3]) {
    return 4;
  }

  for (int i = 0; i < 36; i += 6) {
    if (shifted["data"][i] != map["data"][i + 5] || resized["data"][i] != map["data"][i] || resized["data"][i + 3] != map["data"][i + 4] || resized["data"][i + 4] != 0) {
      return 5;
    }
  }

  if (Operations::resize(Operations::resize(map, 10, 20), 3, 2) != map || !Operations::create(0, 1).is_null() || !Operations::resize(map, 257, 256).is_null()) {
    return 6;
  }

  auto bad = payload;
  bad[0]["data"][0] = std::numeric_limits<std::uint64_t>::max();
  if (Operations::pasted(bad) || Operations::pasted(map)) {
    return 7;
  }

  bad = payload;
  bad[0]["events"][1]["x"] = 3;
  if (Operations::pasted(bad)) {
    return 8;
  }

  bad = payload;
  bad[1]["name"] = false;
  if (Operations::pasted(bad) || !Operations::edit(map, {{"width", std::numeric_limits<std::uint64_t>::max()}}).is_null()) {
    return 9;
  }

  auto imported = rpgm::mapData::resizeMap(map, 270, 110);
  if (!rpgm::mapData::validMap(imported) || !Operations::resize(map, 270, 110).is_null() || !rpgm::mapData::resizeMap(map, 270, 256).is_null()) {
    return 10;
  }

  imported.erase("events");
  auto renamed = Operations::edit(imported, {{"displayName", "Imported"}});
  if (renamed.is_null() || renamed.contains("events") || renamed.at("data") != imported.at("data") || renamed.at("displayName") != "Imported") {
    return 11;
  }

  imported.at("data").back() = -1;
  if (!Operations::edit(imported, {{"displayName", "Invalid"}}).is_null() || !rpgm::mapData::shiftMap(imported, 1, 1).is_null()) {
    return 12;
  }

  return 0;
}
