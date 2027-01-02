#include "Editor/Map/Commands/CommandView.hpp"
#include "Database/CommandPairs.hpp"
#include "Database/CommandParser.hpp"
#include "Database/CommandRows.hpp"
#include "Database/Database.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/Enums.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Globals.hpp"
#include "Database/RecordNameChange.hpp"
#include "Database/TrackedVector.hpp"
#include "Editor/Map/Commands/CommandController.hpp"
#include "Editor/Map/Commands/CommandDocument.hpp"
#include "Editor/Map/Commands/EventCommands.hpp"
#include "glacier/core/Font.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include <algorithm>
#include <cstddef>
#include <fstream>
#include <magic_enum/magic_enum.hpp>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <print>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using Json = nlohmann::ordered_json;
constexpr int LINES = 4;

Json command(EventCode code, Json parameters) {
  return {{"code", magic_enum::enum_integer(code)}, {"indent", 0}, {"parameters", std::move(parameters)}};
}

Json parameters(EventCode code) {
  if (code == EventCode::Show_Text) {
    return {"", 0, 0, 2};
  }

  if (code == EventCode::Show_Scrolling_Text) {
    return {2, false};
  }

  if (code == EventCode::Shop_Processing) {
    return {0, 1, 0, 0, false};
  }

  if (code == EventCode::Shop_Processing_Good) {
    return {1, 2, 1, 70};
  }

  if (code == EventCode::Plugin_Command_del_MZ) {
    return {"Sample", "Set", "Set", {{"item", "Potion"}}};
  }

  if (code == EventCode::Movement_Route_Step) {
    return {command(EventCode::Move_Down, Json::array())};
  }

  if (code == EventCode::Set_Movement_Route) {
    Json steps = Json::array();
    for (int line = 0; line < LINES; ++line) {
      steps.push_back(command(EventCode::Move_Down, Json::array()));
    }

    steps.push_back(command(EventCode::Event_Dummy, Json::array()));
    return {0, {{"list", steps}, {"repeat", false}, {"skippable", false}, {"wait", true}}};
  }

  return {"Line"};
}

bool checkTroopLabels() {
  Database database(".", "", "", false, Database::Purpose::CommandFormatting);
  database.system.emplace();
  constexpr auto increase = magic_enum::enum_integer(QuantityChangeOp::Increase);
  constexpr auto constant = magic_enum::enum_integer(QuantityChangeSource::Constant);
  auto list = Json::array({
      command(EventCode::Change_Enemy_HP, {1, increase, constant, 100, false}),
      command(EventCode::Change_Enemy_MP, {1, increase, constant, 5}),
      command(EventCode::Change_Enemy_TP, {1, increase, constant, 8}),
      command(EventCode::Change_Enemy_State, {1, magic_enum::enum_integer(PartyMemberOperation::Add), 1}),
      command(EventCode::Enemy_Recover_All, {1}),
      command(EventCode::Enemy_Appear, {1}),
      command(EventCode::Enemy_Transform, {1, 1}),
      command(EventCode::Show_Battle_Animation, {1, 1, false}),
      command(EventCode::Force_Action, {magic_enum::enum_integer(SubjectComparisonSource::Enemy), 1, 1, -1}),
      command(EventCode::Control_Variables,
              {
                  1,
                  1,
                  magic_enum::enum_integer(VariableControlOperation::Set),
                  magic_enum::enum_integer(VariableControlOperand::Game_Data),
                  magic_enum::enum_integer(GameDataType::Enemy),
                  1,
                  magic_enum::enum_integer(EnemyDataSource::HP),
              }),
      command(EventCode::Conditional_Branch, {magic_enum::enum_integer(ConditionType::Enemy), 1, magic_enum::enum_integer(EnemyConditionType::Appeared)}),
      command(EventCode::End, Json::array()),
      command(EventCode::Enemy_Recover_All, {-1}),
  });
  const auto original = list;
  editor::CommandController controller;
  editor::CommandView view;
  controller.setTroopMembers({"Bat", "Ogre"});
  controller.bind(view, list);
  const auto matches = [&](std::string_view label) {
    if (view.rowCount() != static_cast<int>(list.size()) || !view.cellText(view.rowCount() - 1, 1).contains("Entire Troop")) {
      return false;
    }

    for (int row = 0; row < view.rowCount() - 2; ++row) {
      if (!view.cellText(row, 1).contains(label)) {
        return false;
      }
    }

    return true;
  };

  if (!matches("#2 Ogre")) {
    return false;
  }

  editor::CommandController other;
  editor::CommandView independent;
  other.bind(independent, list);
  controller.setTroopMembers({"Bat", "Wolf"});
  if (!matches("#2 Wolf") || independent.cellText(0, 1).contains("Ogre") || independent.cellText(0, 1).contains("Wolf")) {
    return false;
  }

  controller.setTroopMembers({});
  return matches("#2") && !view.cellText(0, 1).contains("Wolf") && list == original;
}

bool checkGameDataLabels() {
  Database database(".", "", "", false, Database::Purpose::CommandFormatting);
  database.documents = std::make_shared<rpgm::DatabaseDocuments>("data");
  database.system.emplace();
  auto list = Json::array();
  const auto add = [&](int category, int value, int property) {
    list.push_back(
        command(EventCode::Control_Variables, {1, 2, magic_enum::enum_integer(VariableControlOperation::Set), magic_enum::enum_integer(VariableControlOperand::Game_Data), category, value, property}));
  };
  constexpr int extension = 947;
  add(magic_enum::enum_integer(GameDataType::Character), -1, magic_enum::enum_integer(CharacterDataSource::Map_X));
  add(magic_enum::enum_integer(GameDataType::Last), magic_enum::enum_integer(LastDataSource::Last_Target_Actor_ID), 0);
  add(magic_enum::enum_integer(GameDataType::Actor), 1, extension);
  add(magic_enum::enum_integer(GameDataType::Enemy), 0, extension);
  add(magic_enum::enum_integer(GameDataType::Character), -1, extension);
  add(magic_enum::enum_integer(GameDataType::Other), extension, 0);
  add(magic_enum::enum_integer(GameDataType::Last), extension, 0);
  add(extension, 1, 0);
  const auto original = list;
  editor::CommandController controller;
  editor::CommandView view;

  controller.bind(view, list);
  if (original != list || view.rowCount() != 8 || !view.cellText(0, 1).contains("Map X") || !view.cellText(1, 1).contains("Last Target Actor ID")) {
    return false;
  }

  for (int row = 2; row < view.rowCount(); ++row) {
    if (!view.cellText(row, 1).contains("#947")) {
      return false;
    }
  }

  return view.cellText(7, 1).contains("Game Data #947");
}

bool checkSystemLabels() {
  Database database(".", "", "", false, Database::Purpose::CommandFormatting);
  database.documents = std::make_shared<rpgm::DatabaseDocuments>("data");
  database.system.emplace();
  const auto file = rpgm::files::dataFile("data", rpgm::files::SYSTEM);
  Json names{{"switches", {"", "Door"}}, {"variables", {"", "Count"}}};
  rpgm::syncSystemNames(file, names);
  const auto door = command(EventCode::Control_Switches, {1, 1, magic_enum::enum_integer(ValueControl::ON)});
  const auto count = command(EventCode::Control_Variables, {1, 1, magic_enum::enum_integer(VariableControlOperation::Set), magic_enum::enum_integer(VariableControlOperand::Constant), 5});
  const auto list = Json::array({door, count});
  editor::CommandDocument document;
  document.load(list);
  std::vector<int> changed;
  document.onLineChanged([&](int row) {
    changed.push_back(row);
  });
  const auto contains = [&](int row, std::string_view label) {
    return std::ranges::any_of(document.line(row).runs, [label](const auto& run) {
      return run.text.contains(label);
    });
  };

  {
    const rpgm::RecordNameBatch batch;
    names.at("switches").at(1) = "Gate";
    rpgm::syncSystemNames(file, names);
    if (!changed.empty() || !contains(0, "Door")) {
      return false;
    }
  }

  if (changed != std::vector{0} || !contains(0, "Gate") || !contains(1, "Count")) {
    return false;
  }

  changed.clear();
  names.at("variables").at(1) = "Score";
  rpgm::syncSystemNames(file, names);
  rpgm::syncSystemNames(file, names);
  return changed == std::vector{1} && contains(1, "Score") && contains(0, "Gate");
}

bool checkLiveNames() {
  Database database(".", "", "", false, Database::Purpose::CommandFormatting);
  database.documents = std::make_shared<rpgm::DatabaseDocuments>("data");
  const auto animations = rpgm::files::dataFile("data", rpgm::files::ANIMATIONS);
  const auto events = rpgm::files::dataFile("data", rpgm::files::COMMON_EVENTS);
  rpgm::syncRecordName(animations, 2, "Spark");
  const auto effect = command(EventCode::Show_Animation, {0, 2, false});
  auto nested = effect;
  nested.at("indent") = 1;
  auto list = Json::array({effect, command(EventCode::Loop, Json::array()), nested, command(EventCode::Repeat_Above, Json::array()), command(EventCode::Event_Dummy, Json::array())});
  const auto original = list;
  editor::CommandController controller;
  {
    editor::CommandView view;
    controller.bind(view, list);
    if (!view.cellText(0, 1).contains("Spark") || !view.cellText(2, 1).contains("Spark")) {
      return false;
    }

    controller.toggle(view, list, 1);
    const int folded = view.rowCount();
    view.setSelectionRange(0, 1);
    rpgm::syncRecordName(events, 2, "Other");
    if (std::cmp_greater_equal(folded, list.size()) || !view.cellText(0, 1).contains("Spark")) {
      return false;
    }

    rpgm::syncRecordName(animations, 2, "Flash");
    if (view.rowCount() != folded || !view.cellText(0, 1).contains("Flash") || !view.isRowSelected(0) || !view.isRowSelected(1)) {
      return false;
    }

    controller.toggle(view, list, 1);
    if (!view.cellText(2, 1).contains("Flash")) {
      return false;
    }

    {
      const rpgm::RecordNameBatch batch;
      rpgm::syncRecordName(animations, 2, std::nullopt);
      rpgm::syncRecordName(animations, 2, "Glow");
      if (!view.cellText(2, 1).contains("Flash")) {
        return false;
      }
    }

    if (!view.cellText(0, 1).contains("Glow") || !view.cellText(2, 1).contains("Glow")) {
      return false;
    }
  }

  rpgm::syncRecordName(animations, 2, "Spark");
  return original == list;
}

bool checkGroup(rpgm::CommandPairs::Pair pair) {
  auto list = Json::array({command(pair.parent, parameters(pair.parent))});
  for (int line = 0; line < LINES; ++line) {
    list.push_back(command(pair.child, parameters(pair.child)));
  }

  constexpr int next = LINES + 1;
  list.push_back(command(EventCode::Wait, {5}));
  const editor::EventCommandEditor model(list);
  editor::CommandDocument document;
  document.load(list);
  editor::CommandView view;
  view.setHeaderVisible(false);
  view.setGeometry({.width = 400, .height = view.rowHeight() * 2});
  std::vector<int> visible;
  for (int row = 0; row <= next; ++row) {
    visible.push_back(row);
    view.append(std::to_string(row + 1), false, false, 0);
  }

  const CommandRows& rows = document.rows();
  view.setModel(rows, visible);
  view.scrollToRow(next);
  const auto hit = view.rowRect(LINES);
  const glacier::Vec2 pointer{.x = hit.x + 100, .y = hit.y + (hit.height / 2)};
  view.selectGroup(view.rowAt(pointer));
  if (view.selectedRow() != 0 || !view.isRowSelected(LINES) || view.isRowSelected(next)) {
    return false;
  }

  const auto range = model.block(view.selectedRow());
  if (view.rowAt(pointer) != LINES || range.first != 0 || range.last != LINES || model.copy(range).size() != next) {
    return false;
  }

  view.selectGroup(view.adjacentRow(1));
  if (view.selectedRow() != next || view.isRowSelected(LINES)) {
    return false;
  }

  view.selectGroup(view.adjacentRow(-1));
  if (view.selectedRow() != 0 || !view.isRowSelected(LINES) || view.firstVisibleRow() != 0) {
    return false;
  }

  editor::CommandController controller;
  controller.bind(view, list);
  if (editor::CommandController::navigation({.type = glacier::render::InputEventType::KeyInput, .control = true, .key = glacier::Key::PageDown})) {
    return false;
  }

  const auto page = [&](glacier::Key key, bool shift = false) {
    const glacier::render::InputEvent event{.type = glacier::render::InputEventType::KeyInput, .shift = shift, .key = key};
    if (!editor::CommandController::navigation(event)) {
      return false;
    }

    controller.navigate(model, view, event);
    return true;
  };

  if (!page(glacier::Key::PageDown) || view.selectedRow() != next || !page(glacier::Key::PageUp, true) || view.selectedRow() != 0 || !view.isRowSelected(next) || !view.isRowSelected(LINES)) {
    return false;
  }

  controller.toggle(view, list, 0);
  if (view.rowCount() != 2 || view.ownerRow(1) != 1 || !page(glacier::Key::PageDown) || view.selectedRow() != 1 || !page(glacier::Key::PageUp) || view.selectedRow() != 0) {
    return false;
  }

  controller.toggle(view, list, 0);
  return view.rowCount() == next + 1 && view.ownerRow(LINES) == 0;
}

bool checkSpeaker() {
  editor::CommandDocument document;
  document.load(Json::array({command(EventCode::Show_Text, {"", 0, 0, 2, "Captain\nCeleste"}), command(EventCode::Next_Text, {"On deck"})}));
  const auto text = [&](int row) {
    std::string label;
    for (const auto& run : document.line(row).runs) {
      label += run.text;
    }

    return label;
  };

  return text(0).contains("Captain Celeste") && text(1).contains("On deck") && document.line(1).step == 2;
}

bool checkRoute(const Json& group) {
  editor::CommandDocument document;
  document.load(group);
  const auto& rows = document.rows();
  const auto* parent = rows.command(0);
  if (parent == nullptr || parent->code() != EventCode::Set_Movement_Route || !std::cmp_equal(rows.rowCount(), group.size())) {
    return false;
  }

  for (int row = 0; row < rows.rowCount(); ++row) {
    const auto& line = document.line(row);
    if (rows.selectionRow(row) != 0 || rows.command(row) != parent || line.runs.empty() || line.step != row + 1) {
      return false;
    }
  }

  TrackedVector<std::shared_ptr<IEventCommand>> commands;
  CommandRows::parseList(group, commands);
  auto saved = Json::array();
  CommandParser::serialize(saved, commands);
  return saved == group;
}

bool checkCommonEvents(const char* path) {
  const auto events = Json::parse(std::ifstream(path), nullptr, false);
  if (!events.is_array()) {
    return false;
  }

  constexpr auto route = magic_enum::enum_integer(EventCode::Set_Movement_Route);
  constexpr auto step = magic_enum::enum_integer(EventCode::Movement_Route_Step);
  std::size_t routes = 0;
  std::size_t records = 0;
  std::size_t empty = 0;
  for (const auto& event : events) {
    const auto list = event.find("list");
    if (list == event.end() || !list->is_array()) {
      continue;
    }

    for (auto first = list->begin(); first != list->end();) {
      const auto code = first->find("code");
      if (code == first->end() || *code != route) {
        if (code != first->end() && *code == step) {
          return false;
        }

        ++first;
        continue;
      }

      auto end = first + 1;
      while (end != list->end() && end->contains("code") && end->at("code") == step) {
        ++end;
      }

      const Json group(first, end);
      if (!checkRoute(group)) {
        std::println("Invalid route in common event {} at step {}", event.value("id", 0), first - list->begin() + 1);
        return false;
      }

      ++routes;
      if (group.size() == 1) {
        ++empty;
      }

      records += group.size();
      first = end;
    }
  }

  std::println("{} routes, {} without continuation rows, {} records", routes, empty, records);
  return routes != 0;
}
} // namespace

int main(int argc, char** argv) {
  if (argc == 3 && std::string_view(argv[1]) == "--common-events") {
    return checkCommonEvents(argv[2]) ? 0 : 5;
  }

  auto& fonts = glacier::FontManager::current();
  if (argc != 2 || !fonts.registerFont({.family = "M+ 1m", .assetPath = argv[1]})) {
    return 2;
  }

  if (!checkLiveNames() || !checkSystemLabels() || !checkTroopLabels() || !checkGameDataLabels()) {
    return 8;
  }

  if (!checkSpeaker()) {
    return 7;
  }

  const editor::CommandView events;
  auto font = editor::CommandView::defaultCommandFont();
  if (font.family != "M+ 1m" || fonts.shape("iiii", font).totalAdvance != fonts.shape("WWWW", font).totalAdvance) {
    return 3;
  }

  const float height = events.rowHeight();
  font.pointSize = 24;
  editor::CommandView::setDefaultCommandFont(font);
  const editor::CommandView common;
  if (events.rowHeight() <= height || common.rowHeight() != events.rowHeight()) {
    return 4;
  }

  font.pointSize = 14;
  editor::CommandView::setDefaultCommandFont(font);

  for (const auto& pair : rpgm::CommandPairs::REGISTRATIONS) {
    if (pair.role == rpgm::CommandPairs::Role::Continuation && !checkGroup(pair)) {
      return 1;
    }
  }

  const Json stop = {{"code", magic_enum::enum_integer(EventCode::Event_Dummy)}, {"parameters", Json::array()}};
  const Json route = {{"list", Json::array({stop})}, {"repeat", false}, {"skippable", false}, {"wait", true}};
  if (!checkRoute(Json::array({command(EventCode::Set_Movement_Route, {-1, route})}))) {
    return 6;
  }

  return 0;
}
