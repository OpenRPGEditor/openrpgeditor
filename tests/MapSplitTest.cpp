#include "Editor/Map/MapSplit.hpp"
#include "Database/EventCode.hpp"
#include "Editor/Map/MapOperations.hpp"

#include <cstddef>
#include <cstdio>
#include <limits>
#include <nlohmann/json.hpp>
#include <print>
#include <source_location>
#include <string>
#include <vector>

namespace {
using editor::MapOperations;
using editor::MapSplit;
using Json = MapSplit::Json;

Json command(EventCode code, const Json& params) {
  return {{"code", static_cast<int>(code)}, {"parameters", params}, {"indent", 0}};
}

Json unit(int id, int column, const Json& list) {
  return {{"id", id}, {"x", column}, {"y", 1}, {"pages", Json::array({{{"list", list}}})}};
}
} // namespace

int main() {
  bool passed = true;

  const auto check = [&passed](bool condition, std::source_location where = std::source_location::current()) {
    if (!condition) {
      std::println(stderr, "Map split failed at line {}", where.line());
      passed = false;
    }
  };

  auto source = MapOperations::create(5, 3);
  source.emplace("plugin", Json{{"setting", 42}});
  auto& data = source.at("data");
  for (std::size_t index = 0; index < data.size(); ++index) {
    data.at(index) = index;
  }

  const auto commands = Json::array({
      command(EventCode::Transfer_Player, {0, 7, 1, 1, 2, 0, "retain"}),
      command(EventCode::Set_Vehicle_Location, {1, 0, 7, 4, 2}),
      command(EventCode::Set_Event_Location, {0, 0, 4, 1, 2}),
      command(EventCode::Transfer_Player, {0, 9, 1, 2, 4, 0}),
      command(EventCode::Transfer_Player, {1, 7, 1, 2, 4, 0}),
      command(EventCode::Transfer_Player, {0, 7, 2, 1, 4, 0}),
      command(EventCode::Show_Animation, {2, 1, false}),
      command(EventCode::Script, {"custom()"}),
  });
  auto& events = source.at("events").get_ref<Json::array_t&>();
  events.resize(9);
  events.at(2) = unit(2, 1, Json::array());
  events.at(4) = unit(4, 2, Json::array());
  events.at(8) = unit(8, 3, commands);
  const auto before = source;
  const MapSplit::Rect left{.x = 0, .y = 1, .width = 2, .height = 2};
  const MapSplit::Rect right{.x = 3, .y = 1, .width = 2, .height = 2};
  std::vector<Json> maps;
  std::string error;
  std::vector<std::string> warnings;
  if (!MapSplit::compose(source, 7, {right, left}, {12, 11}, maps, error, warnings) || maps.size() != 2) {
    std::println(stderr, "Unexpected split failure {}", error);
    return 1;
  }

  check(source == before && warnings.size() == 3 && error.empty());
  check(MapOperations::valid(maps.front()) && MapOperations::valid(maps.back()));
  check(maps.front().at("plugin") == source.at("plugin"));
  for (std::size_t layer = 0; layer < 6; ++layer) {
    for (std::size_t tile = 0; tile < 4; ++tile) {
      const auto original = (layer * 15) + 5 + ((tile / 2) * 5) + (tile % 2);
      const auto local = (layer * 4) + tile;
      check(maps.front().at("data").at(local) == data.at(original + 3));
      check(maps.back().at("data").at(local) == data.at(original));
    }
  }

  const auto& slots = maps.front().at("events");
  check(slots.size() == 9 && slots.at(2).is_null() && slots.at(4).is_null() && maps.back().at("events").size() == 3);
  check(slots.at(8).at("x") == 0 && slots.at(8).at("y") == 0 && slots.at(8).at("id") == 8);
  const auto& list = slots.at(8).at("pages").at(0).at("list");
  check(list.at(0) == command(EventCode::Transfer_Player, {0, 11, 1, 0, 2, 0, "retain"}));
  check(list.at(1) == command(EventCode::Set_Vehicle_Location, {1, 0, 12, 1, 1}));
  check(list.at(2) == command(EventCode::Set_Event_Location, {0, 0, 1, 0, 2}));
  for (std::size_t step = 3; step < commands.size(); ++step) {
    check(list.at(step) == commands.at(step));
  }

  const auto saved = maps;
  const auto notices = warnings;
  const auto reject = [&](const MapSplit::Rect& other, const std::vector<int>& ids) {
    check(!MapSplit::compose(source, 7, {left, other}, ids, maps, error, warnings));
    check(!error.empty() && maps == saved && warnings == notices);
  };
  reject(left, {11, 12});
  reject(right, {7, 12});
  reject(right, {11, 11});
  reject(right, {11});
  reject({.x = 3, .width = std::numeric_limits<int>::max(), .height = 2}, {11, 12});
  return passed ? 0 : 1;
}
