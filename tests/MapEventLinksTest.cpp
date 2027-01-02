#include "Database/EditStamp.hpp"
#include "Database/Enums.hpp"
#include "Database/EventCode.hpp"
#include "Database/Globals.hpp"
#include "Editor/Map/MapAssembly.hpp"
#include <magic_enum/magic_enum.hpp>

#include <cstdint>
#include <cstdlib>
#include <limits>
#include <nlohmann/json.hpp>
#include <print>
#include <source_location>
#include <string>
#include <vector>

namespace {
using editor::MapAssembly;
using Json = MapAssembly::Json;

void require(bool condition, std::source_location where = std::source_location::current()) {
  if (!condition) {
    std::println(stderr, "Map event link test failed at line {}", where.line());
    std::exit(EXIT_FAILURE);
  }
}

Json command(int code, const Json& params, int indent = 0) {
  return {{"code", code}, {"indent", indent}, {"parameters", params}, {"plugin", {{"id", 1}, {"mapId", 7}}}};
}

Json event(const Json& list) {
  return {{"id", 2}, {"x", 10}, {"y", 5}, {"name", "Event 1"}, {"note", "transfer 7,0,0"}, {"pages", Json::array({{{"list", list}, {"conditions", {{"variableId", 1}}}}})}};
}

std::vector<std::string> remap(Json& value) {
  const std::vector<MapAssembly::Source> sources{
      {.mapId = 7, .x = 10, .y = 4, .eventIds = {{1, 2}, {2, 1}, {3, 5}, {5, 6}}, .regionIds = {{1, 8}, {8, 9}}},
      {.mapId = 9, .x = 2, .y = 11, .eventIds = {{1, 7}}, .regionIds = {{1, 12}}},
  };
  std::vector<std::string> warnings;
  const auto stamp = EditStamp::current();
  MapAssembly::remapEvent(value, {.mapId = 7, .x = 10, .y = 4}, 40, sources, warnings);
  require(EditStamp::current() == stamp && !EditStamp::loading());
  return warnings;
}

void translated(int code, const Json& before, const Json& after, bool review = false, std::source_location where = std::source_location::current()) {
  auto input = event(Json::array({command(code, before)}));
  const auto warnings = remap(input);
  require(warnings.empty() != review, where);
  require(input == event(Json::array({command(code, after)})), where);
}

void importedDestinations() {
  const auto move = magic_enum::enum_integer(EventCode::Set_Event_Location);
  const auto exchange = magic_enum::enum_integer(TransferMode::Exchange_With_Another_Event);
  const auto direct = magic_enum::enum_integer(TransferMode::Direct);
  const auto facing = magic_enum::enum_integer(Direction::Retain);
  const auto fade = magic_enum::enum_integer(Fade::Black);
  const auto transfer = magic_enum::enum_integer(EventCode::Transfer_Player);
  const auto vehicle = magic_enum::enum_integer(VehicleType::Airship);
  const auto boat = magic_enum::enum_integer(VehicleType::Boat);
  const auto balloon = magic_enum::enum_integer(BalloonIcon::Heart);
  translated(move, {1, exchange, 2}, {2, exchange, 1});
  translated(move, {1, exchange, 2, nullptr}, {2, exchange, 1, nullptr});
  translated(move, {1.0, exchange, 2.0, nullptr, facing, "extra"}, {2, exchange, 1, nullptr, facing, "extra"});
  translated(move, {1, direct, 0, 1}, {2, direct, 10, 5});
  translated(move, {1, direct, 0, nullptr}, {1, direct, 0, nullptr});
  translated(move, {1, exchange, 2.5}, {1, exchange, 2.5});
  translated(transfer, {direct, 7, 1, 2}, {direct, 40, 11, 6});
  translated(transfer, {direct, 7, 1, 2, facing}, {direct, 40, 11, 6, facing});
  const auto variables = magic_enum::enum_integer(TransferMode::Variable_Designation);
  translated(transfer, {variables, 7, 1, 2}, {variables, 7, 1, 2}, true);
  translated(transfer, {direct, 7.0, 0, 1, facing, fade}, {direct, 40, 10, 5, facing, fade});
  translated(magic_enum::enum_integer(EventCode::Set_Vehicle_Location), {vehicle, direct, 9.0, 0, 4}, {vehicle, direct, 40, 2, 15});
  translated(magic_enum::enum_integer(EventCode::Set_Vehicle_Location), {boat, direct, 7, 1.0, 2}, {boat, direct, 40, 11, 6});
  translated(magic_enum::enum_integer(EventCode::Show_Animation), {1.0, 3, false}, {2, 3, false});
  translated(magic_enum::enum_integer(EventCode::Show_Balloon_Icon), {1.0, balloon, false}, {2, balloon, false});
}

void destinations() {
  translated(201, {0, 7, 0, 1, 2, 0, "extra"}, {0, 40, 10, 5, 2, 0, "extra"});
  translated(201, {0, 9, 3, 0, 8, 1}, {0, 40, 5, 11, 8, 1});
  translated(202, {2, 0, 9, 0, 4}, {2, 0, 40, 2, 15});
  translated(202, {0, 0, 7, 0, 0}, {0, 0, 40, 10, 4});
  translated(201, {0, 8, 0, 0, 2, 0}, {0, 8, 0, 0, 2, 0});
  translated(202, {1, 0, 8, 7, 9}, {1, 0, 8, 7, 9});
  translated(201, {0, 0, 1, 2, 2, 0}, {0, 0, 1, 2, 2, 0});
  translated(201, {1, 7, 1, 2, 2, 0}, {1, 7, 1, 2, 2, 0}, true);
  translated(202, {1, 1, 9, 3, 2}, {1, 1, 9, 3, 2}, true);
  translated(203, {1, 0, 0, 1, 2}, {2, 0, 10, 5, 2});
  translated(203, {0, 0, 1, 2, 8}, {0, 0, 11, 6, 8});
  translated(203, {2, 1, 1, 2, 4}, {1, 1, 1, 2, 4}, true);
  translated(285, {1, 2, 0, 3, 0}, {1, 2, 0, 13, 4});
  translated(285, {1, 6, 1, 2, 1}, {1, 6, 1, 2, 1}, true);
}

void variableDestinations() {
  const auto set = magic_enum::enum_integer(VariableControlOperation::Set);
  const auto constant = magic_enum::enum_integer(VariableControlOperand::Constant);
  const auto variable = magic_enum::enum_integer(VariableControlOperand::Variable);
  const auto direct = magic_enum::enum_integer(TransferMode::Direct);
  const auto indirect = magic_enum::enum_integer(TransferMode::Variable_Designation);
  const auto boat = magic_enum::enum_integer(VehicleType::Boat);
  const auto write = [&](int first, int last, int value) {
    return command(magic_enum::enum_integer(EventCode::Control_Variables), {first, last, set, constant, value});
  };
  const auto player = [&](int mode, int map, int column, int row) {
    return command(magic_enum::enum_integer(EventCode::Transfer_Player), {mode, map, column, row, 2, 0, "extra"});
  };
  const auto vehicle = [&](int mode, int map, int column, int row) {
    return command(magic_enum::enum_integer(EventCode::Set_Vehicle_Location), {boat, mode, map, column, row, "extra"});
  };
  const auto copy = command(magic_enum::enum_integer(EventCode::Control_Variables), {156, 158, set, variable, 156});
  const auto setup = Json::array({write(156, 156, 9), copy, write(156, 156, 7), write(159, 159, 3), write(160, 160, 0)});
  auto list = setup;
  list.push_back(vehicle(indirect, 157, 159, 160));
  list.push_back(player(indirect, 156, 159, 160));
  auto input = event(list);
  require(remap(input).empty());
  auto expected = setup;
  expected.push_back(vehicle(direct, 40, 5, 11));
  expected.push_back(player(direct, 40, 13, 4));
  require(input == event(expected));

  auto imported = list;
  for (auto& row : imported) {
    if (row.at("code") == magic_enum::enum_integer(EventCode::Control_Variables)) {
      for (auto& value : row.at("parameters")) {
        value = value.get<double>();
      }
    }
  }

  auto importedPage = event(imported);
  require(remap(importedPage).empty());
  imported.at(setup.size()) = expected.at(setup.size());
  imported.back() = expected.back();
  require(importedPage.dump() == event(imported).dump());

  const auto transfer = player(indirect, 157, 159, 160);
  const auto unchanged = [&](const Json& rows, bool warning) {
    const auto original = event(rows);
    auto value = original;
    require(remap(value).empty() != warning && value == original);
  };

  const auto step = command(magic_enum::enum_integer(EventCode::Move_Right), Json::array());
  const auto stop = command(magic_enum::enum_integer(EventCode::Event_Dummy), Json::array());
  const auto route = [&](const Json& action, const Json& wait) {
    return command(magic_enum::enum_integer(EventCode::Set_Movement_Route), {-1, {{"list", Json::array({action, stop})}, {"wait", wait}}});
  };
  const auto display = command(magic_enum::enum_integer(EventCode::Movement_Route_Step), Json::array({step}));
  const auto script = command(magic_enum::enum_integer(EventCode::Script_del_Movement), {"tick()"});
  const auto checkEffect = [&](const Json& effect) {
    auto rows = setup;
    rows.push_back(route(step, false));
    rows.push_back(display);
    rows.push_back(command(magic_enum::enum_integer(EventCode::Control_Switches), {1, 3, 0}));
    rows.push_back(effect);
    rows.push_back(transfer);
    auto page = event(rows);
    require(remap(page).empty());
    rows.back() = player(direct, 40, 5, 11);
    require(page == event(rows));
    rows.back() = transfer;
    rows.at(rows.size() - 2).at("parameters").back() = true;
    unchanged(rows, true);
  };
  checkEffect(command(magic_enum::enum_integer(EventCode::Show_Animation), {-1, 1, false}));
  checkEffect(command(magic_enum::enum_integer(EventCode::Show_Balloon_Icon), {-1, 1, false}));
  checkEffect(command(magic_enum::enum_integer(EventCode::Move_Picture), {1, nullptr, 0, 0, 16, 32, 100, 100, 255, 0, 60, false}));
  checkEffect(command(magic_enum::enum_integer(EventCode::Tint_Picture), {1, {10, 20, 30, 40}, 60, false}));
  checkEffect(command(magic_enum::enum_integer(EventCode::Tint_Screen), {{10, 20, 30, 40}, 60, false}));
  checkEffect(command(magic_enum::enum_integer(EventCode::Flash_Screen), {{10, 20, 30, 40}, 60, false}));
  checkEffect(command(magic_enum::enum_integer(EventCode::Shake_Screen), {2, 3, 60, false}));
  checkEffect(command(magic_enum::enum_integer(EventCode::Set_Weather_Effect), {"rain", 2, 60, false}));

  for (const auto& barrier : {
           route(step, true),
           route(step, "false"),
           command(magic_enum::enum_integer(EventCode::Movement_Route_Step), step),
           route(script, false),
           command(magic_enum::enum_integer(EventCode::Movement_Route_Step), Json::array({script})),
           command(magic_enum::enum_integer(EventCode::Wait), {1}),
           command(magic_enum::enum_integer(EventCode::Script), {"update()"}),
           command(magic_enum::enum_integer(EventCode::Control_Variables), {159, 159, set, variable, 99}),
           write(160, 159, 3),
           command(std::numeric_limits<int>::max(), Json::array()),
       }) {
    auto blocked = setup;
    blocked.push_back(barrier);
    blocked.push_back(transfer);
    unchanged(blocked, true);
  }

  auto conditional = setup;
  conditional.push_back(command(magic_enum::enum_integer(EventCode::Conditional_Branch), {magic_enum::enum_integer(ConditionType::Switch), 4, 0}));
  conditional.push_back(command(magic_enum::enum_integer(EventCode::Comment), {"True"}, 1));
  conditional.push_back(command(magic_enum::enum_integer(EventCode::Else), Json::array()));
  const auto alternate = conditional.size();
  auto update = write(159, 159, 3);
  update.at("indent") = 1;
  conditional.push_back(update);
  conditional.push_back(command(magic_enum::enum_integer(EventCode::End), Json::array()));
  conditional.push_back(transfer);
  auto shared = event(conditional);
  require(remap(shared).empty());
  require(shared.at("pages").at(0).at("list").back() == player(direct, 40, 5, 11));
  conditional.at(alternate).at("parameters").at(4) = 4;
  unchanged(conditional, true);

  auto external = setup;
  external.push_back(write(157, 157, 8));
  external.push_back(transfer);
  unchanged(external, false);

  auto overflow = setup;
  overflow.push_back(write(159, 159, std::numeric_limits<int>::max()));
  overflow.push_back(transfer);
  unchanged(overflow, true);

  auto wide = Json::array({write(1, std::numeric_limits<int>::max(), 7), write(159, 160, 0), transfer});
  auto bounded = event(wide);
  require(remap(bounded).empty());
  wide.back() = player(direct, 40, 10, 4);
  require(bounded == event(wide));

  list.push_back(transfer);
  auto afterWait = event(list);
  expected.push_back(transfer);
  require(!remap(afterWait).empty() && afterWait == event(expected));
}

void characters() {
  translated(203, {1, 2, 2, 0, 0}, {2, 2, 1, 0, 0});
  translated(203, {3, 2, 5, 0, 0}, {5, 2, 6, 0, 0});
  translated(203, {0, 2, -1, 0, 8}, {0, 2, -1, 0, 8});
  translated(285, {1, 0, 2, 1}, {1, 0, 2, 2});
  translated(285, {1, 0, 2, 1, nullptr}, {1, 0, 2, 2, nullptr});
  translated(285, {1, 0, 2, 1, 0}, {1, 0, 2, 2, 0});
  translated(285, {1, 0, 2, -1, 0}, {1, 0, 2, -1, 0});
  translated(111, {6, 1, 2}, {6, 2, 2});
  translated(111, {0, 1, 0}, {0, 1, 0});
  translated(122, {1, 1, 0, 3, 5, 3, 2}, {1, 1, 0, 3, 5, 5, 2});
  translated(122, {1, 1, 0, 3, 5, 1, 0}, {1, 1, 0, 3, 5, 2, 0}, true);
  translated(122, {1, 1, 0, 3, 0, 3, 2}, {1, 1, 0, 3, 0, 3, 2});
  translated(212, {1, 1, false}, {2, 1, false});
  translated(213, {2, 2, true}, {1, 2, true});
  translated(212, {-1, 2, false}, {-1, 2, false});
  translated(213, {0, 1, false}, {0, 1, false});
  translated(212, {88, 1, false}, {88, 1, false}, true);
  const Json route = {{"list", Json::array({command(14, {1, 2}), command(0, Json::array())})}, {"plugin", 1}};
  translated(205, {1, route}, {2, route});
}

void missingCharacters() {
  // Source 6 is absent but its number is reused locally. Another map claims 7.
  for (const int missing : {6, 7}) {
    translated(111, {6, missing, 2}, {6, 8, 2}, true);
    translated(122, {1, 1, 0, 3, 5, missing, 2}, {1, 1, 0, 3, 5, 8, 2}, true);
    translated(203, {missing, 0, 2, 3, 4}, {8, 0, 12, 7, 4}, true);
    translated(203, {missing, 1, 6, 7, 0}, {8, 1, 6, 7, 0}, true);
    translated(203, {missing, 2, 5, 0, 0}, {8, 2, 6, 0, 0}, true);
    translated(203, {5, 2, missing, 0, 0}, {6, 2, 8, 0, 0}, true);
    translated(212, {missing, 7, false}, {8, 7, false}, true);
    translated(213, {missing, 6, true}, {8, 6, true}, true);
    translated(285, {1, 0, 2, missing, nullptr}, {1, 0, 2, 8, nullptr}, true);
    const Json route = {{"list", Json::array({command(0, Json::array())})}};
    translated(205, {missing, route}, {8, route}, true);
  }

  translated(203, {6, 2, 7, 0, 0}, {8, 2, 8, 0, 0}, true);
  translated(212, {4, 7, false}, {4, 7, false}, true);
}

void idComparisons() {
  auto input = event(Json::array({
      command(285, {5, 6, 0, 1, 0}),
      command(111, {1, 5, 0, 1, 0}),
      command(285, {6, 1, 0, 2, 1}, 1),
      command(111, {1, 6, 0, 2, 5}, 1),
      command(285, {6, 1, 0, 0, 0}),
      command(111, {1, 6, 0, 0, 0}),
      command(122, {4, 4, 0, 3, 7, 0, 0}),
      command(111, {1, 4, 0, 7, 0}),
  }));
  require(remap(input).empty());
  require(input == event(Json::array({
                       command(285, {5, 6, 0, 11, 4}),
                       command(111, {1, 5, 0, 8, 0}),
                       command(285, {6, 1, 0, 12, 5}, 1),
                       command(111, {1, 6, 0, 1, 5}, 1),
                       command(285, {6, 1, 0, 10, 4}),
                       command(111, {1, 6, 0, 0, 0}),
                       command(122, {4, 4, 0, 3, 7, 0, 0}),
                       command(111, {1, 4, 0, 40, 0}),
                   })));

  const auto note = command(magic_enum::enum_integer(EventCode::Comment), {"Door"});
  const auto line = command(magic_enum::enum_integer(EventCode::Next_Comment), {"Preserve the target"});
  const auto location = command(magic_enum::enum_integer(EventCode::Get_Location_Info), {6, 1, 0, 2, 1});
  const auto condition = command(magic_enum::enum_integer(EventCode::Conditional_Branch), {1, 6, 0, 2, 5});
  auto annotated = event(Json::array({location, note, line, condition}));
  require(remap(annotated).empty());
  require(annotated == event(Json::array({
                           command(magic_enum::enum_integer(EventCode::Get_Location_Info), {6, 1, 0, 12, 5}),
                           note,
                           line,
                           command(magic_enum::enum_integer(EventCode::Conditional_Branch), {1, 6, 0, 1, 5}),
                       })));

  const auto flash = command(magic_enum::enum_integer(EventCode::Flash_Screen), {{10, 20, 30, 40}, 60, false});
  auto immediate = event(Json::array({location, flash, condition}));
  require(remap(immediate).empty());
  require(immediate.at("pages").at(0).at("list").back() == annotated.at("pages").at(0).at("list").back());
  auto waiting = flash;
  waiting.at("parameters").back() = true;
  auto interrupted = event(Json::array({location, waiting, condition}));
  require(!remap(interrupted).empty());
  require(interrupted.at("pages").at(0).at("list").back() == condition);

  const auto write = [](int first, int last, VariableControlOperand operand) {
    return command(magic_enum::enum_integer(EventCode::Control_Variables), {
                                                                               first,
                                                                               last,
                                                                               magic_enum::enum_integer(VariableControlOperation::Set),
                                                                               magic_enum::enum_integer(operand),
                                                                               operand == VariableControlOperand::Script ? Json("tick()") : Json(0),
                                                                           });
  };
  const auto independent = write(7, std::numeric_limits<int>::max(), VariableControlOperand::Constant);
  auto separate = event(Json::array({location, independent, note, condition}));
  require(remap(separate).empty());
  const auto& rows = separate.at("pages").at(0).at("list");
  require(rows.at(1) == independent && rows.at(2) == note && rows.at(3).at("parameters").at(3) == 1);

  for (const auto& barrier : {write(4, 6, VariableControlOperand::Constant), write(7, 12, VariableControlOperand::Script), write(12, 7, VariableControlOperand::Constant)}) {
    auto blocked = event(Json::array({location, barrier, condition}));
    require(!remap(blocked).empty());
    require(blocked.at("pages").at(0).at("list").at(2) == condition);
  }

  const auto copy = [](int source, int target) {
    const auto operation = magic_enum::enum_integer(VariableControlOperation::Set);
    const auto operand = magic_enum::enum_integer(VariableControlOperand::Variable);
    return command(magic_enum::enum_integer(EventCode::Control_Variables), {target, target, operation, operand, source});
  };
  const auto first = copy(6, 7);
  const auto second = copy(7, 8);
  const auto reset = write(6, 7, VariableControlOperand::Constant);
  const auto copied = command(magic_enum::enum_integer(EventCode::Conditional_Branch), {1, 8, 0, 2, 5});
  auto chain = event(Json::array({location, first, second, reset, copied}));
  require(remap(chain).empty());
  const auto& commands = chain.at("pages").at(0).at("list");
  require(commands.at(1) == first && commands.at(2) == second && commands.at(3) == reset);
  require(commands.at(4).at("parameters").at(1) == 8 && commands.at(4).at("parameters").at(3) == 1);

  for (const auto& invalid : {copy(0, 7), copy(9, 7), write(7, 7, VariableControlOperand::Script)}) {
    auto blocked = event(Json::array({location, invalid, second, copied}));
    require(!remap(blocked).empty());
    require(blocked.at("pages").at(0).at("list").at(3) == copied);
  }

  auto nested = note;
  nested.at("indent") = 1;
  auto differentScope = event(Json::array({location, nested, condition}));
  require(!remap(differentScope).empty());
  require(differentScope.at("pages").at(0).at("list").at(2) == condition);

  for (const int comparison : {0, 5}) {
    const auto mapId = command(122, {4, 4, 0, 3, 7, 0, 0});
    auto mapCheck = event(Json::array({mapId, command(111, {1, 4, 0, 40, comparison})}));
    require(remap(mapCheck).empty());
    require(mapCheck == event(Json::array({mapId, command(111, {1, 4, 0, 7, comparison})})));

    auto regionCheck = event(Json::array({command(285, {5, 6, 0, 1, 0}), command(111, {1, 5, 0, 9, comparison})}));
    require(remap(regionCheck).empty());
    require(regionCheck == event(Json::array({command(285, {5, 6, 0, 11, 4}), command(111, {1, 5, 0, 1, comparison})})));

    for (const int missingId : {6, 7}) {
      auto eventCheck = event(Json::array({command(285, {5, 1, 0, 1, 0}), command(111, {1, 5, 0, missingId, comparison})}));
      require(!remap(eventCheck).empty());
      require(eventCheck == event(Json::array({command(285, {5, 1, 0, 11, 4}), command(111, {1, 5, 0, 8, comparison})})));
    }
  }

  auto missing = event(Json::array({command(285, {5, 1, 0, 1, 0}), command(111, {1, 5, 0, 88, 0})}));
  require(!remap(missing).empty() && missing.at("pages").at(0).at("list").at(1).at("parameters").at(3) == 88);

  const auto query = command(285, {5, 6, 0, 1, 0});
  const auto branch = command(111, {1, 5, 0, 1, 0});
  for (const auto& intervening : {command(118, {"entry"}), command(122, {5, 5, 0, 0, 1}), command(230, {1}), command(9999, {1})}) {
    auto delayed = event(Json::array({query, intervening, branch}));
    require(!remap(delayed).empty());
    require(delayed.at("pages").at(0).at("list").at(2) == branch);
  }

  for (const auto& ambiguous : {command(111, {1, 5, 0, 1, 3}), command(111, {1, 5, 1, 1, 0}), command(111, {1, 1, 0, 1, 0}), command(111, {1, 5, 0, 1, 0}, 1)}) {
    auto conditional = event(Json::array({query, ambiguous}));
    require(!remap(conditional).empty());
    require(conditional.at("pages").at(0).at("list").at(1) == ambiguous);
  }

  auto moving = event(Json::array({command(285, {5, 6, 2, 1, 0}), branch}));
  require(!remap(moving).empty());
  require(moving == event(Json::array({command(285, {5, 6, 2, 2, 0}), branch})));
}

void scriptsAndPlugins() {
  const Json script = {"$gameMap.event(1)"};
  for (const int code : {355, 655, 356, 357, 657}) {
    translated(code, script, script, true);
  }

  translated(111, {12, "$gameMap.regionId(1,2)"}, {12, "$gameMap.regionId(1,2)"}, true);
  translated(122, {5, 5, 0, 4, "$gameMap.mapId()"}, {5, 5, 0, 4, "$gameMap.mapId()"}, true);
  const Json step = command(45, script);
  const Json route = {{"list", Json::array({step})}};
  translated(205, {3, route}, {5, route}, true);
  translated(505, Json::array({step}), Json::array({step}), true);
  auto input = event(Json::array());
  input.at("pages").push_back({{"moveRoute", route}});
  const auto before = input;
  require(!remap(input).empty());
  require(input == before);
}

void warningSteps() {
  const auto script = command(magic_enum::enum_integer(EventCode::Script), {"tick()"});
  const auto continuation = command(magic_enum::enum_integer(EventCode::Next_Script), {"next()"});
  const auto move = command(magic_enum::enum_integer(EventCode::Move_Right), Json::array());
  const auto action = command(magic_enum::enum_integer(EventCode::Script_del_Movement), {"tick()"});
  const auto transfer = command(magic_enum::enum_integer(EventCode::Transfer_Player), {magic_enum::enum_integer(TransferMode::Variable_Designation), 4, 5, 6, 2, 0});
  const auto exchange = command(magic_enum::enum_integer(EventCode::Set_Event_Location), {12, magic_enum::enum_integer(TransferMode::Exchange_With_Another_Event), 13, 0, 0});
  const auto query =
      command(magic_enum::enum_integer(EventCode::Get_Location_Info), {6, magic_enum::enum_integer(TileType::Event_ID), magic_enum::enum_integer(LocationSource::Direct_designation), 2, 1});
  auto input = event(Json::array({nullptr, script, continuation, transfer, exchange, query, transfer}));
  input.at("pages").front().emplace("moveRoute", Json{{"list", Json::array({move, action, move, action})}});
  input.at("pages").push_back({{"moveRoute", {{"list", Json::array({action})}}}});
  const auto warnings = remap(input);
  require(warnings.size() == 5);
  require(warnings.at(0).contains("Map 7, event 2, page 1, steps 2, 3. Autonomous movement (2, 4)."));
  require(warnings.at(1).contains("page 1, steps 4, 7."));
  require(warnings.at(2).contains("page 1, step 5."));
  require(warnings.at(3).contains("page 1, step 6."));
  require(warnings.at(4).contains("page 2. Autonomous movement (1)."));
}

void malformedAndOpaque() {
  auto input = event(Json::array({
      nullptr,
      1,
      Json::object(),
      Json{{"code", 201}},
      Json{{"code", "203"}, {"parameters", {1, 0, 1, 1, 2}}},
      command(9876, {1, 2, 7, 9}),
      command(magic_enum::enum_integer(EventCode::Transfer_Player), {magic_enum::enum_integer(TransferMode::Direct), 7, 1}),
      command(201, {0, 7, 1, nullptr, 2, 0}),
      command(magic_enum::enum_integer(EventCode::Set_Vehicle_Location), {magic_enum::enum_integer(VehicleType::Boat), magic_enum::enum_integer(TransferMode::Direct), 7, 1.5, 2}),
      command(203, {1, 9, 2, 0, 0}),
      command(203, {1, 0, 0, 0, nullptr}),
      command(205, {1, nullptr}),
      command(212, {1, 2}),
      command(213, {2, 1, 1}),
      command(111, {6, 1, "2"}),
      command(122, {1, 2, 0, 3, 5, 1}),
      command(285, {5, 2, 0, std::numeric_limits<std::uint64_t>::max(), 2}),
      command(285, {1, 0, 2, nullptr, 0}),
      command(285, {1, 0, 3, 1, 0}),
      command(285, {1, 99, 0, 1, 2}),
  }));
  input.at("pages").push_back(nullptr);
  input.at("pages").push_back({{"list", "opaque"}});
  const auto before = input.dump();
  remap(input);
  require(input.dump() == before);
  const auto max = std::numeric_limits<int>::max();
  translated(201, {0, 7, max, 0, 2, 0}, {0, 7, max, 0, 2, 0}, true);
}

void unresolvedLocations() {
  constexpr auto code = magic_enum::enum_integer(EventCode::Set_Event_Location);
  constexpr auto direct = magic_enum::enum_integer(TransferMode::Direct);
  constexpr auto down = magic_enum::enum_integer(Direction::Down);
  constexpr auto max = std::numeric_limits<int>::max();

  translated(code, {1, direct, 0, max, down}, {2, direct, 0, max, down}, true);
  translated(code, {1, direct, -1, 4, down, "tail"}, {2, direct, -1, 4, down, "tail"}, true);
  translated(code, {6, direct, 3, -1, down}, {8, direct, 3, -1, down}, true);
  translated(code, {0, direct, 3, -1, down}, {0, direct, 3, -1, down}, true);
  translated(code, {-1, direct, 3, -1, down}, {-1, direct, 3, -1, down}, true);
}
} // namespace

int main() {
  importedDestinations();
  destinations();
  variableDestinations();
  characters();
  missingCharacters();
  idComparisons();
  scriptsAndPlugins();
  warningSteps();
  malformedAndOpaque();
  unresolvedLocations();
}
