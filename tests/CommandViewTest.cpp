#include "Editor/Map/Commands/CommandView.hpp"
#include "Database/CommandPairs.hpp"
#include "Database/CommandRows.hpp"
#include "Database/EventCode.hpp"
#include "Editor/Map/Commands/CommandDocument.hpp"
#include "Editor/Map/Commands/EventCommands.hpp"
#include "glacier/core/Font.hpp"
#include "glacier/core/Types.hpp"
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <utility>
#include <vector>

namespace {
using Json = nlohmann::ordered_json;
constexpr int LINES = 4;

Json command(EventCode code, Json parameters) {
  return {{"code", std::to_underlying(code)}, {"indent", 0}, {"parameters", std::move(parameters)}};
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
  return view.selectedRow() == 0 && view.isRowSelected(LINES) && view.firstVisibleRow() == 0;
}
} // namespace

int main(int argc, char** argv) {
  auto& fonts = glacier::FontManager::current();
  if (argc != 2 || !fonts.registerFont({.family = "M+ 1m", .assetPath = argv[1]})) {
    return 2;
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

  return 0;
}
