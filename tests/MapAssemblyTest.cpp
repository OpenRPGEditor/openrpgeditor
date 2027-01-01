#include "Editor/Map/MapAssembly.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/EventCode.hpp"
#include "Database/JsonTransaction.hpp"
#include "Database/MapData.hpp"
#include "Database/MapMerge.hpp"
#include "Database/MapPlacement.hpp"
#include "Database/MergeEventSlots.hpp"
#include "Editor/Map/MapOperations.hpp"
#include "Editor/Map/MapSplit.hpp"
#include "Editor/Map/MapTreeDocument.hpp"
#include "Editor/Project/Project.hpp"
#include <magic_enum/magic_enum.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>
#include <memory>
#include <nlohmann/json.hpp>
#include <print>
#include <source_location>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {
using editor::Json;
using editor::MapAssembly;
using editor::MapOperations;
using editor::MapTreeDocument;
using editor::Project;
using rpgm::MapPlacement;

constexpr std::size_t REGION_PLANE = 5;
constexpr int MAX_REGION = 255;
constexpr int DEFAULT_DESTINATION = 42;

MapPlacement place(int mapId, int column, int row) {
  return {.mapId = mapId, .x = column, .y = row};
}

void require(bool condition, const std::source_location where = std::source_location::current()) {
  if (!condition) {
    std::println(stderr, "Map assembly failed at line {}", where.line());
    std::exit(EXIT_FAILURE);
  }
}

struct Fixture {
  Project project;
  MapTreeDocument tree;
  Json result;
  std::string error;
  std::vector<std::string> warnings;
  std::vector<MapAssembly::Source> sources;

  Fixture(std::initializer_list<Json> maps) {
    project.data = "assembly-test/data";
    project.documents = std::make_shared<rpgm::DatabaseDocuments>(project.data);
    const auto publish = [&](std::string_view file, const Json& value) {
      project.documents->publish(rpgm::files::dataFile(project.data, file), std::make_shared<rpgm::JsonTransaction>(value, value.dump()));
    };

    Json index = Json::array({nullptr});
    int id = 0;

    for (const auto& map : maps) {
      ++id;
      project.maps.push_back({.id = id, .name = std::to_string(id)});
      index.push_back(MapOperations::info(id, 0, id, std::to_string(id)));
      publish(rpgm::files::mapName(id), map);
    }

    publish(rpgm::files::MAP_INFOS, index);
    publish(rpgm::files::SYSTEM, {{"editMapId", 1}});
    require(tree.open(project));
  }

  bool compose(const std::vector<MapPlacement>& parts, int destination = DEFAULT_DESTINATION) {
    return MapAssembly::compose(tree, parts, destination, result, error, warnings, &sources);
  }
};

Json event(int id, int column, int row) {
  return {{"id", id}, {"name", "Gate"}, {"x", column}, {"y", row}, {"pages", Json::array()}, {"plugin", {{"tag", id}}}};
}

void modelMerge() {
  using Merge = rpgm::MapMerge;
  const auto first = MapOperations::create(2, 1);
  auto second = first;
  const auto lookup = [&](int id) {
    return id == 1 ? &first : &second;
  };

  const std::vector parts{place(2, 2, 0), place(1, 0, 0)};
  const auto merged = Merge::compose(parts, DEFAULT_DESTINATION, lookup);
  require(merged.error == Merge::Error::None && merged.map.at("width") == 4);
  require(merged.sources.size() == 2 && merged.sources.front().x == 2 && merged.sources.back().x == 0);

  second.at("encounterList") = Json::array({Json::object()});
  const auto invalid = Merge::compose(parts, DEFAULT_DESTINATION, lookup);
  require(invalid.error == Merge::Error::InvalidEncounters && invalid.mapId == 2);
  require(invalid.map.is_null() && invalid.sources.empty());
  require(Merge::compose(parts, 1, lookup).error == Merge::Error::InvalidDestination);
  require(Merge::compose(parts, DEFAULT_DESTINATION, {}).error == Merge::Error::InvalidSource);
}

void rejoinPieces() {
  auto original = MapOperations::create(6, 1);
  auto actor = event(1, 5, 0);
  const auto animation = magic_enum::enum_integer(EventCode::Show_Animation);
  const auto location = magic_enum::enum_integer(EventCode::Set_Event_Location);
  const auto commands = Json::array({Json{{"code", animation}, {"parameters", {2, 1, false}}, {"indent", 0}}, Json{{"code", location}, {"parameters", {2, 0, 1, 0, 2}}, {"indent", 0}}});
  actor.at("pages") = Json::array({Json{{"list", commands}}});
  original.at("events") = Json::array({nullptr, actor, event(2, 1, 0)});
  Fixture fixture{original};
  auto& tree = fixture.tree;
  const auto ids = tree.nextIds(2);
  require(ids.size() == 2);
  std::vector<Json> maps;
  std::shared_ptr<const rpgm::MapSplitLinks> origin;
  require(editor::MapSplit::compose(original, 1, {{.x = 3, .width = 3, .height = 1}, {.width = 3, .height = 1}}, ids, maps, fixture.error, fixture.warnings, 0, &origin));
  require(origin && !fixture.warnings.empty());
  require(tree.insertBatch(
      1, {{.id = ids.front(), .info = {{"name", "East"}}, .map = maps.front(), .origin = origin}, {.id = ids.back(), .info = {{"name", "West"}}, .map = maps.back(), .origin = origin}}));
  require(tree.undo() && !tree.splitOrigin(ids.front()));
  require(tree.redo() && tree.splitOrigin(ids.front()) == origin);
  auto east = place(ids.front(), 0, 0);
  auto west = place(ids.back(), 3, 0);
  west.eventSlots.emplace(2, 9);
  require(fixture.compose({east, west}) && fixture.warnings.empty());
  const auto& list = fixture.result.at("events").at(1).at("pages").at(0).at("list");
  require(list.front().at("parameters").front() == 9);
  require(list.back().at("parameters") == Json::array({9, 0, 4, 0, 2}));

  // A different map using the same slot must never acquire the target.
  auto unrelated = place(1, 3, 0);
  unrelated.eventSlots.emplace(2, 9);
  require(fixture.compose({east, unrelated}) && !fixture.warnings.empty());
  const auto& unresolved = fixture.result.at("events").at(1).at("pages").at(0).at("list");
  require(unresolved.front().at("parameters").front() != 9 && unresolved.back().at("parameters").at(2) == 1);

  auto edited = maps.front();
  auto& source = edited.at("events").at(1);
  source.at("name") = "Guard";
  require(tree.edit(ids.front(), Json::object(), edited) && tree.splitOrigin(ids.front()) == origin);

  auto& pages = source.at("pages");
  pages.push_back(Json{{"list", Json::array({commands.back()})}});
  pages.front().at("list").erase(1);
  require(tree.edit(ids.front(), Json::object(), edited));
  const auto moved = tree.splitOrigin(ids.front());
  require(moved && moved != origin && tree.splitOrigin(ids.back()) == moved);
  require(fixture.compose({east, west}) && fixture.warnings.empty());
  const auto& relocated = fixture.result.at("events").at(1).at("pages").back().at("list").front();
  require(relocated.at("parameters") == Json::array({9, 0, 4, 0, 2}));
  require(tree.undo() && tree.splitOrigin(ids.front()) == origin && tree.splitOrigin(ids.back()) == origin);
  require(tree.redo() && tree.splitOrigin(ids.front()) == moved && tree.splitOrigin(ids.back()) == moved);

  pages.back().at("list").push_back(commands.back());
  require(tree.edit(ids.front(), Json::object(), edited) && !tree.splitOrigin(ids.front()));
  require(tree.undo() && tree.splitOrigin(ids.front()) == moved);
  require(tree.undo() && tree.splitOrigin(ids.front()) == origin);
  require(tree.undo() && tree.splitOrigin(ids.front()) == origin);

  auto changed = maps.front();
  changed.at("events").at(1).at("pages").front().at("list").clear();
  require(tree.edit(ids.front(), Json::object(), changed) && !tree.splitOrigin(ids.front()));
  require(tree.undo() && tree.splitOrigin(ids.front()) == origin);
}

void planesAndEvents() {
  auto square = MapOperations::create(2, 2);
  auto row = MapOperations::create(3, 1);

  for (std::size_t index = 0; index < square.at("data").size(); ++index) {
    square.at("data").at(index) = 1 + index;
  }

  for (std::size_t index = 0; index < row.at("data").size(); ++index) {
    row.at("data").at(index) = 100 + index;
  }

  square.at("data").at(16) = -2147483645;
  row.at("data").at(14) = 1073741829;
  auto& events = square.at("events").get_ref<Json::array_t&>();
  events.resize(9);
  events.at(3) = event(3, 1, 0);
  events.at(8) = event(8, 0, 1);
  row.at("events") = Json::array({nullptr, nullptr, nullptr, event(3, 2, 0)});
  square.at("note") = "Base";
  square.emplace("plugin", Json{{"nested", Json::array({1, 2, 3})}});
  row.at("encounterStep") = 18;

  Fixture fixture{square, row};
  require(fixture.compose({place(1, 4, -3), place(2, 1, -2)}));
  const auto& map = fixture.result;
  require(fixture.error.empty() && !fixture.warnings.empty() && MapOperations::valid(map));
  require(map.at("width") == 5 && map.at("height") == 2 && map.at("plugin") == square.at("plugin") && map.at("note") == "Base" && map.at("encounterStep") == 30);

  for (std::size_t plane = 0; plane <= REGION_PLANE; ++plane) {
    for (std::size_t index = 0; index < 3; ++index) {
      require(map.at("data").at((10 * plane) + index) == 0);
      require(map.at("data").at((10 * plane) + index + 5) == row.at("data").at((3 * plane) + index));
    }

    for (std::size_t index = 0; index < 4; ++index) {
      require(map.at("data").at((10 * plane) + 3 + (index % 2) + (5 * (index / 2))) == square.at("data").at((4 * plane) + index));
    }
  }

  const auto& merged = map.at("events");
  require(merged.size() == 4 && merged.at(0).is_null());
  require(merged.at(1).at("id") == 1 && merged.at(1).at("x") == 4 && merged.at(1).at("y") == 0 && merged.at(1).at("plugin") == square.at("events").at(3).at("plugin"));
  require(merged.at(2).at("id") == 2 && merged.at(2).at("x") == 3 && merged.at(2).at("y") == 1);
  require(merged.at(3).at("id") == 3 && merged.at(3).at("x") == 2 && merged.at(3).at("y") == 1);
  require(fixture.sources.size() == 2 && fixture.sources.at(0).x == 3 && fixture.sources.at(0).y == 0 && fixture.sources.at(1).x == 0 && fixture.sources.at(1).y == 1);
  require(fixture.sources.at(0).eventIds == std::unordered_map<int, int>{{3, 1}, {8, 2}} && fixture.sources.at(1).eventIds == std::unordered_map<int, int>{{3, 3}});

  const auto* first = fixture.tree.map(1);
  const auto* second = fixture.tree.map(2);
  require(!fixture.tree.isModified() && first != nullptr && second != nullptr && *first == square && *second == row);
}

Json rule(int troop, std::vector<int> regions = {}) {
  return {{"troopId", troop}, {"weight", 4}, {"regionSet", std::move(regions)}, {"plugin", "field"}};
}

Json strip(const std::vector<int>& regions, Json encounters = Json::array()) {
  auto map = MapOperations::create(static_cast<int>(regions.size()), 1);

  for (std::size_t index = 0; index < regions.size(); ++index) {
    map.at("data").at((REGION_PLANE * regions.size()) + index) = regions.at(index);
  }

  map.at("encounterList") = std::move(encounters);
  return map;
}

std::vector<int> troops(const Json& map, int region) {
  std::vector<int> result;

  for (const auto& row : map.at("encounterList")) {
    require(row.at("weight") == 4 && row.at("plugin") == "field");
    const auto& ids = row.at("regionSet");

    if (ids.empty() || std::ranges::contains(ids, Json(region))) {
      result.push_back(row.at("troopId").get<int>());
    }
  }

  return result;
}

void sharedEncounters() {
  const auto original = Json::array({rule(42), rule(17, {3, 7})});
  const Json reordered = {{"weight", 4}, {"plugin", "field"}, {"regionSet", Json::array()}, {"troopId", 42}};
  for (const auto& other : {Json::array({reordered, rule(17, {3, 7})}), Json::array({rule(42), rule(17, {7, 3})})}) {
    Fixture fixture{strip({3}, original), strip({7}, other)};
    require(fixture.compose({place(1, 0, 0), place(2, 1, 0)}));
    require(troops(fixture.result, 9) == std::vector{42});
    require(fixture.result.at("encounterList") == original);
  }

  // Reordering troops changes which troop a given random roll selects.
  Fixture reversed{strip({3}, original), strip({7}, Json::array({rule(17, {3, 7}), rule(42)}))};
  require(reversed.compose({place(1, 0, 0), place(2, 1, 0)}));
  require(troops(reversed.result, 3) == std::vector{42, 17});
  require(troops(reversed.result, 7) == std::vector{17, 42});
}

void regions() {
  const auto base = strip({0, 7}, Json::array({rule(11), rule(12, {7})}));
  const auto conflict = strip({0, 7, 1}, Json::array({rule(21, {7}), rule(22, {1}), rule(23, {3})}));
  const auto equivalent = strip({7}, Json::array({rule(21, {7})}));

  Fixture fixture{base, conflict, equivalent, strip({2}), strip({7})};
  require(fixture.compose({place(1, 0, 0), place(2, 2, 0), place(3, 5, 0), place(4, 6, 0), place(5, 7, 0)}));
  require(!fixture.warnings.empty() && fixture.sources.at(0).regionIds.empty() && fixture.sources.at(1).regionIds.size() == 1);
  // Both painted and explicitly referenced IDs are reserved before making
  // assignments. Equivalent pools share one assignment, even on later maps.
  require(fixture.sources.at(1).regionIds == std::unordered_map<int, int>{{7, 4}} && fixture.sources.at(2).regionIds == fixture.sources.at(1).regionIds &&
          fixture.sources.at(4).regionIds == std::unordered_map<int, int>{{7, 5}});
  constexpr std::array expected{0, 7, 0, 4, 1, 4, 2, 5};

  for (std::size_t index = 0; index < expected.size(); ++index) {
    require(fixture.result.at("data").at((REGION_PLANE * expected.size()) + index) == expected.at(index));
  }

  require(troops(fixture.result, 0) == std::vector{11} && troops(fixture.result, 7) == std::vector{11, 12});
  require(troops(fixture.result, 1) == std::vector{22} && troops(fixture.result, 3) == std::vector{23} && troops(fixture.result, 4) == std::vector{21});
  require(troops(fixture.result, 2).empty() && troops(fixture.result, 5).empty());
  require(fixture.result.at("events") == Json::array({nullptr}));

  const auto global = Json::array({rule(42)});
  Fixture gaps{strip({1}, global), strip({2}, global), strip({0}, global)};
  require(gaps.compose({place(1, 0, 0), place(2, 1, 0)}) && gaps.result.at("encounterList") == global && gaps.warnings.empty());
  require(gaps.compose({place(1, 0, 0), place(2, 2, 0)}) && troops(gaps.result, 0).empty() && troops(gaps.result, 1) == std::vector{42} && troops(gaps.result, 2) == std::vector{42});
  require(gaps.compose({place(1, 0, 0), place(3, 2, 0)}) && troops(gaps.result, 0) == std::vector{42} && !gaps.warnings.empty());

  std::vector<int> all;

  for (int region = 1; region <= MAX_REGION; ++region) {
    all.push_back(region);
  }

  Fixture full{strip(all), equivalent};
  require(full.compose({place(1, 0, 0), place(2, MAX_REGION, 0)}) && !full.warnings.empty() && full.sources.at(1).regionIds.empty() && troops(full.result, 7).empty());
}

void regionDefinitions() {
  const Json encounters = Json::array({rule(12), rule(14, {7, 9})});
  const auto map = strip({7}, encounters);
  Fixture fixture{map, map, map, map};
  MapAssembly::MapRegions definitions;
  definitions[1][7].name = "Forest";
  definitions[2][7].color = 0x112233;
  definitions[3][7].color = 0x445566;
  definitions[4][7] = {.name = "Stream", .color = 0x445566};
  definitions[4][1].name = "Unpainted";
  const std::vector parts{place(1, 0, 0), place(2, 1, 0), place(3, 2, 0), place(4, 3, 0)};
  require(MapAssembly::compose(fixture.tree, parts, DEFAULT_DESTINATION, fixture.result, fixture.error, fixture.warnings, &fixture.sources, definitions));
  require(fixture.sources.front().regionIds.empty() && fixture.sources.at(1).regionIds.empty());
  require(fixture.sources.at(2).regionIds.at(7) == 2 && fixture.sources.at(3).regionIds.at(7) == 2);
  const auto& rules = fixture.result.at("encounterList");
  require(rules.size() == 2 && rules.front() == encounters.front() && rules.back() == rule(14, {7, 9, 2}));
  require(troops(fixture.result, 7) == troops(fixture.result, 2) && troops(fixture.result, 1) == std::vector{12});

  // Without editor extensions the original shared rules need no translation.
  require(fixture.compose(parts) && fixture.result.at("encounterList") == encounters && fixture.warnings.empty());
}

void destinationChecks() {
  const auto command = [](int code, const Json& parameters) -> Json {
    return {{"code", code}, {"indent", 0}, {"parameters", parameters}};
  };

  const auto list = Json::array({
      command(122, {4, 4, 0, 3, 7, 0, 0}),
      command(111, {1, 4, 0, 40, 0}),
      command(285, {5, 6, 0, 0, 0}),
      command(111, {1, 5, 0, 1, 5}),
      command(285, {6, 1, 0, 0, 0}),
      command(111, {1, 6, 0, 1, 0}),
  });
  auto gate = event(3, 0, 0);
  gate.at("pages").push_back({{"list", list}});
  auto second = strip({7}, Json::array({rule(2)}));
  second.at("events") = Json::array({nullptr, nullptr, nullptr, gate});

  Fixture fixture{strip({7}, Json::array({rule(1)})), second};
  require(fixture.compose({place(1, 0, 0), place(2, 1, 0)}, 40));
  const auto& map = fixture.result;
  const auto& merged = map.at("events").at(1);
  const auto& commands = merged.at("pages").at(0).at("list");
  require(commands.at(1).at("parameters").at(3) != 40);
  require(map.at("data").at(11) == 1 && commands.at(3).at("parameters").at(3) != 1);
  require(merged.at("id") == 1 && commands.at(5).at("parameters").at(3) != 1);
}

void largeDestination() {
  auto first = strip({0});
  const Json transfer{{"code", magic_enum::enum_integer(EventCode::Transfer_Player)}, {"indent", 0}, {"parameters", Json::array({0, 2, 0, 0, 2, 0})}};
  auto gate = event(1, 0, 0);
  gate.at("pages").push_back({{"list", Json::array({transfer})}});
  first.at("events") = Json::array({nullptr, gate});

  Fixture fixture{first, strip({0})};
  require(fixture.compose({place(1, 0, 0), place(2, 1, 0)}, 1000));
  const auto& command = fixture.result.at("events").at(1).at("pages").at(0).at("list").at(0);
  require(command.at("parameters") == Json::array({0, 1000, 1, 0, 2, 0}));
}

void warningSource() {
  auto gate = event(3, 0, 0);
  const Json animation{{"code", magic_enum::enum_integer(EventCode::Show_Animation)}, {"indent", 0}, {"parameters", Json::array({1, 1, false})}};
  gate.at("pages").push_back({{"list", Json::array({animation})}});
  auto east = strip({0});
  east.at("events") = Json::array({nullptr, nullptr, nullptr, gate});
  Fixture fixture{strip({0}), east};
  auto right = place(2, 1, 0);
  const auto check = [&](int slot) {
    require(fixture.compose({place(1, 0, 0), right}));
    const auto& merged = fixture.result.at("events").at(slot);
    require(merged.at("id") == slot && merged.at("x") == 1);
    require(fixture.warnings.size() == 1);
    require(fixture.warnings.front().contains("Map 2, event 3, page 1, step 1."));
  };

  check(1);
  right.eventSlots = {{3, 7}};
  check(7);
}

void customSlots() {
  const auto animation = [](int target) -> Json {
    return {{"code", magic_enum::enum_integer(EventCode::Show_Animation)}, {"indent", 0}, {"parameters", Json::array({target, 7, false})}};
  };

  auto gate = event(1, 0, 0);
  gate.at("pages").push_back({{"list", Json::array({animation(3), animation(42), animation(2), animation(41), animation(0), animation(-1)})}});
  auto west = strip({0});
  auto east = strip({0});
  west.at("events") = Json::array({nullptr, gate, nullptr, event(3, 0, 0)});
  east.at("events") = Json::array({nullptr, nullptr, nullptr, event(3, 0, 0)});
  Fixture fixture{west, east};
  auto left = place(1, 0, 0);
  auto right = place(2, 1, 0);
  left.eventSlots = {{3, 42}};
  right.eventSlots = {{3, 1}};
  require(fixture.compose({left, right}));
  const auto& events = fixture.result.at("events");
  require(events.size() == 43 && events.at(0).is_null() && events.at(3).is_null() && events.at(41).is_null());
  require(events.at(1).at("x") == 1 && events.at(2).at("x") == 0 && events.at(42).at("id") == 42);
  const auto& commands = events.at(2).at("pages").at(0).at("list");
  require(commands == Json::array({animation(42), animation(43), animation(43), animation(41), animation(0), animation(-1)}) && !fixture.warnings.empty());

  // Without automatic assignments even the lowest destination can be a gap.
  left.eventSlots = {{1, 8}, {3, 42}};
  right.eventSlots = {{3, 2}};
  require(fixture.compose({left, right}));
  const auto& manual = fixture.result.at("events").at(8).at("pages").front().at("list");
  require(manual == Json::array({animation(42), animation(43), animation(43), animation(41), animation(0), animation(-1)}));

  left.eventSlots = {{1, 3}, {3, 1}};
  right.eventSlots.clear();
  require(fixture.compose({left, right}));
  require(fixture.sources.front().denseEventCount == 3 && fixture.sources.back().eventIds.at(3) == 2);
  require(fixture.result.at("events").at(3).at("pages").at(0).at("list").at(0) == animation(1));

  const auto before = fixture.result;
  const auto invalid = [&](int original, int target) {
    right.eventSlots = {{original, target}};
    require(!fixture.compose({left, right}) && !fixture.error.empty());
    require(fixture.result == before && !fixture.tree.isModified());
  };

  invalid(3, 1);
  invalid(3, 0);
  invalid(3, -1);
  invalid(3, rpgm::MergeEventSlots::MAX_MANUAL_SLOT + 1);
  invalid(0, 2);
  invalid(2, 2);
  invalid(4, 2);
  left.eventSlots = {{1, 3}, {3, 3}};
  invalid(3, 2);
}

void importedDimensions() {
  const auto half = MapOperations::create(135, 110);
  Fixture fixture{half, half};
  require(fixture.compose({place(1, -135, 0), place(2, 0, 0)}));
  require(fixture.result.at("width") == 270 && fixture.result.at("height") == 110);

  const auto tall = MapOperations::create(110, 135);
  Fixture portrait{tall, tall};
  require(portrait.compose({place(1, 0, 0), place(2, 0, 135)}));
  require(portrait.result.at("width") == 110 && portrait.result.at("height") == 270);

  Fixture boundary{strip({1}), strip({2})};
  require(boundary.compose({place(1, 0, 0), place(2, 511, 127)}));
  const auto previous = boundary.result;
  require(!boundary.compose({place(1, 0, 0), place(2, 512, 127)}) && boundary.result == previous);
}

void boundaries() {
  auto invalidEvent = strip({1});
  invalidEvent.at("events") = Json::array({nullptr, nullptr, event(7, 0, 0)});
  auto invalidEncounter = strip({1}, Json::array({rule(2)}));
  invalidEncounter.at("encounterList").at(0).at("regionSet") = "all";

  Fixture fixture{strip({0, 0}), strip({1, 2, 3}), MapOperations::create(1, 1, 2), invalidEvent, invalidEncounter};
  constexpr int minimum = std::numeric_limits<int>::min();
  constexpr int maximum = std::numeric_limits<int>::max();
  require(fixture.compose({place(1, minimum, maximum), place(2, minimum + 2, maximum)}) && fixture.result.at("width") == 5 && fixture.sources.at(1).x == 2);
  require(fixture.compose({place(1, -3, 0), place(2, 250, 0)}) && fixture.result.at("width") == rpgm::mapData::STANDARD_SIDE);

  const auto before = fixture.result;
  fixture.warnings = {"preserve"};
  const auto fails = [&](const std::vector<MapPlacement>& positions, int destination = DEFAULT_DESTINATION) {
    require(!fixture.compose(positions, destination) && !fixture.error.empty());
    require(fixture.result == before && fixture.warnings == std::vector<std::string>{"preserve"} && fixture.sources.size() == 2 && fixture.sources.at(1).x == 253 && !fixture.tree.isModified());
  };

  fails({});
  fails({place(1, 0, 0)});
  fails({place(1, 0, 0), place(1, 2, 0)});
  fails({place(1, 0, 0), place(2, 1, 0)});
  fails({place(1, minimum, 0), place(2, maximum, 0)});
  fails({place(1, 0, 0), place(2, rpgm::mapData::MAX_CELLS, 0)});
  fails({place(1, 0, 0), place(2, 0, rpgm::mapData::MAX_CELLS)});

  for (const int id : {3, 4, 5, 6}) {
    fails({place(1, 0, 0), place(id, 2, 0)});
  }

  for (const int destination : {-1, 0, 1, 3}) {
    fails({place(1, 0, 0), place(2, 2, 0)}, destination);
  }

  require(fixture.compose({place(1, 0, 0), place(2, 2, 0)}) && fixture.error.empty() && fixture.warnings.empty());
}
} // namespace

int main() {
  modelMerge();
  rejoinPieces();
  planesAndEvents();
  sharedEncounters();
  regions();
  regionDefinitions();
  destinationChecks();
  largeDestination();
  warningSource();
  customSlots();
  importedDimensions();
  boundaries();
  return 0;
}
