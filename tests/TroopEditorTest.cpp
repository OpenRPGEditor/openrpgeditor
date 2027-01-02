#include "Editor/Database/TroopEditor.hpp"
#include "Database/Enums.hpp"
#include "Database/EventCode.hpp"
#include "Database/Globals.hpp"
#include "Database/SearchResult.hpp"
#include "Editor/Database/DatabaseCategory.hpp"
#include "Editor/Database/DatabasePageEditor.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Map/Commands/CommandView.hpp"
#include "Editor/Map/Commands/EventCommandDialog.hpp"
#include "Editor/Map/Commands/MoveRouteDialog.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <source_location>
#include <string_view>
#include <system_error>
#include <utility>

namespace {
namespace fs = std::filesystem;
using Json = editor::DatabasePages::Json;

void require(bool passed, std::source_location line = std::source_location::current()) {
  if (!passed) {
    std::fprintf(stderr, "Troop editor test failed at %u\n", line.line());
    std::exit(EXIT_FAILURE);
  }
}

void checkRouteReferences(const fs::path& data, glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  using enum glacier::render::InputEventType;
  using magic_enum::enum_integer;
  const Json right{{"code", enum_integer(EventCode::Move_Right)}};
  const Json down{{"code", enum_integer(EventCode::Move_Down)}};
  const Json stop{{"code", enum_integer(EventCode::Event_Dummy)}, {"parameters", Json::array()}};
  const Json route{{"list", Json::array({right, down, stop})}, {"repeat", false}, {"skippable", false}, {"wait", false}};
  const auto command = [](EventCode type, Json args) {
    return Json{{"code", magic_enum::enum_integer(type)}, {"indent", 0}, {"parameters", std::move(args)}};
  };

  const auto list = Json::array({
      command(EventCode::Set_Movement_Route, {0, route}),
      command(EventCode::Movement_Route_Step, {right, "first"}),
      command(EventCode::Movement_Route_Step, {down, "second"}),
      command(EventCode::Event_Dummy, Json::array()),
  });
  const Json common{{"id", 1}, {"name", "Movement"}, {"trigger", enum_integer(CommonEventTriggerType::Autorun)}, {"switchId", 1}, {"list", list}};
  const Json page{{"span", 1}, {"conditions", Json::object()}, {"list", list}};
  const Json member{{"enemyId", 1}, {"x", 320}, {"y", 240}, {"hidden", false}};
  const Json troop{{"id", 1}, {"name", "Movement"}, {"members", Json::array({member})}, {"pages", Json::array({page, page})}};
  std::error_code error;
  require(fs::create_directories(data, error));
  std::ofstream(data / "Troops.json") << Json::array({nullptr, troop});
  std::ofstream(data / "CommonEvents.json") << Json::array({nullptr, common});

  editor::MoveRouteDialog reference;
  reference.open(route, 0);
  renderer.beginFrame(theme);
  reference.render(renderer, theme);
  renderer.endFrame(false);
  const auto* ok = dynamic_cast<glacier::PushButton*>(reference.findChild("ok"));
  require(ok != nullptr);
  const auto confirm = glacier::util::rectCenter(ok->geometry());
  reference.reject();

  for (const bool battle : {false, true}) {
    editor::DatabasePageEditor host;
    host.pages().setDirectory(data);
    host.setGeometry({.width = 960, .height = 665});
    host.open(editor::categoryId(battle ? editor::DatabaseCategory::Troop : editor::DatabaseCategory::CommonEvent));
    auto* records = dynamic_cast<glacier::TableView*>(host.findChild("records"));
    require(records != nullptr);
    records->setFocused(true);
    const auto source = SearchResult::troopPage(1, 1, {}, 2);
    require(host.selectReference(1, 2, battle ? &source : nullptr));
    const auto* table = dynamic_cast<glacier::TableView*>(host.findChild(battle ? "pages/0/list" : "list"));
    require(table != nullptr && table->isFocused() && !records->isFocused() && table->selectedRow() == 0 && table->isRowSelected(2));
    const auto deleteSelected = [&] {
      require(host.handle({.type = KeyEnter}, {}) && host.commandEditor() != nullptr && host.commandEditor()->isOpen());
      renderer.beginFrame(theme);
      host.renderOverlay(renderer, theme);
      renderer.endFrame(false);
      require(host.handleEffects(renderer, {.type = KeyDelete}, {}));
      for (const auto type : {MouseDown, MouseUp}) {
        require(host.handleEffects(renderer, {.type = type, .x = confirm.x, .y = confirm.y, .button = 1}, confirm));
      }

      const auto& record = host.pages().document().at(1);
      const auto& saved = (battle ? record.at("pages").back() : record).at("list");
      require(saved.size() == 3 && saved.front().at("parameters").at(1).at("list") == Json::array({right, stop}) && saved.at(1) == list.at(1));
      require(!battle || record.at("pages").front() == page);
      host.undo(false);
      require(host.pages().document().at(1) == (battle ? troop : common) && !host.pages().isModified());
    };

    deleteSelected();
    host.undo(true);
    require(host.pages().isModified());
    host.undo(false);
    deleteSelected();
  }
}
} // namespace

int main() {
  using enum glacier::render::InputEventType;
  std::error_code ec;
  const auto root = fs::temp_directory_path(ec) / std::format("ore-troops-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  require(!ec && fs::create_directories(root / "data", ec));
  const auto data = root / "data";
  glacier::render::Renderer renderer({.backend = glacier::render::BackendType::Null, .initialWidth = 710, .initialHeight = 625});
  checkRouteReferences(root / "routes", renderer, glacier::Theme::glacier());
  std::ofstream(data / "Enemies.json") << R"([null,{"id":1,"name":"Bat"},null,null,{"id":4,"name":"Ogre"}])";
  std::ofstream(data / "System.json") << R"({"switches":["","Light","Torch"]})";
  std::ofstream(data / "Actors.json") << R"([null,null,null,{"id":3,"name":"Harold"}])";
  const auto file = data / "Troops.json";
  const auto doc = Json::parse(
      R"([null,{"id":1,"name":"First","members":[{"enemyId":1,"x":408,"y":312,"hidden":false,"extra":45}],"pages":[{"span":1,"conditions":{"turnA":1,"turnValid":true,"extra":37},"list":[{"code":108,"indent":0,"parameters":["Hello"]},{"code":0,"indent":0,"parameters":[]}],"pageData":"original"}]}])",
      nullptr, false);
  std::ofstream(file) << doc;
  editor::DatabasePages pages;
  pages.setDirectory(data);
  require(pages.select(7));
  bool editedActor = false;
  editor::TroopEditor view(pages, [&] {
    return editedActor ? editor::DatabasePages::Names{{3, "Draft Harold"}} : pages.constantNames("actors");
  });
  const glacier::Rect bounds{0, 0, 710, 625};
  view.setGeometry(bounds);
  view.setRecord("/1");
  const auto find = [&]<class T>(std::string_view id) {
    for (auto& item : view.children()) {
      auto* layout = dynamic_cast<glacier::JsonLayout*>(item.get());
      if (layout && layout->isVisible()) {
        if (auto* w = dynamic_cast<T*>(layout->widget(id))) {
          return w;
        }
      }
    }

    require(false);
    return static_cast<T*>(nullptr);
  };

  const auto clickAt = [&](glacier::Rect area) {
    const auto point = glacier::util::rectCenter(area);
    require(bounds.contains(point));
    for (auto type : {MouseMove, MouseDown, MouseUp}) {
      view.handle({.type = type, .x = point.x, .y = point.y, .button = 1}, bounds);
    }
  };

  const auto click = [&](std::string_view id) {
    clickAt(find.operator()<glacier::Widget>(id)->geometry());
  };

  const auto spin = [&](std::string_view id) {
    return find.operator()<glacier::SpinBox>(id);
  };

  click("pages/0/conditions");
  spin("turnA")->setValue(7);
  require(pages.reload());
  click("accept");
  require(!pages.isModified() && pages.document() == doc);
  click("cancel");
  click("pages/0/conditions");
  spin("turnA")->setValue(8);
  click("accept");
  require(pages.document().at(1).at("pages").at(0).at("conditions").at("turnA") == 8);
  require(pages.undo() && pages.document() == doc);
  view.refresh();
  require(pages.reload());
  spin("x")->setValue(209);
  require(!pages.isModified() && pages.document() == doc);
  spin("x")->setValue(211);
  require(pages.document().at(1).at("members").at(0).at("x") == 211);
  require(pages.undo() && pages.document() == doc);
  view.refresh();

  auto* enemies = find.operator()<glacier::TableView>("enemies");
  enemies->setSelectedRow(1);
  require(pages.select(6) && pages.set("/2", Json{{"name", "Slime"}}));
  require(pages.select(7));
  view.refresh();
  require(enemies->rowCount() == 3 && enemies->cellText(1, 0) == "0002" && enemies->cellText(1, 1) == "Slime");
  require(enemies->selectedRow() == 2 && enemies->cellText(2, 1) == "Ogre");
  click("addMember");
  require(pages.document().at(1).at("members").back().at("enemyId") == 4);
  require(pages.undo() && pages.document() == doc);
  require(pages.select(6) && pages.undo() && pages.select(7));
  view.refresh();
  require(enemies->selectedRow() == 1 && enemies->cellText(1, 0) == "0004");
  enemies->setSelectedRow(0);

  require(pages.select(6) && pages.set("/1/name", "Draft Bat"));
  require(pages.select(12) && pages.set("/switches/1", "Draft Light"));
  require(pages.select(7));
  editedActor = true;
  view.refresh();
  const std::string enemy(find.operator()<glacier::TableView>("enemies")->cellText(0, 1));
  click("pages/0/conditions");
  const auto light = find.operator()<glacier::ComboBox>("switchId")->currentText();
  const auto& options = find.operator()<glacier::ComboBox>("actorId")->items();
  require(!options.empty() && options.front().contains("Draft Harold"));
  require(enemy == "Draft Bat" && light.contains("Draft Light"));
  click("cancel");
  require(pages.select(6) && pages.undo());
  require(pages.select(12) && pages.undo());
  require(pages.select(7));
  editedActor = false;
  view.refresh();
  require(find.operator()<glacier::TableView>("enemies")->cellText(0, 1) == "Bat");
  click("pages/0/conditions");
  require(find.operator()<glacier::ComboBox>("switchId")->currentText().contains("Light"));
  require(!find.operator()<glacier::ComboBox>("switchId")->currentText().contains("Draft"));
  click("cancel");

  const auto& record = pages.document()[1];
  require(!pages.isModified());
  click("pages/0/conditions");
  click("accept");
  require(pages.document() == doc && !pages.isModified());

  constexpr std::string_view conditionPath = "/1/pages/0/conditions";
  const Json sparseConditions{{"enemyValid", true}, {"actorValid", true}, {"turnValid", true}, {"plugin", 42}};
  require(pages.set(conditionPath, sparseConditions));
  view.refresh();
  const auto summary = [&] {
    return std::string(find.operator()<glacier::PushButton>("pages/0/conditions")->text());
  };

  require(summary().contains("Enemy 1 HP ≤ 50%") && summary().contains("Actor 1 HP ≤ 50%"));
  const auto enabled = [&](std::string_view id) {
    return find.operator()<glacier::Widget>(id)->isEnabled();
  };

  click("pages/0/conditions");
  require(spin("enemyHp")->value() == 50 && spin("actorHp")->value() == 50);
  require(enabled("enemyIndex") && enabled("actorId") && enabled("turnA") && !enabled("switchId"));
  click("enemyValid");
  click("actorValid");
  click("turnValid");
  click("switchValid");
  require(!enabled("enemyIndex") && !enabled("enemyHp") && !enabled("actorId") && !enabled("actorHp"));
  require(!enabled("turnA") && !enabled("turnB") && enabled("switchId"));
  click("turnEnding");
  click("cancel");
  const auto currentConditions = [&] -> const Json& {
    return record.at("pages").front().at("conditions");
  };

  require(currentConditions() == sparseConditions);
  click("pages/0/conditions");
  click("accept");
  require(currentConditions() == sparseConditions);
  click("pages/0/conditions");
  spin("enemyHp")->setValue(60);
  click("accept");
  auto expected = sparseConditions;
  expected.update(Json{{"enemyHp", 60}, {"enemyIndex", 0}});
  require(currentConditions() == expected && summary().contains("Enemy 1 HP ≤ 60%"));
  require(pages.undo() && currentConditions() == sparseConditions);
  view.refresh();
  click("pages/0/conditions");
  spin("actorHp")->setValue(25);
  spin("turnB")->setValue(2);
  click("switchValid");
  click("accept");
  require(currentConditions().at("actorId") == 1 && currentConditions().at("actorHp") == 25);
  require(currentConditions().at("turnA") == 0 && currentConditions().at("turnB") == 2);
  require(currentConditions().at("switchId") == 1 && !currentConditions().contains("enemyIndex"));
  require(pages.undo() && currentConditions() == sparseConditions);
  require(pages.set("/1/pages/0/conditions/enemyIndex", std::numeric_limits<int>::max()));
  view.refresh();
  require(summary().contains("Enemy 2147483648 HP"));
  require(pages.undo() && pages.undo() && pages.document() == doc);
  view.refresh();

  require(pages.set("/1/pages/0/conditions/turnA", 12345));
  view.refresh();
  click("pages/0/conditions");
  require(spin("turnA")->value() == 12345);
  click("turnEnding");
  click("accept");
  const auto& imported = record.at("pages").front().at("conditions");
  require(imported.at("turnA") == 12345 && imported.at("turnEnding") == true);
  require(imported.size() == 4 && imported.at("extra") == 37);
  require(pages.undo() && pages.undo() && pages.document() == doc);
  view.refresh();

  click("pages/0/conditions");
  spin("turnA")->setValue(7);
  require(pages.set("/1/pages/0/conditions/turnA", 18));
  click("accept");
  require(!find.operator()<glacier::PushButton>("accept")->isEnabled());
  require(record.at("pages").front().at("conditions").at("turnA") == 18);
  require(view.handle({.type = KeyEscape}, bounds));
  require(find.operator()<glacier::PushButton>("pages/0/conditions")->text().contains("18"));
  require(pages.undo() && pages.document() == doc);
  view.refresh();

  int test = 0;
  view.battleTestRequested.connect([&](int id) {
    test = id;
  });

  const auto branch = Json::parse(
      R"([{"code":111,"indent":0,"parameters":[0,1,0]},{"code":0,"indent":1,"parameters":[]},{"code":412,"indent":0,"parameters":[]},{"code":0,"indent":0,"parameters":[]}])", nullptr, false);
  require(pages.set("/1/pages/0/list", branch));
  view.refresh();
  const auto* block = find.operator()<editor::CommandView>("pages/0/list");
  const int expanded = block->rowCount();
  clickAt(block->buttonRect(0));
  require(block->rowCount() < expanded);
  clickAt(block->buttonRect(0));
  require(block->rowCount() == expanded && record.at("pages").front().at("list") == branch);
  require(pages.undo() && pages.document() == doc);
  view.refresh();

  click("battleTest");
  require(test == 1);
  bool picker = false;
  view.imagePairRequested.connect([&](std::string a, std::string b, std::string, std::string) {
    picker = a == "battlebacks1" && b == "battlebacks2";
  });

  click("changeBackground");
  require(picker);
  const auto area = find.operator()<glacier::Widget>("members")->geometry();
  const auto center = glacier::util::rectCenter(area);
  const auto openMenu = [&] {
    for (const auto type : {MouseDown, MouseUp}) {
      require(view.handle({.type = type, .x = center.x, .y = center.y - 5, .button = 3}, bounds));
    }

    require(pages.document() == doc && !pages.isModified());
  };

  openMenu();
  require(view.handle({.type = KeyEscape}, bounds));
  openMenu();
  clickAt({.x = center.x + 20, .y = center.y + 10, .width = 2, .height = 2});
  require(record.at("members").front().at("hidden") == true);
  require(pages.undo() && pages.document() == doc);
  view.refresh();

  openMenu();
  clickAt({.x = center.x + 20, .y = center.y + 36, .width = 2, .height = 2});
  require(record.at("members").empty());
  require(pages.undo() && pages.document() == doc);
  view.refresh();

  for (const auto cancel : {KeyEscape, FocusLost, MouseMove, MouseLeave, MouseDown}) {
    view.handle({.type = MouseDown, .x = center.x, .y = center.y - 5, .button = 1}, bounds);
    view.handle({.type = MouseMove, .x = center.x + 50, .y = center.y + 10, .button = 1}, bounds);
    require(spin("x")->value() > 408 && !pages.isModified());
    view.handle({.type = MouseUp, .x = center.x + 50, .y = center.y + 10, .button = 3}, bounds);
    require(!pages.isModified());
    view.handle({.type = cancel, .x = center.x + 90, .y = center.y + 20, .button = 1, .leftButtonHeld = false}, bounds);
    view.handle({.type = MouseUp, .x = center.x + 90, .y = center.y + 20, .button = 1}, bounds);
    require(spin("x")->value() == 408 && spin("y")->value() == 312 && pages.document() == doc && !pages.isModified());
  }

  view.handle({.type = MouseDown, .x = center.x, .y = center.y - 5, .button = 1}, bounds);
  view.handle({.type = MouseMove, .x = center.x + 50, .y = center.y + 10, .button = 1}, bounds);
  require(pages.set("/1/members/0/x", 601));
  view.handle({.type = MouseUp, .x = center.x + 50, .y = center.y + 10, .button = 1}, bounds);
  require(spin("x")->value() == 601 && record.at("members").front().at("x") == 601);
  require(pages.undo() && pages.document() == doc);
  view.refresh();

  view.handle({.type = MouseDown, .x = center.x, .y = center.y - 5, .button = 1}, bounds);
  view.handle({.type = MouseMove, .x = center.x + 50, .y = center.y + 10, .button = 1}, bounds);
  require(!pages.isModified());
  view.handle({.type = MouseUp, .x = center.x + 50, .y = center.y + 10, .button = 1}, bounds);
  require(record["members"][0]["x"] > 408 && record["members"][0]["y"] > 312);
  require(pages.undo() && pages.document() == doc);
  view.refresh();
  click("addMember");
  click("autoName");
  require(record["members"].size() == 2 && record["name"] == "Bat*2");
  find.operator()<glacier::TableView>("enemies")->setSelectedRow(1);
  click("addMember");
  click("autoName");
  require(record["members"][2]["enemyId"] == 4 && record["name"] == "Bat*2, Ogre");
  click("hidden");
  require(record["members"][2]["hidden"] == true);
  spin("x")->setValue(201);
  require(record["members"][2]["x"] == 201);
  click("alignMembers");
  require(record["members"][2]["x"] > 408 && record["members"][0]["extra"] == 45);
  click("removeMember");
  require(record["members"].size() == 2);
  click("clearMembers");
  require(record["members"].empty());
  require(pages.undo());
  view.refresh();
  click("pages/0/conditions");
  spin("turnA")->setValue(4);
  click("cancel");
  require(record["pages"][0]["conditions"]["turnA"] == 1);
  click("pages/0/conditions");
  click("actorValid");
  click("switchValid");
  find.operator()<glacier::ComboBox>("switchId")->setCurrentIndex(1);
  spin("turnA")->setValue(4);
  click("accept");
  const auto& c = record["pages"][0]["conditions"];
  require(c["turnA"] == 4 && c["switchId"] == 2 && c["extra"] == 37 && c["actorValid"] == true);
  require(c.at("actorId") == 1 && c.at("actorHp") == 50);
  const auto* tabs = find.operator()<glacier::TabWidget>("pages");
  for (int index = 1; index <= 12; ++index) {
    clickAt(tabs->addButtonRect());
    require(tabs->currentIndex() == index && tabs->count() == index + 1);
  }

  const auto overflow = tabs->tabRect(0);
  require(overflow.x < tabs->geometry().x);
  clickAt(tabs->scrollButtonRect(false));
  require(tabs->tabRect(0).x > overflow.x && tabs->currentIndex() == 12);
  clickAt(tabs->scrollButtonRect(true));
  require(tabs->tabRect(0) == overflow && tabs->currentIndex() == 12);
  for (int index = 12; index > 0; --index) {
    require(pages.undo());
  }

  view.refresh();
  require(tabs->count() == 1 && tabs->currentIndex() == 0);
  click("copyPage");
  click("newPage");
  require(tabs->count() == 2 && tabs->currentIndex() == 1);
  find.operator()<glacier::ComboBox>("pages/0/span")->setCurrentIndex(2);
  require(record["pages"][1]["span"] == 2 && record["pages"][0]["span"] == 1);
  click("pastePage");
  require(record["pages"][0] == record["pages"][2]);
  const auto from = glacier::util::rectCenter(tabs->tabRect(1));
  const auto to = glacier::util::rectCenter(tabs->tabRect(0));
  view.handle({.type = MouseDown, .x = from.x, .y = from.y, .button = 1, .leftButtonHeld = true}, bounds);
  view.handle({.type = MouseMove, .x = to.x, .y = to.y, .leftButtonHeld = true}, bounds);
  view.handle({.type = MouseUp, .x = to.x, .y = to.y, .button = 1}, bounds);
  require(tabs->currentIndex() == 0);
  clickAt(tabs->tabRect(2));
  require(tabs->currentIndex() == 2);
  require(record["pages"][0]["span"] == 2 && record["pages"][1]["span"] == 1);
  click("clearPage");
  require(record["pages"][2]["list"].size() == 1 && record["pages"][2]["pageData"] == "original");
  click("deletePage");
  require(tabs->currentIndex() == 1);
  std::string command;
  view.commandRequested.connect([&](std::string key, int index, bool insert) {
    command = std::format("{}/{}{}", key, index, insert ? "/new" : "");
  });

  auto* commands = find.operator()<glacier::TableView>("pages/0/list");
  commands->setFocused(true);
  view.handle({.type = KeyEnter}, bounds);
  require(command == "/1/pages/1/list/0");
  require(view.handle({.type = KeyInput, .key = glacier::Key::Insert}, bounds));
  require(command == "/1/pages/1/list/0/new");
  const auto watch = pages.watchList("/1/pages/1/list");
  require(watch.valid() && !pages.watchList("/1/pages/1/span").valid());
  require(pages.set("/1/pages/0/span", 0) && watch.valid() && pages.undo() && watch.valid());
  require(pages.set("/1/pages/1/extra", true) && watch.valid() && pages.undo() && watch.valid());
  const auto beforeCut = record.at("pages");
  require(view.handle({.type = KeyCut}, bounds));
  require(!watch.valid() && record.at("pages").at(1).at("list").size() == 1 && commands->isFocused());
  require(view.handle({.type = KeyPaste}, bounds) && record.at("pages") == beforeCut);
  view.handle({.type = KeyDelete}, bounds);
  require(record["pages"][1]["list"].size() == 1);
  click("deletePage");
  click("deletePage");
  require(tabs->count() == 1 && record["pages"].size() == 1);
  require(pages.save() && pages.reload());
  require(pages.document()[1]["members"].size() == 2);
  editor::DatabasePageEditor host;
  host.pages().setDirectory(data);
  host.setGeometry({0, 0, 960, 665});
  host.open(7);
  auto* battle = dynamic_cast<glacier::PushButton*>(host.findChild("battleTest"));
  auto* list = dynamic_cast<glacier::TableView*>(host.findChild("pages/0/list"));
  auto* advanced = dynamic_cast<glacier::CheckBox*>(host.findChild("advanced"));
  require(battle && list && advanced && advanced->isVisible());
  int troopId{};
  host.battleTestRequested.connect([&](int id) {
    troopId = id;
  });

  const auto pos = glacier::util::rectCenter(battle->geometry());
  for (auto type : {MouseMove, MouseDown, MouseUp}) {
    host.handle({.type = type, .x = pos.x, .y = pos.y, .button = 1}, pos);
  }

  require(troopId == 1);
  list->setFocused(true);
  list->setSelectedRow(-1);
  host.handle({.type = KeyEnter}, {});
  require(!host.editingEffects());
  list->setSelectedRow(0);
  host.handle({.type = KeyEnter}, {});
  require(host.editingEffects());
  host.open(12);
  require(!host.editingEffects() && !host.pages().isModified());

  // Use unsaved data from both database tabs and select the second troop slot.
  host.open(editor::categoryId(editor::DatabaseCategory::Enemy));
  require(host.pages().set("/1/name", "Draft Bat"));
  host.open(editor::categoryId(editor::DatabaseCategory::Troop));
  const auto operand = Json::array({
      1,
      1,
      magic_enum::enum_integer(VariableControlOperation::Set),
      magic_enum::enum_integer(VariableControlOperand::Game_Data),
      magic_enum::enum_integer(GameDataType::Enemy),
      1,
      magic_enum::enum_integer(EnemyDataSource::HP),
  });
  require(host.pages().set("/1/pages/0/list/0", Json{{"code", magic_enum::enum_integer(EventCode::Control_Variables)}, {"indent", 0}, {"parameters", operand}}));
  host.open(editor::categoryId(editor::DatabaseCategory::Troop));
  list = dynamic_cast<glacier::TableView*>(host.findChild("pages/0/list"));
  require(list != nullptr && list->cellText(0, 1).contains("#2 Draft Bat"));
  list->setFocused(true);
  list->setSelectedRow(0);
  host.handle({.type = KeyEnter}, {});
  auto* dialog = host.commandEditor();
  require(dialog != nullptr && dialog->isOpen());
  const auto* member = dynamic_cast<glacier::ComboBox*>(dialog->findChild("dataTarget"));
  require(member != nullptr && member->isVisible() && member->currentText() == "#2 Draft Bat");
  dialog->reject();
  require(host.pages().document().at(1).at("pages").front().at("list").front().at("parameters") == operand);

  const auto importedData = root / "imported" / "data";
  require(fs::create_directories(importedData, ec));
  std::ofstream(importedData / "Troops.json") << doc;
  std::ofstream(importedData / "Enemies.json") << R"([null,{"id":1,"name":"Bat"},null,null,{"id":1,"name":"Ogre"}])";
  pages.setDirectory(importedData);
  require(pages.select(7));
  view.setRecord("/1");
  require(enemies->rowCount() == 2 && enemies->cellText(0, 1) == "Bat" && enemies->cellText(1, 0) == "0004");
  enemies->setSelectedRow(1);
  click("addMember");
  click("autoName");
  const auto& troop = pages.document().at(1);
  require(troop.at("members").back().at("enemyId") == 4 && troop.at("name") == "Bat, Ogre");
  click("pages/0/conditions");
  const auto& targets = find.operator()<glacier::ComboBox>("enemyIndex")->items();
  require(targets.size() == 2 && targets.front().contains("Bat") && targets.back().contains("Ogre"));
  click("cancel");
  require(pages.undo() && pages.undo() && pages.document() == doc);

  auto sparse = doc;
  auto unnumbered = doc.at(1);
  unnumbered.erase("id");
  sparse.emplace_back(nullptr);
  sparse.push_back(unnumbered);
  std::ofstream(importedData / "Troops.json") << sparse;
  require(pages.reload());
  view.setRecord("/3");
  int requestedSlot{};
  view.battleTestRequested.connect([&](int slot) {
    requestedSlot = slot;
  });

  click("battleTest");
  require(requestedSlot == 3 && pages.document() == sparse && !pages.isModified());
  requestedSlot = 0;
  require(pages.reload());
  click("battleTest");
  require(requestedSlot == 0);
  click("battleTest");
  require(requestedSlot == 3);

  const auto group = Json::parse(R"({
    "members":[{"enemyId":1},{"enemyId":4},{"enemyId":1,"custom":"last"}],
    "pages":[
      {"conditions":{"enemyValid":true,"enemyIndex":2,"enemyHp":60},"list":[{"code":335,"indent":0,"parameters":[2]}]},
      {"conditions":{"enemyValid":true,"enemyIndex":1},"list":[{"code":336,"indent":1,"parameters":[1,4]}]}
    ]
  })",
                                 nullptr, false);
  require(pages.set("/3", group));
  view.refresh();
  spin("index")->setValue(2);
  click("removeMember");
  const auto& reduced = pages.document().at(3);
  require(reduced.at("members").size() == 2 && reduced.at("members").back().at("custom") == "last");
  const auto& battlePages = reduced.at("pages");
  require(battlePages.front().at("conditions").at("enemyIndex") == 1);
  require(battlePages.front().at("list").front().at("parameters").front() == 1);
  require(battlePages.back().at("conditions").at("enemyIndex") == 2);
  require(battlePages.back().at("list").front().at("parameters") == Json::array({2, 4}));
  click("pages/0/conditions");
  require(find.operator()<glacier::ComboBox>("enemyIndex")->currentIndex() == 1);
  click("cancel");
  const auto afterRemoval = reduced;
  require(pages.undo() && pages.document().at(3) == group);
  require(pages.undo(true) && pages.document().at(3) == afterRemoval);

  std::ofstream(importedData / "Skills.json") << R"([null,{"id":1,"scope":1}])";
  const auto actions = Json::parse(R"([
    {"code":339,"indent":0,"parameters":[1,4,1,2]},
    {"code":339,"indent":0,"parameters":[0,2,1,2]}
  ])",
                                   nullptr, false);
  require(pages.undo() && pages.set("/3/pages/0/list", actions));
  view.refresh();
  spin("index")->setValue(2);
  click("removeMember");
  const auto& opponent = pages.document().at(3).at("pages").front().at("list");
  require(opponent.front().at("parameters") == Json::array({1, 4, 1, 1}));
  require(opponent.back().at("parameters") == Json::array({0, 1, 1, 2}));
  require(pages.undo() && pages.document().at(3).at("pages").front().at("list") == actions);

  require(pages.select(2) && pages.set("/1/scope", 7) && pages.select(7));
  view.refresh();
  spin("index")->setValue(2);
  click("removeMember");
  const auto& ally = pages.document().at(3).at("pages").front().at("list");
  require(ally.front().at("parameters") == Json::array({1, 4, 1, 2}));
  require(ally.back().at("parameters") == Json::array({0, 1, 1, 1}));
  require(pages.undo() && pages.document().at(3).at("pages").front().at("list") == actions);

  fs::remove_all(root, ec);
}
