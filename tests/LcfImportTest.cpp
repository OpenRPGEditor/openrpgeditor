#include "Editor/Project/Import/LcfImport.hpp"

#include "Database/EventCode.hpp"

#include <cstdio>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <print>
#include <utility>

#define CHECK(condition)                                                                                                                                                                               \
  if (const bool passed = static_cast<bool>(condition); !passed) {                                                                                                                                     \
    std::println(stderr, "{} failed at line {} ({})", __FILE__, __LINE__, #condition);                                                                                                                 \
    return false;                                                                                                                                                                                      \
  }

namespace {
using editor::LcfImport;
using Json = LcfImport::Json;
using Mode = LcfImport::Mode;
using Request = LcfImport::Request;

Json command(int code, Json args = Json::array(), int indent = 0) {
  return {{"code", code}, {"indent", indent}, {"parameters", std::move(args)}};
}

Json page(Json list) {
  return {
      {"list", std::move(list)},
      {"image", {{"characterName", "Hero"}, {"pattern", 3}}},
      {"moveRoute", {{"list", Json::array({command(27, {3}), command(41, {"Hero", 0}), command(44, Json::array({{{"name", "Bell"}}})), command(0)})}}},
      {"conditions", {{"switch1Valid", true}, {"switch1Id", 3}, {"switch2Valid", false}, {"switch2Id", 3}, {"variableValid", true}, {"variableId", 7}, {"actorValid", true}, {"actorId", 9}}},
  };
}

Json mappings() {
  return {
      {"switch_mapping", Json::array({{3, 8}, {4, 9}})}, {"variable_mapping", Json::array({{7, 11}})},     {"common_mapping", Json::array({{2, 5}})}, {"actor_mapping", Json::array({{9, 12}})},
      {"state_mapping", Json::array({{6, 15}})},         {"characterName_mapping", {{"Hero", "People1"}}}, {"sound_mapping", {{"Bell", "Chime"}}},    {"image_mapping", {{"Sky", "Clouds"}}},
  };
}

Json destination() {
  const Json old = {{"id", 2}, {"name", "Door"}, {"x", 0}, {"y", 2}, {"pages", Json::array({{{"list", Json::array({command(108, {"existing"}), command(0)})}, {"plugin", true}}})}};
  return {{"width", 8}, {"height", 6}, {"events", Json::array({nullptr, nullptr, old})}, {"tilesetId", 3}, {"data", {1, 2, 3}}};
}

bool checkEvents() {
  const auto commands = Json::array({
      command(101, {"", 0, 0, 2}),
      command(401, {"Hi"}),
      command(121, {3, 4, 0}),
      command(122, {7, 7, 0, 1, 7}),
      command(117, {2}),
      command(313, {0, 9, 0, 6}),
      command(201, {0, 14, 1, 2, 0, 0}),
      command(203, {10, 2, 4, 0, 0}),
      command(212, {4, 1, false}),
      command(231, {3, "Sky"}),
      command(250, Json::array({{{"name", "Bell"}}})),
  });
  Json source = Json::array({
      {{"id", 10}, {"name", "First"}, {"x", "1"}, {"y", "0"}, {"pages", Json::array({page(commands)})}},
      {{"id", 4}, {"name", "Other"}, {"x", "4"}, {"y", "5"}, {"pages", Json::array({page(Json::array())})}},
  });
  const auto original = source;
  const auto target = destination();
  Request request{.mode = Mode::MapEvents, .mz = true, .sourceMap = 14, .sourceId = 10, .targetMap = 1};
  const auto change = LcfImport::prepare(request, source, target, mappings());
  CHECK(change && change.id == 1 && change.warnings.empty() && change.before == target.at("events"));
  CHECK(source == original && target == destination() && change.after.size() == 4 && change.after.at(0).is_null() && change.after.at(2) == target.at("events").at(2));
  CHECK(change.after.at(1).at("id") == 1 && change.after.at(1).at("x") == 1 && change.after.at(3).at("id") == 3 && change.after.at(3).at("y") == 5);
  const auto& first = change.after.at(1).at("pages").at(0);
  CHECK(first.at("image").at("characterName") == "People1" && first.at("image").at("pattern") == 1);
  const auto& route = first.at("moveRoute").at("list");
  CHECK(route.size() == 4 && route.at(0).at("parameters").at(0) == 8 && route.at(1).at("parameters").at(0) == "People1" && route.at(2).at("parameters").at(0).at("name") == "Chime");
  const auto& conditions = first.at("conditions");
  CHECK(conditions.at("switch1Id") == 8 && conditions.at("switch2Id") == 3 && conditions.at("variableId") == 11 && conditions.at("actorId") == 12);
  const auto& list = first.at("list");
  CHECK(list.size() == commands.size() + 1 && list.back() == command(0) && list.at(0).at("parameters").size() == 5 && list.at(1) == commands.at(1));
  CHECK(list.at(2) == command(121, {8, 9, 0}) && list.at(3) == command(122, {11, 11, 0, 1, 11}) && list.at(4) == command(117, {5}) && list.at(5) == command(313, {0, 12, 0, 15}));
  CHECK(list.at(6).at("parameters").at(1) == 1 && list.at(7) == command(203, {1, 2, 3, 0, 0}) && list.at(8).at("parameters").at(0) == 3);
  CHECK(list.at(9).at("parameters").at(1) == "Clouds" && list.at(10).at("parameters").at(0).at("name") == "Chime");
  request.mode = Mode::Event;
  request.mz = false;
  const auto single = LcfImport::prepare(request, source, target, mappings());
  CHECK(single && single.after.size() == 3 && !single.warnings.empty());
  const auto& one = single.after.at(1).at("pages").at(0).at("list");
  CHECK(one.at(0).at("parameters").size() == 4 && one.at(7).at("code") == 108 && one.at(8).at("code") == 108);
  request.mode = Mode::MapEvents;
  source.at(1).at("x") = "8";
  const auto failed = LcfImport::prepare(request, source, target, mappings());
  CHECK(!failed && !failed.error.empty() && failed.after.is_null() && target == destination());
  source.at(1).at("x") = "1";
  source.at(1).at("y") = "0";
  const auto overlap = LcfImport::prepare(request, source, target, mappings());
  CHECK(overlap && !overlap.warnings.empty());
  source.at(1).at("id") = 10;
  CHECK(!LcfImport::prepare(request, source, target, mappings()));
  return true;
}

bool checkPages() {
  const auto source = Json::array({{{"id", 5}, {"pages", Json::array({page(Json::array({command(212, {5, 2, true}), command(0)}))})}}});
  Request request{.mode = Mode::Page, .sourceMap = 4, .sourceId = 5, .targetMap = 1, .targetId = 2};
  const auto target = destination();
  const auto append = LcfImport::prepare(request, source, target, mappings());
  CHECK(append && append.after.at(2).at("pages").size() == 2 && append.after.at(2).at("pages").at(0) == target.at("events").at(2).at("pages").at(0));
  CHECK(append.after.at(2).at("pages").at(1).at("list").at(0) == command(212, {2, 2, true}));
  request.mode = Mode::Commands;
  const auto commands = LcfImport::prepare(request, source, target, mappings());
  CHECK(commands && commands.after.at(2).at("pages").size() == 1);
  const auto& result = commands.after.at(2).at("pages").at(0);
  CHECK(result.at("plugin") == true && result.at("list") == Json::array({command(108, {"existing"}), command(212, {2, 2, true}), command(0)}));
  request.targetPage = 1;
  CHECK(!LcfImport::prepare(request, source, target, mappings()));
  request.targetPage = 0;
  request.sourcePage = -1;
  CHECK(!LcfImport::prepare(request, source, target, mappings()));
  return true;
}

bool checkCharacterTargets() {
  const Request request{.mode = Mode::Page, .sourceMap = 4, .sourceId = 5, .targetMap = 1, .targetId = 2};
  const auto animation = [](const Json& target) {
    return command(magic_enum::enum_integer(EventCode::Show_Animation), {target, 2, true});
  };

  const auto overflow = animation(std::numeric_limits<Json::number_unsigned_t>::max());
  const auto end = command(magic_enum::enum_integer(EventCode::Event_Dummy));
  const auto list = Json::array({animation(-1), animation(0), animation("5"), overflow, end});
  const auto source = Json::array({{{"id", request.sourceId}, {"pages", Json::array({page(list)})}}});
  const auto change = LcfImport::prepare(request, source, destination(), mappings());
  CHECK(change);

  const auto note = command(magic_enum::enum_integer(EventCode::Comment), {"LCF " + overflow.dump()});
  const auto& result = change.after.at(request.targetId).at("pages").back().at("list");
  CHECK(result == Json::array({animation(-1), animation(0), animation(request.targetId), note, end}));
  return true;
}

bool checkCommon() {
  const auto target = Json::array({nullptr, {{"id", 1}, {"name", "Old"}, {"plugin", 42}, {"list", Json::array({command(0)})}}});
  Json source = {
      {"id", 7},
      {"name", "Sun"},
      {"switch_flag", "T"},
      {"switch_id", "3"},
      {"trigger", "4"},
      {
          "event_commands",
          Json::array({
              command(117, {7}),
              command(108, {"LCF ConditionalBranch"}),
              command(121, {3, 3, 0}, 1),
              command(411),
              command(230, {60}, 1),
              command(412),
              command(121, {3, 6, 0}),
              command(355, {"unknown()"}),
          }),
      },
  };
  const Request request{.mode = Mode::Common, .sourceId = 7, .targetId = 1};
  const auto update = LcfImport::prepare(request, source, target, mappings());
  CHECK(update && !update.warnings.empty() && update.before == target.at(1));
  CHECK(update.after.at("id") == 1 && update.after.at("name") == "Sun" && update.after.at("trigger") == 2 && update.after.at("switchId") == 8 && update.after.at("plugin") == 42);
  const auto& list = update.after.at("list");
  CHECK(list.at(0) == command(117, {1}) && list.size() == 9 && list.back() == command(0));
  for (std::size_t index = 1; index + 1 < list.size(); ++index) {
    CHECK(list.at(index).at("code") == 108 && list.at(index).at("indent") == 0);
  }

  source.at("switch_flag") = "F";
  source.at("event_commands") = Json::array({command(112), command(230, {6}, 1), command(413)});
  const auto manual = LcfImport::prepare(request, source, target, mappings());
  CHECK(manual && manual.after.at("trigger") == 0 && manual.after.at("list").at(1).at("code") == 230 && !manual.warnings.empty());
  source.at("event_commands") = Json::array({command(112)});
  CHECK(!LcfImport::prepare(request, source, target, mappings()));
  source.at("name") = false;
  CHECK(!LcfImport::prepare(request, source, target, mappings()));
  return true;
}
} // namespace

int main() {
  return checkEvents() && checkPages() && checkCharacterTargets() && checkCommon() ? 0 : 1;
}
