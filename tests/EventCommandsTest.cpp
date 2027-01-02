#include "Editor/Map/Commands/EventCommands.hpp"
#include "Database/CommandRows.hpp"
#include "Database/CommandValidation.hpp"
#include "Database/Database.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommands/ChangeSkill.hpp"
#include "Database/EventCommands/ChangeWeapons.hpp"
#include "Database/EventCommands/ConditionalBranch.hpp"
#include "Database/EventCommands/ControlSwitches.hpp"
#include "Database/EventCommands/MovePicture.hpp"
#include "Database/EventCommands/ShowChoice.hpp"
#include "Database/Globals.hpp"
#include "Editor/Map/Commands/CommandDocument.hpp"
#include "Editor/Map/Commands/CommandPresets.hpp"
#include "Editor/Map/Commands/MoveRouteController.hpp"
#include "Editor/Map/Commands/RoutePointPriv.hpp"
#include <magic_enum/magic_enum.hpp>
#include <optional>
#include <utility>
using editor::EventCommandEditor;
using Json = EventCommandEditor::Json;

namespace {
Json command(int code, Json args = Json::array()) {
  return {{"code", code}, {"indent", 0}, {"parameters", std::move(args)}};
}

bool checkStandaloneLabels() {
  Database db("", "", "", false, Database::Purpose::CommandFormatting);
  ControlSwitches control;
  control.start = control.end = 1;
  ChangeSkillCommand skill;
  skill.comparison = ActorComparisonSource::Variable;
  skill.value = 1;
  const ChangeWeaponsCommand weapon{};
  ConditionalBranchCommand branch;
  branch.type = ConditionType::Variable;
  branch.variable.id = 1;
  MovePictureCommand move;
  move.pictureLocation = PictureDesignationSource::Designation_with_variables;
  move.x = 1;
  move.y = 2;

  for (const bool colored : {false, true}) {
    if (!control.stringRep(db, colored).contains("#0001 = ") || !skill.stringRep(db, colored).contains("{0001}") || !weapon.stringRep(db, colored).contains("+1") ||
        !branch.stringRep(db, colored).contains("#0001") || !move.stringRep(db, colored).contains("({#0001},{#0002})")) {
      return false;
    }
  }

  db.system.emplace();
  db.system->setSwitches({"", "Night"});
  db.system->setVariables({"", "East", "West"});
  return control.stringRep(db, false).contains("#0001 Night") && skill.stringRep(db, false).contains("East") && branch.stringRep(db, false).contains("East") &&
         move.stringRep(db, false).contains("({East},{West})");
}

bool checkEditTargets() {
  using enum EventCode;
  auto rows = Json::array();
  EventCommandEditor model(rows);
  const auto empty = model.prepare(0);
  if (!empty || !empty->inserting() || model.prepare(-1) || model.prepare(1)) {
    return false;
  }

  rows.push_back(command(magic_enum::enum_integer(Show_Text), {"", 0, 0, 2}));
  rows.push_back(command(magic_enum::enum_integer(Next_Text), {"First"}));
  rows.push_back(command(magic_enum::enum_integer(Next_Text), {"Second"}));
  rows.push_back(command(magic_enum::enum_integer(Event_Dummy)));
  const auto message = model.prepare(0);
  const auto insert = model.prepare(0, true);
  if (!message || message->inserting() || message->dialogue != "First\nSecond" || !insert || !insert->inserting() || !insert->dialogue.empty()) {
    return false;
  }

  rows.at(2).at("parameters") = Json::array();
  if (model.prepare(0) || model.prepare(1)) {
    return false;
  }

  rows.erase(rows.begin());
  return !model.prepare(0);
}

bool checkChoiceTargets() {
  using enum EventCode;
  const auto choices = [](Json labels) {
    return command(magic_enum::enum_integer(Show_Choices), {std::move(labels), -2, 0, 2, 0});
  };

  Json page = Json::array({command(magic_enum::enum_integer(Event_Dummy))});
  EventCommandEditor model(page);
  if (model.insert(0, choices({"Yes", "No"})) != 0) {
    return false;
  }

  // The interpreter matches parameter zero, even in an imported list with
  // the second choice stored before the first one.
  std::swap(page.at(1), page.at(3));
  page.at(1).at("parameters").push_back("extension");
  page.at(1).emplace("marker", 7);
  if (model.insert(2, command(magic_enum::enum_integer(Wait), {30})) != 2) {
    return false;
  }

  const auto imported = page;
  if (model.apply(0, choices({"Accept"}), {}) != -1 || page != imported) {
    return false;
  }

  const auto renamed = choices({"Accept", "Decline"});
  if (model.apply(0, renamed, {}) != 0 || page.at(1).at("parameters") != Json::array({0, "Accept"}) || page.at(2).at("code") != 0 ||
      page.at(3).at("parameters") != Json::array({1, "Decline", "extension"}) || page.at(3).at("marker") != 7 || page.at(4) != imported.at(2) ||
      page.at(6).at("code") != magic_enum::enum_integer(When_Cancel)) {
    return false;
  }

  for (const auto& index : Json::array({0, -1, "1", nullptr, 4294967297ULL})) {
    page.at(3).at("parameters").front() = index;
    const auto invalid = page;
    if (model.apply(0, renamed, {}) != -1 || page != invalid) {
      return false;
    }
  }

  return true;
}

bool checkChanges() {
  using enum EventCode;
  const auto make = [](EventCode code, Json args = Json::array()) {
    return command(magic_enum::enum_integer(code), std::move(args));
  };

  const auto wait = make(Wait, {30});
  const auto condition = make(Conditional_Branch, {0, 1, 0});
  const auto script = make(Script, {"first()\nsecond()"});
  const auto message = make(Show_Text, {"", 0, 0, 2});
  Json page = Json::array({make(Event_Dummy)});
  EventCommandEditor model(page);
  if (model.insert(0, make(Loop)) != 0 || model.apply(1, script, {.inserting = true}) != 1 || model.apply(1, message, {.message = "One\nTwo"}) != 1) {
    return false;
  }

  if (model.messageText(1) != "One\nTwo" || page.at(3).at("indent") != 1 || page.at(4).at("code") != 0 || page.at(5).at("code") != magic_enum::enum_integer(Repeat_Above)) {
    return false;
  }

  const auto original = page;
  if (model.apply(1, message, {.message = "1\n2\n3\n4\n5"}) != -1 || page != original || model.apply(0, wait, {}) != -1 || page != original) {
    return false;
  }

  if (model.apply(1, condition, {.withElse = true}) != 1 || model.elseRow(1) != 3 || page.at(2).at("indent") != 2 || page.at(5).at("code") != magic_enum::enum_integer(End)) {
    return false;
  }

  if (model.apply(4, wait, {.inserting = true}) != 4) {
    return false;
  }

  const auto populated = page;
  const auto changed = make(Conditional_Branch, {0, 9, 0});
  if (model.apply(1, changed, {}) != -1 || page != populated || model.apply(1, script, {}) != -1 || page != populated) {
    return false;
  }

  return model.erase(4) && model.apply(1, wait, {}) == 1 && page.size() == 5 && page.at(1).at("indent") == 1 && page.at(2).at("code") == 0 &&
         page.at(3).at("code") == magic_enum::enum_integer(Repeat_Above);
}

bool checkRouteHistory() {
  editor::MoveRouteController history;
  const Json wait{{"code", magic_enum::enum_integer(EventCode::Wait_del_Movement)}, {"parameters", {30}}};
  if (!history.open({{"list", Json::array({wait})}}, 7)) {
    return false;
  }

  const auto initial = history.draft.record();
  constexpr editor::RoutePoint start{.x = 12, .y = 10};
  history.record({.start = start});
  if (!history.canUndo() || history.modified() || history.draft.record() != initial) {
    return false;
  }

  const auto reset = history.restore(false);
  const auto placed = history.restore(true);
  if (!reset || reset->start || !placed || placed->start != start || !history.restore(false) || history.modified()) {
    return false;
  }

  history.record({.row = 1, .anchor = 0});
  if (history.canUndo() || history.modified() || !history.draft.setParameter(0, 0, 50)) {
    return false;
  }

  history.record({});
  history.target = 9;
  history.record({});
  if (!history.modified() || !history.restore(false) || history.target != 7 || history.draft.parameter(0, 0) != 50) {
    return false;
  }

  const auto selection = history.restore(false);
  if (!selection || selection->row != 1 || selection->anchor != 0 || history.draft.record() != initial || history.modified() || !history.canRedo()) {
    return false;
  }

  if (!history.restore(true) || !history.draft.setParameter(0, 0, 30)) {
    return false;
  }

  history.record({});
  if (history.modified() || history.canRedo()) {
    return false;
  }

  for (int value = 1; value <= 150; ++value) {
    history.draft.setParameter(0, 0, value);
    history.record({});
  }

  int restored = 0;
  while (history.restore(false)) {
    ++restored;
  }

  return restored == 127 && history.draft.parameter(0, 0) == 23 && history.open(Json::object(), std::nullopt) && !history.canUndo() && !history.canRedo() && !history.modified();
}

bool checkRouteEdits() {
  using magic_enum::enum_integer;
  const auto wait = [](int frames) {
    return command(enum_integer(EventCode::Wait_del_Movement), {frames});
  };

  const auto stop = command(enum_integer(EventCode::Event_Dummy));
  const auto display = enum_integer(EventCode::Movement_Route_Step);
  const auto header = command(enum_integer(EventCode::Set_Movement_Route), {0, {{"list", Json::array({wait(10), wait(20), stop})}, {"repeat", false}, {"skippable", false}, {"wait", true}}});
  const auto original = Json::array({header, command(display, {wait(10), "first"}), command(display), command(display, {wait(20), "second"}), stop});
  editor::MoveRouteController history;
  if (!history.open(header.at("parameters").at(1), 0)) {
    return false;
  }

  const auto apply = [&](const Json& expected) {
    auto list = original;
    auto edited = header;
    edited.at("parameters").at(1) = history.draft.record();
    EventCommandEditor editor(list);
    return editor.apply(0, edited, {.movement = &history.draft}) == 0 && list == expected;
  };

  auto edited = original;
  auto& steps = edited.front().at("parameters").at(1).at("list");
  std::swap(steps.at(0), steps.at(1));
  std::swap(edited.at(1).at("parameters").front(), edited.at(3).at("parameters").front());
  if (!history.draft.setParameter(0, 0, 20) || !history.draft.setParameter(1, 0, 10) || !apply(edited)) {
    return false;
  }

  history.record({});
  auto moved = edited;
  std::swap(moved.at(1).at("parameters").back(), moved.at(3).at("parameters").back());
  if (!history.restore(false) || !history.draft.move(0, 1, 1) || !apply(moved)) {
    return false;
  }

  history.record({});
  if (!history.restore(false) || !apply(original) || !history.restore(true) || !apply(moved)) {
    return false;
  }

  if (!history.draft.erase(0, 1) || !history.draft.insert(0, Json::array({wait(20)}), 1)) {
    return false;
  }

  moved.at(1).at("parameters").erase(1);
  if (!apply(moved)) {
    return false;
  }

  // Identical waits can still carry different display-row extensions.
  if (!history.open(header.at("parameters").at(1), 0) || !history.draft.setParameter(0, 0, 20)) {
    return false;
  }

  history.record({});
  if (!history.draft.move(0, 1, 1)) {
    return false;
  }

  history.record({});
  edited.front().at("parameters").at(1).at("list").at(1) = wait(20);
  edited.at(3).at("parameters").front() = wait(20);
  if (!history.restore(false) || !apply(edited)) {
    return false;
  }

  std::swap(edited.at(1), edited.at(3));
  return history.restore(true).has_value() && apply(edited);
}

bool checkImportedRouteRows() {
  using magic_enum::enum_integer;
  const auto wait = command(enum_integer(EventCode::Wait_del_Movement), {12});
  const auto stop = command(enum_integer(EventCode::Event_Dummy));
  const auto display = enum_integer(EventCode::Movement_Route_Step);
  const Json route{{"list", Json::array({wait, wait})}, {"repeat", false}, {"skippable", true}, {"wait", true}};
  auto header = command(enum_integer(EventCode::Set_Movement_Route), {0, route});
  auto gap = command(display);
  gap.emplace("plugin", "keep");
  const auto first = command(display, {wait, "first"});
  const auto second = command(display, {wait, "second"});
  auto list = Json::array({header, first, gap, second, stop});
  editor::MoveRouteController history;
  if (!history.open(route, 0) || !history.draft.move(0, 1, 1)) {
    return false;
  }

  header.at("parameters").at(1) = history.draft.record();
  EventCommandEditor editor(list);
  return editor.apply(0, header, {.movement = &history.draft}) == 0 && list == Json::array({header, second, gap, first, stop});
}

bool checkRouteStepIdentity() {
  using magic_enum::enum_integer;
  const auto wait = [](int frames) {
    return command(enum_integer(EventCode::Wait_del_Movement), {frames});
  };

  const auto stop = command(enum_integer(EventCode::Event_Dummy));
  const auto route = [&](int frames) {
    return command(enum_integer(EventCode::Set_Movement_Route), {0, {{"list", Json::array({wait(frames), wait(20), stop})}}});
  };

  const auto display = enum_integer(EventCode::Movement_Route_Step);
  for (const bool blank : {false, true}) {
    auto list = Json::array({route(10), command(display, {wait(10), "first"}), command(display, {wait(20), "second"}), stop});
    if (blank) {
      list.insert(list.begin() + 1, command(display));
    }

    const auto original = list;
    auto expected = list;
    expected.front() = route(20);
    expected.at(blank ? 2 : 1).at("parameters").front() = wait(20);
    EventCommandEditor editor(list);
    const int first = blank ? 2 : 1;
    if (editor.movementStep(0) != -1 || editor.movementStep(first) != 0 || editor.movementStep(first + 1) != 1 || (blank && editor.movementStep(1) != -1)) {
      return false;
    }

    list.at(first).at("parameters").front() = wait(30);
    if (editor.movementStep(first + 1) != -1) {
      return false;
    }

    list = original;
    if (editor.replace(1, route(20)) != 0 || list != expected || editor.replace(0, route(10)) != 0 || list != original) {
      return false;
    }
  }

  return true;
}

bool checkRepeatedRouteRows() {
  using magic_enum::enum_integer;
  const auto stop = command(enum_integer(EventCode::Event_Dummy));
  const auto wait = command(enum_integer(EventCode::Wait_del_Movement), {10});
  const auto header = command(enum_integer(EventCode::Set_Movement_Route), {0, {{"list", Json::array({wait, wait, stop})}, {"wait", true}}});
  const auto display = command(enum_integer(EventCode::Movement_Route_Step), {wait});
  auto edited = header;
  edited.at("parameters").at(1).at("wait") = false;
  const auto check = [&](const Json& extra, bool trim) {
    auto list = Json::array({header, display, display});
    list.insert(list.end(), extra.begin(), extra.end());
    list.push_back(stop);
    const auto original = list;
    EventCommandEditor model(list);
    if (model.replace(0, header) != 0 || list != original) {
      return false;
    }

    auto expected = trim ? Json::array({edited, display, display, stop}) : original;
    expected.front() = edited;
    return model.replace(0, edited) == 0 && list == expected;
  };

  auto imported = display;
  imported.at("indent") = nullptr;
  auto extended = display;
  extended.at("parameters").push_back("plugin");
  auto custom = display;
  custom.emplace("extension", true);
  return check({imported, imported}, true) && check({display}, false) && check({display, extended}, false) && check({display, custom}, false);
}

bool checkMovementRoute() {
  const Json step = {{"code", 36}, {"indent", nullptr}};
  const Json route = {{"list", Json::array({step, command(0)})}, {"repeat", false}, {"skippable", false}, {"wait", true}};
  const Json header = Json::array({0, route});
  const Json child = Json::array({step});
  const auto list = Json::array({command(205, header), command(505, child), command(0)});
  if (!validCommandParameters(205, header) || !validCommandParameters(505, child)) {
    return false;
  }

  const Json invalid = {{"code", 36}, {"indent", "bad"}};
  if (validCommandParameters(505, Json::array({invalid}))) {
    return false;
  }

  CommandRows rows;
  rows.parse(list);
  if (!rows.command(0) || rows.command(0) != rows.command(1) || rows.command(0)->code() != EventCode::Set_Movement_Route) {
    return false;
  }

  editor::CommandDocument document;
  document.load(list);
  return document.rows().selectionRow(1) == 0 && !document.line(0).runs.empty() && !document.line(1).runs.empty();
}

} // namespace

int main() {
  if (!checkStandaloneLabels()) {
    return 187;
  }

  if (!checkRouteHistory()) {
    return 186;
  }

  if (!checkEditTargets()) {
    return 185;
  }

  if (!checkChoiceTargets()) {
    return 184;
  }

  if (!checkChanges()) {
    return 183;
  }

  if (!checkMovementRoute() || !checkRouteStepIdentity() || !checkRepeatedRouteRows() || !checkRouteEdits() || !checkImportedRouteRows()) {
    return 182;
  }

  {
    auto scrolling = command(105, {3, false});
    Json page = Json::array({command(112), command(0), command(413), command(0)});
    page[1]["indent"] = 1;
    EventCommandEditor model(page);
    if (model.setMessage(1, scrolling, "A\nB\nC\nD\nE\n", true, false) != 1 || page.size() != 11 || model.messageText(1) != "A\nB\nC\nD\nE\n") {
      return 130;
    }

    for (int i = 2; i <= 7; ++i) {
      if (page[i]["code"] != 405 || page[i]["indent"] != 1) {
        return 131;
      }
    }

    page[1]["extra"] = 12;
    page[2]["parameters"].push_back("keep");
    scrolling["parameters"] = {8, true};
    if (model.setMessage(1, scrolling, "Changed\nSecond", false, false) != 1 || page.size() != 7 || page[1]["extra"] != 12 || page[2]["parameters"] != Json::array({"Changed", "keep"}) ||
        page[4]["code"] != 0 || page[5]["code"] != 413) {
      return 132;
    }

    page[3]["parameters"] = Json::array({false});
    const auto invalid = page;
    if (model.messageText(1) || model.setMessage(1, scrolling, "X", false, false) != -1 || page != invalid) {
      return 133;
    }
  }

  {
    Json page = Json::array({command(0)});
    EventCommandEditor model(page);
    auto header = command(101, {"Actor1", 3, 0, 2, "Name"});
    const auto text = "First\nSecond\n\nFourth\nLast";
    if (model.insert(0, command(112)) != 0 || model.setMessage(1, header, text, true, false) != -1 || page.size() != 4) {
      return 203;
    }

    if (model.setMessage(1, header, "First\r\nSecond", true, false) != 1 || model.messageText(1) != "First\nSecond" || page[3]["indent"] != 1) {
      return 204;
    }

    page[2]["extension"] = 9;
    page[3]["parameters"].push_back(42);
    page[1]["keep"] = 1;
    header["parameters"][3] = 0;
    if (model.setMessage(1, header, text, false, true) != 1 || model.messageText(1) != "First\nSecond\n\nFourth" || model.messageText(6) != "Last") {
      return 205;
    }

    if (page[1]["keep"] != 1 || page[2]["extension"] != 9 || page[3]["parameters"][1] != 42 || page[6]["parameters"] != header["parameters"] || page[7]["indent"] != 1 || page[8]["code"] != 0 ||
        page[9]["code"] != 413) {
      return 206;
    }

    if (model.setMessage(1, header, "", false, false) != 1 || model.messageText(1) != "" || model.messageText(3) != "Last") {
      return 207;
    }

    page[2]["parameters"] = nullptr;
    const auto broken = page;
    if (model.messageText(1) || model.setMessage(1, header, "unsafe", false, false) != -1 || page != broken) {
      return 208;
    }
  }

  {
    auto branch = Json::array({command(111, {0, 1, 0}), command(108, {"comment"}), command(0), command(411), command(355, {"script"}), command(0), command(412)});
    for (int i : {1, 2, 4, 5}) {
      branch[i]["indent"] = 1;
    }

    branch[4]["extension"] = "preserve";
    auto saved = branch;
    saved.push_back(command(0));
    auto preset = editor::commandPreset(saved.dump());
    if (!preset || *preset != branch || editor::commandPreset(branch.dump()) != preset) {
      return 200;
    }

    Json page = Json::array({command(0)});
    EventCommandEditor target(page);
    if (target.insert(0, command(112)) != 0 || target.insert(1, *preset) != 1 || target.elseRow(1) != 4 || page[5]["extension"] != "preserve" || page[5]["indent"] != 2 || page[6]["code"] != 0 ||
        page.size() != 11) {
      return 201;
    }

    if (editor::commandPreset("bad") || editor::commandPreset("[]") || editor::commandPreset(Json::array({command(0)}).dump()) || editor::commandPreset(Json::array({command(111)}).dump()) ||
        editor::commandPreset(Json::array({command(411)}).dump()) || editor::commandPreset(R"([{"code":108,"parameters":"bad"}])")) {
      return 202;
    }
  }

  auto end = command(0);
  end["extension"] = "preserved";
  Json list = Json::array({end});
  EventCommandEditor editor(list);
  if (editor.erase(0) || editor.move(0, 0) != -1 || !editor.copy(0).empty()) {
    return 1;
  }

  if (editor.insert(0, command(111, {0, 1, 0})) != 0 || editor.insert(1, command(112)) != 1 || list.size() != 7) {
    return 2;
  }

  auto custom = command(811, {3});
  custom["extension"] = {{"name", "test"}};
  if (editor.insert(2, custom) != 2 || list[2]["indent"] != 2 || editor.block(4).first != 1 || editor.block(6).last != 6) {
    return 3;
  }

  const auto nested = list;
  if (editor.move(0, 2) != -1 || list != nested || editor.move(4, 7) != 3 || list[3]["code"] != 112 || list[4]["indent"] != 1 || list[4]["extension"] != custom["extension"] || list.back() != end) {
    return 4;
  }

  if (editor.move(3, 1) != 1 || list != nested || !editor.erase(6) || list != Json::array({end})) {
    return 5;
  }

  {
    auto rows = nested;
    rows.insert(rows.begin() + 1, command(230, {10}));
    rows.at(1).at("indent") = 1;
    const auto original = rows;
    EventCommandEditor sequence(rows);
    if (sequence.move({.first = 1, .last = 4}, 0) != -1 || sequence.move({.first = 1, .last = 5}, 3) != -1 || rows != original) {
      return 211;
    }

    if (sequence.move({.first = 1, .last = 5}, 0) != 0 || rows.at(0).at("indent") != 0 || rows.at(2).at("indent") != 1 || rows.at(2).at("extension") != custom.at("extension") ||
        sequence.move({.first = 0, .last = 4}, 6) != 1 || rows != original) {
      return 212;
    }
  }

  // Cancel uses negative values for Branch (-2) and Disallow (-1), not indices.
  for (int cancel : {-2, -1, 0, 1, 2}) {
    const Json saved = Json::array({{"Yes", "No"}, cancel});
    ShowChoiceCommand loaded(0, saved);
    Json serialized = Json::array();
    loaded.serializeParameters(serialized);
    if (serialized != Json::array({{"Yes", "No"}, cancel == 2 ? -2 : cancel})) {
      return 121;
    }
  }

  const auto choices = command(102, {{"Yes", "No"}, -2, 0, 2, 0});
  if (editor.insert(1, choices) != 0 || editor.block(5).last != 7 || list[5]["code"] != 403 || list[3]["parameters"] != Json::array({1, "No"})) {
    return 6;
  }

  if (editor.insert(4, command(355, {"line 1\nline 2\n"})) != 4 || list[6]["code"] != 655 || list[5]["indent"] != 1) {
    return 7;
  }

  list[5]["extra"] = true;
  auto script = editor.merged(5);
  if (script["parameters"][0] != "line 1\nline 2\n") {
    return 8;
  }

  script["parameters"][0] = "new\r\ntext";
  if (editor.replace(5, script) != 4 || !list[5]["extra"] || list[5]["parameters"][0] != "text" || editor.merged(4)["parameters"][0] != "new\ntext") {
    return 9;
  }

  auto block = editor.copy(3);
  if (!editor.erase(1) || editor.insert(0, block) != 0 || editor.copy(0) != block || !editor.erase(0)) {
    return 10;
  }

  if (editor.insert(0, command(401, {"First\nSecond"})) != 0 || list[0]["code"] != 101 || editor.block(2).first != 0 || editor.merged(2)["parameters"][0] != "First\nSecond") {
    return 11;
  }

  if (editor.insert(3, command(401, {"Third"})) != 3 || editor.copy(3).size() != 4 || !editor.erase(1) || list != Json::array({end})) {
    return 12;
  }

  if (editor.insert(0, command(301, {0, 1, true, true})) != 0 || list[7]["code"] != 604 || !editor.erase(5)) {
    return 13;
  }

  if (editor.insert(0, command(301, {0, 1, false, false})) != 0 || editor.copy(0).size() != 1 || !editor.erase(0)) {
    return 14;
  }

  if (editor.insert(0, command(0)) != -1 || editor.insert(-1, custom) != -1 || editor.insert(0, Json::array({command(111)})) != -1 || editor.insert(0, command(102)) != -1 ||
      list != Json::array({end})) {
    return 15;
  }

  for (auto [header, continuation] : {std::pair{205, 505}, {302, 605}, {357, 657}, {108, 408}, {105, 405}}) {
    list = Json::array({command(header), command(continuation), command(continuation), end});
    if (editor.copy(2).size() != 3 || !editor.erase(1) || list != Json::array({end})) {
      return 16;
    }
  }

  if (editor.insert(0, choices) != 0 || editor.insert(4, custom) != 4) {
    return 17;
  }

  const auto original = list;
  if (editor.replace(0, command(102, {{"Yes"}, 0, 0, 2, 0})) != -1 || list != original) {
    return 18;
  }

  if (editor.replace(0, command(102, {{"Accept", "Decline", "Maybe"}, 0, 0, 2, 0})) != 0 || list[3]["parameters"][1] != "Decline" || list[4]["extension"] != custom["extension"] ||
      list[6]["parameters"][1] != "Maybe" || list[8]["code"] != 404) {
    return 19;
  }

  if (!editor.erase(0) || editor.insert(0, command(301, {0, 1, false, false})) != 0 || editor.replace(0, command(301, {0, 1, true, false})) != 0 || list[3]["code"] != 602 ||
      editor.replace(0, command(301, {0, 1, false, false})) != 0 || list.size() != 2) {
    return 20;
  }

  // A normal click folds/selects a single arm. End selects the final arm
  // backwards, Ctrl includes both arms, and Shift stops at a branch separator.
  auto nestedRow = [](int code) {
    auto row = command(code);
    row["indent"] = 1;
    return row;
  };

  list = Json::array({command(111), nestedRow(121), nestedRow(122), nestedRow(0), command(411), nestedRow(123), nestedRow(0), command(412), command(230), end});
  const auto branches = list;
  const auto reverseElse = editor.partnerSelection(4, true);
  if (reverseElse.first != 0 || reverseElse.last != 3 || editor.copy(reverseElse) != Json::array({list[1], list[2]}) || editor.partnerSelection(4, false).last != 7) {
    return 122;
  }

  if (editor.selection(1, 0).last != 7 || editor.selection(5, 7).first != 0 || editor.selection(2, 3).last != 2) {
    return 123;
  }

  list = Json::array({command(112), nestedRow(121), nestedRow(0), command(413), command(112), nestedRow(122), nestedRow(0), command(413), end});
  if (editor.selection(1, 5).first != 0 || editor.selection(5, 1).last != 7 || editor.copy(editor.selection(1, 5)).size() != 8) {
    return 124;
  }

  list = branches;
  const auto firstArm = editor.selection(0, 0);
  const auto lastArm = editor.selection(7, 7);
  if (firstArm.first != 0 || firstArm.last != 3 || lastArm.first != 4 || lastArm.last != 7 || editor.foldEnd(0) != 3 || editor.foldEnd(4) != 6 || editor.foldEnd(7) != 7) {
    return 21;
  }

  if (editor.copy(firstArm).size() != 2 || editor.copy(lastArm).size() != 1 || editor.copy(editor.selection(7, 7, true)).size() != 8) {
    return 22;
  }

  if (editor.copy(editor.selection(2, 1)) != editor.copy(firstArm) || editor.selection(2, 5).first != 5 || editor.selection(5, 2).last != 2) {
    return 23;
  }

  if (!editor.erase(lastArm) || list[4]["code"] != 411 || list[5]["code"] != 0 || list[6]["code"] != 412 || list.back() != end) {
    return 24;
  }

  if (editor.erase(editor.selection(4, 4)) || !editor.erase(firstArm) || list[1]["code"] != 0 || list[2]["code"] != 411) {
    return 25;
  }

  list = branches;
  if (editor.erase(editor.selection(3, 3)) || editor.erase(editor.selection(9, 9)) || !editor.erase(editor.selection(9, 5)) || list != Json::array({end})) {
    return 26;
  }

  if (editor.insert(0, choices) != 0 || editor.insert(2, custom) != 2 || editor.insert(5, custom) != 5 || editor.foldEnd(1) != 3 || editor.foldEnd(4) != 6) {
    return 27;
  }

  if (editor.previousArm(1).first != -1 || editor.partnerSelection(4, true).first != 1 || editor.partnerSelection(4, true).last != 3 || editor.partnerSelection(7, true).first != 4) {
    return 125;
  }

  if (editor.copy(editor.selection(4, 4)).size() != 1 || editor.copy(editor.selection(4, 4, true)).size() != 10 || !editor.erase(editor.selection(0, 0, true)) || list != Json::array({end})) {
    return 28;
  }

  // Every continuation belongs to the header, even when the last child is targeted.
  for (auto [head, child] : {std::pair{101, 401}, {105, 405}, {108, 408}, {205, 505}, {302, 605}, {355, 655}, {357, 657}}) {
    list = Json::array({command(112), nestedRow(0), command(413), command(head), command(child, {"first"}), command(child, {"second"}), end});
    CommandRows rows;
    rows.load(list);
    if (rows.selectionRow(4) != 3 || rows.selectionRow(5) != 3 || rows[3].last != 5 || rows.selectionRow(2) != 2) {
      return 180;
    }

    auto uneven = Json::array({command(child), command(head), nestedRow(child), command(child), end});
    rows.load(uneven);
    EventCommandEditor unevenEditor(uneven);
    if (rows.selectionRow(0) != 0 || rows.selectionRow(2) != 1 || rows.selectionRow(3) != 1 || rows.selectionRow(5) != -1 || unevenEditor.block(2).first != 1 || unevenEditor.foldEnd(1) != 3 ||
        unevenEditor.foldEnd(2) != 2) {
      return 181;
    }

    const auto before = list;
    if (editor.move(5, 1) != 1 || editor.block(3).first != 1 || editor.move(1, 2) != -1) {
      return 29;
    }

    for (int i = 1; i <= 3; ++i) {
      if (list[i]["indent"] != 1) {
        return 30;
      }
    }

    if (editor.move(3, 6) != 3 || list != before) {
      return 31;
    }
  }

  list = Json::array({command(111), nestedRow(111), command(0), nestedRow(411), command(0), nestedRow(412), nestedRow(0), command(412), end});
  list[2]["indent"] = list[4]["indent"] = 2;
  const auto inner = list;
  if (editor.elseRow(0) != -1 || editor.elseRow(1) != 3 || !editor.setElseBranch(0, true) || editor.elseRow(0) != 7 || list[8]["indent"] != 1 || list[8]["code"] != 0) {
    return 32;
  }

  if (!editor.setElseBranch(0, false) || list != inner || !editor.generated(3) || !editor.generated(5) || editor.generated(2)) {
    return 33;
  }

  list = Json::array({command(118), command(112), nestedRow(118), nestedRow(0), command(413), command(119), command(118), end});
  if (editor.previousArm(0).first != -1 || editor.previousArm(6).first != 0 || editor.previousArm(6).last != 5 || editor.previousArm(2).first != -1) {
    return 126;
  }

  if (editor.foldEnd(0) != 5 || editor.selection(0, 0, true).last != 5 || editor.copy(0).size() != 1 || editor.foldEnd(6) != 6) {
    return 34;
  }

  for (auto head : {choices, command(301, {0, 1, true, true}), command(112), command(111)}) {
    list = Json::array({end});
    if (editor.insert(0, head) != 0 || editor.block(int(list.size()) - 2).first != 0) {
      return 35;
    }

    for (int i = 1; i < int(list.size()) - 1; ++i) {
      if (list[i]["code"] == 0) {
        if (editor.erase(i) || editor.move(i, 0) != -1) {
          return 36;
        }
      } else if (!editor.generated(i) || editor.block(i).first != 0) {
        return 37;
      }
    }
  }

  list = Json::array({command(302, {0, 1, 0, 0, false}), command(605, {1, 2, 1, 70}), end});
  auto product = editor.merged(1);
  product["parameters"][3] = 75;
  product["parameters"][4] = true;
  if (editor.replace(1, product) != 1 || list[0]["parameters"] != Json::array({0, 1, 0, 0, true}) || list[1]["parameters"] != Json::array({1, 2, 1, 75})) {
    return 38;
  }

  list = Json::array({end});
  auto route = command(205, {-1, {{"list", Json::array({command(1), command(2), command(0)})}}});
  if (editor.insert(0, route) != 0 || list.size() != 4 || list[2]["code"] != 505) {
    return 39;
  }

  route["parameters"][1]["list"].erase(0);
  if (editor.replace(2, route) != 0 || list.size() != 3 || list[1]["parameters"][0]["code"] != 2) {
    return 40;
  }

  list = Json::array({end});
  auto plugin = command(357, {"sample", "test", "", {{"item", "potion"}}});
  if (editor.insert(0, plugin) != 0 || list.size() != 3 || list[1]["code"] != 657) {
    return 41;
  }

  plugin["parameters"][3]["item"] = "elixir";
  if (editor.replace(1, plugin) != 0 || list[1]["parameters"][0] != "item = elixir") {
    return 42;
  }

  return 0;
}
