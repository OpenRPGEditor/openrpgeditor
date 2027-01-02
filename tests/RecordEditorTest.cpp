#include "Editor/Database/RecordEditor.hpp"
#include "Database/EventCode.hpp"
#include "Database/Globals.hpp"
#include "Editor/Database/DatabaseCategory.hpp"
#include "Editor/Database/DatabaseCommandController.hpp"
#include "Editor/Database/DatabasePageEditor.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/EffectList.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include "Editor/Map/Commands/CommandPicker.hpp"
#include "Editor/Map/Commands/CommandView.hpp"
#include "Editor/Map/Commands/EventCommandDialog.hpp"
#include "glacier/core/ClipboardManager.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"
#include "glacier/widgets/input/Slider.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <memory>
#include <optional>
#include <source_location>
#include <string>
#include <string_view>
#include <utility>

namespace {
namespace fs = std::filesystem;
using Json = editor::DatabasePages::Json;

void require(bool passed, std::source_location line = std::source_location::current()) {
  if (!passed) {
    std::fprintf(stderr, "Record editor test failed at %u\n", line.line());
    std::exit(EXIT_FAILURE);
  }
}

void checkEntryHistory(const fs::path& data, editor::DatabaseCategory category) {
  editor::DatabasePageEditor host;
  auto& pages = host.pages();
  pages.setDirectory(data);
  host.setGeometry({.width = 960, .height = 665});
  host.open(editor::categoryId(category));
  const bool skill = category == editor::DatabaseCategory::Skill;
  const auto* field = skill ? "effects" : "traits";
  Json rows = Json::array();
  for (const int amount : {5, 7, 9}) {
    if (skill) {
      rows.push_back({{"code", magic_enum::enum_integer(EffectCode::Recover_HP)}, {"dataId", 0}, {"value1", 0.25}, {"value2", amount}});
    } else {
      rows.push_back({{"code", magic_enum::enum_integer(TraitCode::Parameter)}, {"dataId", 1}, {"value", amount * 0.1}});
    }
  }

  require(pages.set(std::format("/1/{}", field), rows));
  host.refresh();
  editor::EffectList* list = nullptr;
  for (const auto& child : host.children()) {
    if (const auto* panel = dynamic_cast<editor::RecordEditor*>(child.get())) {
      list = panel->effects();
    }
  }

  require(list != nullptr && list->selectEntry(1));
  glacier::render::Renderer renderer({.backend = glacier::render::BackendType::Null, .initialWidth = 960, .initialHeight = 665});
  const auto remove = [&] {
    list->setFocused(true);
    require(list->handle(renderer, {.type = glacier::render::InputEventType::KeyDelete}, {}));
    require(!list->rowChange());
    return pages.document().at(1).at(field);
  };

  const auto remaining = Json::array({rows.at(0), rows.at(2)});
  require(remove() == remaining);
  host.undo(false);
  require(pages.document().at(1).at(field) == rows);
  require(remove() == remaining);
  host.undo(false);
  host.undo(true);
  require(remove() == Json::array({rows.front()}));
  host.undo(false);
  require(remove() == Json::array({rows.front()}));
}

void checkActionHistory(const fs::path& data) {
  editor::DatabasePageEditor host;
  auto& pages = host.pages();
  pages.setDirectory(data);
  host.setGeometry({.width = 960, .height = 665});
  host.open(editor::categoryId(editor::DatabaseCategory::Enemy));

  const auto control = [&]<class T>(std::string_view key) {
    for (const auto& child : host.children()) {
      const auto* panel = dynamic_cast<editor::RecordEditor*>(child.get());
      if (panel == nullptr) {
        continue;
      }

      for (const auto& form : panel->children()) {
        const auto* layout = dynamic_cast<glacier::JsonLayout*>(form.get());
        if (layout != nullptr && layout->isVisible()) {
          if (auto* field = dynamic_cast<T*>(layout->widget(key)); field != nullptr) {
            return field;
          }
        }
      }
    }

    require(false);
    return static_cast<T*>(nullptr);
  };

  auto* table = control.operator()<glacier::TableView>("actions");
  require(table->rowCount() == 1);

  const auto click = [&](std::string_view key) {
    const auto* button = control.operator()<glacier::PushButton>(key);
    require(button->isEnabled());
    button->clicked.emit();
  };

  const auto save = [&](std::string_view key, int value) {
    control.operator()<glacier::SpinBox>(key)->setValue(value);
    click("accept");
  };

  const auto rating = [&] {
    return pages.document().at(1).at("actions").at(1).at("rating");
  };

  for (const int value : {6, 7}) {
    click("add");
    save("rating", value);
  }

  require(table->rowCount() == 3 && table->selectedRow() == 2);
  host.undo(false);
  require(table->rowCount() == 2 && table->selectedRow() == 1);
  host.undo(true);
  require(table->rowCount() == 3 && table->selectedRow() == 2);

  table->setSelectedRow(1);
  click("edit");
  save("rating", 8);
  require(rating() == 8);
  table->setSelectedRow(0);
  host.undo(false);
  require(table->selectedRow() == 1 && rating() == 6);
  host.undo(true);
  require(table->selectedRow() == 1 && rating() == 8);

  click("remove");
  require(table->selectedRow() == 1 && rating() == 7);
  host.undo(false);
  require(table->selectedRow() == 1 && rating() == 8);
  host.undo(true);
  require(table->selectedRow() == 1 && rating() == 7);

  click("dropItems/0");
  save("denominator", 6);
  require(pages.document().at(1).at("dropItems").at(0).at("denominator") == 6);
  host.undo(false);
  require(table->selectedRow() == 1 && pages.document().at(1).at("dropItems").at(0).at("denominator") == 2);
  require(pages.document().at(1).at("actions").front().at("extra") == 84);
}
} // namespace

int main(int argc, char* const* argv) {
  using editor::DatabaseCategory;
  for (const auto category : magic_enum::enum_values<DatabaseCategory>()) {
    const bool supported = category == DatabaseCategory::Skill || category == DatabaseCategory::Weapon || category == DatabaseCategory::Armor || category == DatabaseCategory::Enemy ||
                           category == DatabaseCategory::State || category == DatabaseCategory::CommonEvent;
    require(editor::RecordEditor::supportsCategory(editor::categoryId(category)) == supported);
  }

  require(!editor::RecordEditor::supportsCategory(-1));
  // A plugin tab must never narrow to a built-in record category.
  require(!editor::RecordEditor::supportsCategory(256 + editor::categoryId(DatabaseCategory::Skill)));

  using enum glacier::render::InputEventType;
  {
    constexpr auto minimum = std::numeric_limits<int>::min();
    constexpr auto maximum = std::numeric_limits<int>::max();
    const Json imported = {{"elementId", std::numeric_limits<Json::number_unsigned_t>::max()}};
    require(editor::record::integer(imported, "elementId", 37) == 37);
    require(editor::record::number(-1, 37) == -1);
    require(editor::record::number(minimum) == minimum);
    require(editor::record::number(static_cast<Json::number_unsigned_t>(maximum)) == maximum);
    require(editor::record::number(static_cast<Json::number_integer_t>(minimum) - 1, 37) == 37);
    require(editor::record::number(static_cast<Json::number_unsigned_t>(maximum) + 1, 37) == 37);
  }

  std::error_code ec;
  const auto root = fs::temp_directory_path(ec) / std::format("ore-records-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  require(!ec && fs::create_directories(root / "data", ec));
  const auto data = root / "data";
  std::ofstream(data / "System.json")
      << R"({"advanced":{},"optSideView":true,"switches":["","Open"],"skillTypes":["","Magic"],"weaponTypes":["","Blade","Hammer"],"armorTypes":["","Light","Heavy"],"equipTypes":["","Weapon","Shield","Head"],"elements":["","Ice","Fire"]})";
  std::ofstream(data / "Skills.json")
      << R"([null,{"id":1,"name":"Spark","stypeId":1,"scope":14,"message1":" hits %1","damage":{"type":1,"formula":"a.atk*2","elementId":-1,"critical":false,"variance":11,"plugin":42},"effects":[],"note":"","iconIndex":7,"extension":45}])";
  std::ofstream(data / "Animations.json") << R"([null,null,null,null,{"id":4,"name":"Slash"},null,{"id":6,"name":"Thrust"}])";
  std::ofstream(data / "Items.json") << R"([null,{"id":2,"name":"Potion"}])";
  std::ofstream(data / "Weapons.json") << R"([null,{"id":1,"name":"Sword","wtypeId":1,"etypeId":1,"params":[0,0,10,0,0,0,0,0],"traits":[],"animationId":4}])";
  std::ofstream(data / "Armors.json") << R"([null,{"id":1,"name":"Shield","atypeId":2,"etypeId":2,"params":[0,0,0,8,0,0,0,0],"traits":[]}])";
  std::ofstream(data / "Enemies.json")
      << R"([null,{"id":1,"name":"Bird","battlerName":"","battlerHue":0,"dropItems":[{"kind":1,"dataId":2,"denominator":2,"plugin":42}],"actions":[{"conditionType":2,"conditionParam1":0.29,"conditionParam2":0.85,"skillId":1,"rating":4,"extra":84}],"params":[12,3,4,5,6,7,8,9],"traits":[]}])";
  std::ofstream(data / "States.json")
      << R"([null,{"id":1,"name":"Sleep","autoRemovalTiming":0,"minTurns":1,"maxTurns":4,"removeByWalking":false,"stepsToRemove":9,"removeByDamage":false,"releaseByDamage":true,"motion":28,"traits":[]}])";
  std::ofstream(data / "CommonEvents.json") << R"([null,{"id":1,"name":"Door","trigger":0,"switchId":1,"list":[{"code":108,"indent":0,"parameters":["Hello"]},{"code":0,"indent":0,"parameters":[]}]},
        null,{"id":3,"name":"Portcullis","trigger":1,"switchId":1,"list":[
          {"code":108,"indent":0,"parameters":["Barred"]},{"code":408,"indent":0,"parameters":["Locked"]},
          {"code":230,"indent":0,"parameters":[5]},{"code":0,"indent":0,"parameters":[]}
        ]}])";
  checkActionHistory(data);
  checkEntryHistory(data, DatabaseCategory::Skill);
  checkEntryHistory(data, DatabaseCategory::Weapon);

  {
    const auto choices = std::make_shared<editor::EffectChoices>();
    editor::DatabasePageEditor panel(choices);
    auto& drafts = panel.pages();
    drafts.setDirectory(data);
    panel.open(4);
    const auto& labels = choices->names();
    require(labels.at("skills").at(1) == "Spark");
    require(labels.at("states").at(1) == "Sleep");
    require(labels.at("commonEvents").at(1) == "Door");

    require(drafts.select(2) && drafts.set("/1/name", "Flame"));
    require(drafts.select(8) && drafts.set("/1/name", "Drowsy"));
    require(drafts.select(11) && drafts.set("/1/name", "Gate"));
    int changes = 0;
    const auto connection = choices->changed.connectScoped([&changes] {
      ++changes;
    });
    panel.open(4);
    require(labels.at("skills").at(1) == "Flame");
    require(labels.at("states").at(1) == "Drowsy");
    require(labels.at("commonEvents").at(1) == "Gate");
    panel.open(5);
    require(changes == 1 && !drafts.currentModified());

    require(drafts.select(8) && drafts.undo());
    panel.open(4);
    require(labels.at("states").at(1) == "Sleep");
    require(labels.at("skills").at(1) == "Flame");
    require(drafts.select(8) && drafts.undo(true));
    panel.open(5);
    require(labels.at("states").at(1) == "Drowsy");

    drafts.discard();
    panel.open(4);
    require(labels.at("skills").at(1) == "Spark");
    require(labels.at("states").at(1) == "Sleep");
    require(labels.at("commonEvents").at(1) == "Door");
    require(!drafts.isModified());

    panel.open(2);
    auto* const name = dynamic_cast<glacier::LineEdit*>(panel.findChild("name"));
    require(name != nullptr && name->text() == "Spark");
    name->setText("Blaze");
    require(drafts.document().at(1).at("name") == "Blaze");
    require(labels.at("skills").at(1) == "Blaze");
    require(panel.setMaximum(3));
    require(labels.at("skills").size() == 4);
    require(panel.setMaximum(1));
    require(labels.at("skills").size() == 2 && labels.at("skills").at(1) == "Blaze");
    drafts.discard();
    panel.open(5);
    require(labels.at("skills").at(1) == "Spark");
  }

  {
    editor::DatabasePages drafts;
    drafts.setDirectory(data);
    require(drafts.select(2) && drafts.setMaximum(2, true));
    const auto initial = Json::array({{{"code", 11}, {"dataId", 0}, {"value1", 0.25}, {"value2", 5}}});
    require(drafts.set("/1/effects", initial) && drafts.set("/2/effects", initial));
    editor::RecordEditor skills(drafts);
    skills.setGeometry({.width = 710, .height = 625});
    skills.setRecord("/1");
    glacier::render::Renderer renderer({.backend = glacier::render::BackendType::Null, .initialWidth = 900, .initialHeight = 640});
    auto* const list = skills.effects();
    require(list != nullptr && list->selectEntry(0));
    list->setFocused(true);
    require(list->handle(renderer, {.type = KeyEnter}, {}) && list->isEditing());
    skills.refresh();
    require(list->isEditing());
    skills.setRecord("/2");
    require(!list->isEditing());

    const auto checkReplacement = [&renderer](editor::DatabasePages& records, editor::RecordEditor& panel, std::size_t slot) {
      auto* const entries = panel.effects();
      auto replacement = records.document().at(slot);
      replacement.update(Json{{"name", "Imported"}});
      require(entries != nullptr && entries->selectEntry(0));
      entries->setFocused(true);
      require(records.set(std::format("/{}", slot), replacement));
      require(entries->handle(renderer, {.type = KeyDelete}, {}));
      require(records.document().at(slot) == replacement);
      require(records.undo());
      panel.refresh();
    };
    checkReplacement(drafts, skills, 2);

    editor::DatabasePages weapons;
    weapons.setDirectory(data);
    require(weapons.select(editor::categoryId(DatabaseCategory::Weapon)));
    require(weapons.set("/1/traits", Json::array({{{"code", magic_enum::enum_integer(TraitCode::Element_Rate)}, {"dataId", 1}, {"value", 0.5}}})));
    editor::RecordEditor weapon(weapons);
    weapon.setRecord("/1");
    checkReplacement(weapons, weapon, 1);

    auto newer = initial;
    newer.at(0).emplace("extension", "preserve");
    require(drafts.set("/2/effects", newer));
    list->setFocused(true);
    require(list->handle(renderer, {.type = KeyDelete}, {}));
    require(drafts.document().at(2).at("effects") == newer);
    require(list->selectEntry(0));
    require(drafts.set("/2/note", "independent"));
    require(drafts.set("/2/newProperty", true) && drafts.undo() && drafts.undo(true));
    require(list->handle(renderer, {.type = KeyDelete}, {}));
    require(drafts.document().at(2).at("effects").empty());
    require(drafts.undo() && drafts.document().at(2).at("effects") == newer);
    require(drafts.document().at(1).at("effects") == initial);
  }

  editor::DatabasePages pages;
  pages.setDirectory(data);
  require(pages.select(2));
  editor::RecordEditor view(pages);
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

  const auto click = [&](std::string_view id) {
    auto p = glacier::util::rectCenter(find.operator()<glacier::Widget>(id)->geometry());
    require(bounds.contains(p));
    for (auto type : {MouseMove, MouseDown, MouseUp}) {
      view.handle({.type = type, .x = p.x, .y = p.y, .button = 1}, bounds);
    }
  };

  const auto spin = [&](std::string_view id) {
    return find.operator()<glacier::SpinBox>(id);
  };

  const auto combo = [&](std::string_view id) {
    return find.operator()<glacier::ComboBox>(id);
  };

  const auto button = [&](std::string_view id) {
    return find.operator()<glacier::PushButton>(id);
  };

  const auto open = [&](int category) {
    require(pages.select(category));
    view.setRecord("/1");
  };

  const auto record = [&]() -> const Json& {
    return pages.document()[1];
  };

  const auto snapshot = [&record] {
    return record();
  };

  for (const int category : {2, 4, 5, 8}) {
    open(category);
    for (const float width : {455.F, 710.F, 1080.F}) {
      view.setGeometry({.width = width, .height = bounds.height});
      const auto icon = button("iconIndex")->geometry();
      require(icon.width == 40 && icon.height == icon.width && icon.right() <= width);
    }
  }

  view.setGeometry(bounds);
  open(2);
  require(!pages.isModified());
  click("iconIndex");
  require(pages.reload());
  view.setIcon(51);
  require(record().at("iconIndex") == 7 && !pages.isModified());
  open(4);
  require(button("animationId")->text() == pages.constantNames("animations").at(4));

  // Imported records can have an ID that differs from their array slot.
  std::ofstream(data / "Animations.json") << R"([null,{"id":4,"name":"Sweep"},null,{"id":6,"name":"Thrust"}])";
  pages.setDirectory(data);
  open(4);
  require(button("animationId")->text() == "Sweep");
  // Name lookup uses the stored ID. Editing requires matching slots.
  const auto weapon = snapshot();
  require(!pages.select(9) && pages.category() == 4 && record() == weapon && !pages.isModified());
  view.refresh();
  require(button("animationId")->text() == "Sweep");

  std::ofstream(data / "Animations.json") << R"([null,null,null,null,{"id":4,"name":"Arc"},null,{"id":6,"name":"Thrust"}])";
  pages.setDirectory(data);
  open(4);
  require(button("animationId")->text() == "Arc");
  require(pages.select(9) && pages.set("/4/name", "Cross Cut"));
  open(4);
  require(button("animationId")->text() == "Cross Cut");
  require(pages.select(9) && pages.undo());
  open(4);
  require(button("animationId")->text() == "Arc");
  require(pages.select(9) && pages.set("/4/name", ""));
  open(4);
  require(button("animationId")->text() == "#4");
  require(pages.select(9) && pages.undo());
  open(4);
  click("animationId");
  require(pages.reload());
  view.setObject(9);
  require(record().at("animationId") == 4 && !pages.isModified());
  open(6);
  click("battlerName");
  require(pages.reload());
  view.setImage("Raven");
  require(record().at("battlerName").get_ref<const std::string&>().empty() && !pages.isModified());

  // An independent editor can change the highlighted action between display and removal.
  view.refresh();
  auto* actionsTable = find.operator()<glacier::TableView>("actions");
  actionsTable->setSelectedRow(-1);
  require(!button("edit")->isEnabled() && !button("remove")->isEnabled());
  actionsTable->setFocused(true);
  require(view.handle({.type = KeyEnter}, bounds));
  require(!button("edit")->isEnabled());
  actionsTable->setSelectedRow(0);
  require(button("edit")->isEnabled() && button("remove")->isEnabled());
  require(pages.set("/1/actions/0/rating", 9));
  click("remove");
  require(record().at("actions").size() == 1 && record().at("actions").front().at("rating") == 9);
  require(actionsTable->selectedRow() == 0);
  click("remove");
  require(record().at("actions").empty() && !button("edit")->isEnabled() && !button("remove")->isEnabled());
  require(pages.undo() && pages.undo() && !pages.isModified());

  view.refresh();
  require(pages.reload());
  actionsTable->setFocused(true);
  require(view.handle({.type = KeyDelete}, bounds));
  require(record().at("actions").size() == 1 && !pages.isModified());
  require(pages.set("/1/note", "Keep this note"));
  require(view.handle({.type = KeyDelete}, bounds));
  require(record().at("actions").empty() && record().at("note") == "Keep this note");
  require(pages.undo() && pages.undo() && !pages.isModified());

  const auto firstAction = record().at("actions").front();
  auto secondAction = firstAction;
  secondAction.at("rating") = 2;
  auto lastAction = firstAction;
  lastAction.at("rating") = 8;
  require(pages.set("/1/actions", Json::array({firstAction, secondAction, lastAction})));
  view.refresh();
  actionsTable->setSelectedRow(1);
  click("remove");
  require(actionsTable->selectedRow() == 1);
  require(record().at("actions") == Json::array({firstAction, lastAction}));
  click("remove");
  require(actionsTable->selectedRow() == 0 && record().at("actions") == Json::array({firstAction}));
  require(pages.undo() && pages.undo() && pages.undo() && !pages.isModified());
  view.refresh();

  const auto originalEnemy = record().dump();
  click("dropItems/0");
  spin("denominator")->setValue(9);
  require(pages.reload());
  click("accept");
  require(record().dump() == originalEnemy && !button("accept")->isEnabled());
  click("cancel");
  click("edit");
  spin("rating")->setValue(7);
  require(pages.reload());
  click("accept");
  require(record().dump() == originalEnemy && !button("accept")->isEnabled());
  click("cancel");

  open(11);
  view.setRecord("/3");
  click("switchId");
  require(pages.reload());
  view.setObject(42);
  require(pages.document().at(3).at("switchId") == 1 && !pages.isModified());
  open(2);
  for (const auto* field : {"description", "note"}) {
    click(field);
    require(view.handle({.type = TextInput, .text = "Alpha"}, bounds));
    require(view.handle({.type = KeyEnter}, bounds));
    require(view.handle({.type = TextInput, .text = "Beta"}, bounds));
    require(record().at(field) == "Alpha\nBeta");
    require(view.handle({.type = KeyUndo}, bounds));
    require(record().at(field) == "Alpha\n");
    require(view.handle({.type = KeyRedo}, bounds));
    require(find.operator()<glacier::TextEdit>(field)->text() == "Alpha\nBeta");
  }

  require(combo("scope")->currentIndex() == 14 && combo("damage/elementId")->currentIndex() == 0 && combo("stypeId")->currentText() == "Magic");
  combo("damage/type")->setCurrentIndex(0);
  require(!find.operator()<glacier::LineEdit>("damage/formula")->isEnabled() && record()["damage"]["formula"] == "a.atk*2");
  const auto* const critical = find.operator()<glacier::CheckBox>("damage/critical");
  require(!critical->isEnabled() && !critical->isChecked());
  click("damage/critical");
  require(!record().at("damage").at("critical").get<bool>());
  combo("damage/type")->setCurrentIndex(1);
  require(critical->isEnabled());
  click("damage/critical");
  require(critical->isChecked() && record().at("damage").at("critical") == true);
  combo("damage/type")->setCurrentIndex(0);
  click("damage/critical");
  require(!critical->isEnabled() && critical->isChecked() && record().at("damage").at("critical") == true);
  combo("damage/type")->setCurrentIndex(1);
  combo("damage/elementId")->setCurrentIndex(3);
  require(record()["damage"]["elementId"] == 2);
  find.operator()<glacier::LineEdit>("damage/formula")->setText("a.atk * 3");
  require(record()["damage"]["formula"] == "a.atk * 3" && record()["damage"]["plugin"] == 42);
  combo("templates")->setCurrentIndex(1);
  require(record()["message1"] == "%1 casts %2!" && !record().contains("templates"));
  find.operator()<glacier::LineEdit>("message1")->setText(" %1 casts %2! ");
  spin("speed")->setValue(-5000);
  require(record()["speed"] == -2000);
  int icon = -1;
  view.iconRequested.connect([&](int id) {
    icon = id;
  });

  click("iconIndex");
  require(icon == 7);
  require(pages.set("/1/iconIndex", 16));
  view.setIcon(99);
  require(record().at("iconIndex") == 16);
  require(pages.undo() && record().at("iconIndex") == 7);
  click("iconIndex");
  view.cancelPicker();
  view.setIcon(45);
  require(record().at("iconIndex") == 7);
  click("iconIndex");
  require(pages.set("/1/note", "independent"));
  view.setIcon(40);
  require(record()["iconIndex"] == 40);
  view.effects()->changed.emit(Json::array({{{"code", 11}, {"dataId", 0}, {"value1", 0.25}, {"value2", 5}}}));
  require(record()["effects"][0]["value2"] == 5);
  std::string kind;
  view.objectRequested.connect([&](std::string type, int) {
    kind = type;
  });

  open(4);
  require(find.operator()<glacier::Widget>("weaponTypeRow")->isVisible() && !find.operator()<glacier::Widget>("armorTypeRow")->isVisible());
  combo("wtypeId")->setCurrentIndex(2);
  spin("params/2")->setValue(-45);
  require(record()["wtypeId"] == 2 && record()["params"][2] == -45);
  click("animationId");
  require(kind == "animations");
  view.setObject(6);
  require(record().at("animationId") == 6 && button("animationId")->text() == "Thrust");
  click("animationId");
  open(5);
  view.setObject(5);
  require(!record().contains("animationId"));
  require(!find.operator()<glacier::Widget>("weaponTypeRow")->isVisible() && find.operator()<glacier::Widget>("armorTypeRow")->isVisible());
  combo("etypeId")->setCurrentIndex(1);
  combo("atypeId")->setCurrentIndex(1);
  require(record()["etypeId"] == 3 && record()["atypeId"] == 1);
  open(6);
  view.imageRequested.connect([&](std::string folder, std::string) {
    kind = folder;
  });

  const auto stats = Json::array({2000000, 10400, 1200, 1100, 1001, 0, 0, 0});
  require(pages.set("/1/params", stats));
  view.refresh();
  require(spin("params/0")->value() == 2000000 && spin("params/2")->value() == 1200 && spin("params/7")->value() == 0);
  spin("params/2")->setValue(1199);
  require(record().at("params").at(2) == 1199 && record().at("params").at(7) == 0);
  require(pages.undo() && record().at("params") == stats);
  view.refresh();
  click("battlerName");
  require(kind == "sv_enemies");
  require(pages.select(12) && pages.set("/optSideView", false) && pages.select(6));
  view.setImage("SideOnly");
  require(record().at("battlerName").get_ref<const std::string&>().empty());
  click("battlerName");
  require(kind == "enemies");
  require(pages.select(12) && pages.set("/iconSize", 16) && pages.select(6));
  view.setImage("Raven");
  require(record()["battlerName"] == "Raven");
  require(button("dropItems/0")->text().contains("Potion"));
  const auto enemy = snapshot();
  const auto typeNumber = [&](std::string_view field, int value) {
    click(field);
    require(view.handle({.type = KeySelectAll, .control = true}, bounds));
    require(view.handle({.type = TextInput, .text = std::to_string(value)}, bounds));
  };

  const auto enterNumber = [&](std::string_view field, int value) {
    typeNumber(field, value);
    require(view.handle({.type = KeyEnter}, bounds));
    require(spin(field)->value() == value);
  };

  click("edit");
  enterNumber("rating", 8);
  typeNumber("hpStart", 76);
  require(view.handle({.type = KeyEscape}, bounds));
  require(spin("hpStart")->value() == 29 && spin("rating")->value() == 8);
  require(record() == enemy);
  require(view.handle({.type = KeyEscape}, bounds));
  require(button("edit")->isEnabled() && record() == enemy);

  click("dropItems/0");
  typeNumber("denominator", 7);
  require(view.handle({.type = KeyEscape}, bounds));
  require(spin("denominator")->value() == 2);
  require(view.handle({.type = KeyEscape}, bounds));
  require(button("dropItems/0")->isEnabled() && record() == enemy);

  const auto applyCondition = [&](ActionCondition condition, double first, double second) {
    require(record() == enemy);
    click("accept");
    auto expected = enemy;
    auto& action = expected.at("actions").front();
    action.at("conditionType") = magic_enum::enum_integer(condition);
    action.at("conditionParam1") = first;
    action.at("conditionParam2") = second;
    require(record() == expected);
    require(pages.undo() && record() == enemy);
    view.refresh();
  };

  click("edit");
  click("always");
  applyCondition(ActionCondition::Always, 0, 0);

  click("edit");
  click("turn");
  enterNumber("turnStart", 7);
  enterNumber("turnEnd", 3);
  applyCondition(ActionCondition::Turn, 7, 3);

  click("edit");
  click("mp");
  enterNumber("mpStart", 25);
  enterNumber("mpEnd", 80);
  applyCondition(ActionCondition::MP, .25, .80);

  click("edit");
  click("party");
  enterNumber("level", 42);
  applyCondition(ActionCondition::Party_Level, 42, 0);

  click("edit");
  click("state");
  click("stateId");
  require(kind == "states");
  view.setObject(9);
  applyCondition(ActionCondition::State, 9, 0);

  click("edit");
  click("switch");
  click("switchId");
  require(kind == "switches");
  view.setObject(17);
  applyCondition(ActionCondition::Switch, 17, 0);

  click("edit");
  click("skillId");
  require(kind == "skills");
  view.setObject(12);
  click("accept");
  auto changedSkill = enemy;
  changedSkill.at("actions").front().at("skillId") = 12;
  require(record() == changedSkill);
  require(pages.undo() && record() == enemy);
  view.refresh();

  click("dropItems/0");
  spin("denominator")->setValue(9);
  require(pages.set("/1/dropItems/0/dataId", 73));
  click("accept");
  require(record().at("dropItems").front().at("dataId") == 73);
  require(record().at("dropItems").front().at("denominator") == 2);
  require(!button("accept")->isEnabled());
  click("cancel");
  click("dropItems/0");
  require(button("accept")->isEnabled());
  require(button("dataId")->text().contains("73"));
  click("cancel");
  require(pages.undo() && record() == enemy);
  view.refresh();

  click("edit");
  spin("rating")->setValue(7);
  require(pages.set("/1/actions/0/skillId", 42));
  click("accept");
  require(record().at("actions").front().at("skillId") == 42);
  require(record().at("actions").front().at("rating") == 4);
  require(!button("accept")->isEnabled());
  click("cancel");
  require(pages.undo() && record() == enemy);
  view.refresh();

  click("edit");
  spin("rating")->setValue(7);
  require(pages.set("/1/note", "Unrelated"));
  click("accept");
  require(record().at("actions").front().at("rating") == 7);
  require(record().at("note") == "Unrelated");
  require(pages.undo() && pages.undo() && record() == enemy);
  view.refresh();

  click("dropItems/0");
  combo("kind")->setCurrentIndex(1);
  click("dataId");
  combo("kind")->setCurrentIndex(2);
  view.setObject(45);
  click("accept");
  require(record().at("dropItems").at(0).at("dataId") == 1);
  require(pages.undo());
  view.refresh();
  click("dropItems/0");
  combo("kind")->setCurrentIndex(3);
  click("dataId");
  require(kind == "armors");
  view.setObject(17);
  spin("denominator")->setValue(9);
  click("accept");
  const auto& drop = record()["dropItems"][0];
  require(drop["kind"] == 3 && drop["dataId"] == 17 && drop["denominator"] == 9 && drop["plugin"] == 42);
  click("edit");
  require(spin("hpStart")->value() == 29 && spin("hpEnd")->value() == 85);
  const auto slider = [&](std::string_view id) {
    return find.operator()<glacier::Slider>(id);
  };

  const auto dragToCenter = [&](std::string_view id) {
    const auto* control = slider(id);
    const auto knob = glacier::util::rectCenter(control->knobRect());
    const auto center = glacier::util::rectCenter(control->trackRect());
    require(bounds.contains(knob) && bounds.contains(center));
    view.handle({.type = MouseDown, .x = knob.x, .y = knob.y, .button = 1}, bounds);
    view.handle({.type = MouseMove, .x = center.x, .y = center.y, .button = 1, .leftButtonHeld = true}, bounds);
    view.handle({.type = MouseUp, .x = center.x, .y = center.y, .button = 1}, bounds);
  };

  require(slider("hpStartSlider")->value() == 29 && slider("hpEndSlider")->value() == 85);
  dragToCenter("hpStartSlider");
  require(spin("hpStart")->value() == 50 && spin("hpEnd")->value() == 85);
  spin("hpStart")->setValue(90);
  require(slider("hpEndSlider")->value() == 90);
  require(spin("hpEnd")->value() == 90);
  spin("hpEnd")->setValue(45);
  require(spin("hpStart")->value() == 45);
  click("mp");
  require(!spin("hpStart")->isEnabled() && spin("mpStart")->isEnabled());
  require(!slider("hpEndSlider")->isEnabled() && slider("mpStartSlider")->isEnabled());
  dragToCenter("hpEndSlider");
  require(spin("hpEnd")->value() == 45);
  dragToCenter("mpEndSlider");
  require(spin("mpEnd")->value() == 50);
  spin("mpEnd")->setValue(30);
  spin("mpStart")->setValue(70);
  require(spin("mpEnd")->value() == 70);
  spin("mpEnd")->setValue(15);
  require(spin("mpStart")->value() == 15);
  click("turn");
  spin("turnStart")->setValue(10);
  require(spin("turnEnd")->value() == 0);
  click("hp");
  require(spin("hpStart")->value() == 45 && spin("hpEnd")->value() == 45);
  click("cancel");
  click("edit");
  require(spin("hpStart")->value() == 29 && spin("hpEnd")->value() == 85);
  spin("hpStart")->setValue(33);
  spin("rating")->setValue(9);
  click("accept");
  require(record()["actions"][0]["conditionParam1"] == .33 && record()["actions"][0]["extra"] == 84);
  require(pages.undo());
  view.refresh();
  require(record()["actions"][0]["conditionParam1"] == .29);
  click("add");
  click("state");
  click("stateId");
  click("switch");
  view.setObject(42);
  click("state");
  click("accept");
  require(record().at("actions").at(1).at("conditionParam1") == 1);
  require(pages.undo());
  view.refresh();
  click("add");
  click("switch");
  click("switchId");
  require(kind == "switches");
  view.setObject(100);
  click("accept");
  require(record()["actions"][1]["conditionType"] == 6 && record()["actions"][1]["conditionParam1"] == 100);
  const auto* const actionTable = find.operator()<glacier::TableView>("actions");
  require(actionTable->selectedRow() == 1);
  click("edit");
  click("cancel");
  require(actionTable->selectedRow() == 1);
  click("edit");
  require(view.handle({.type = KeyEscape}, bounds));
  require(actionTable->selectedRow() == 1);
  click("remove");
  require(record()["actions"].size() == 1);
  require(record().at("actions").front().at("extra") == 84);
  click("edit");
  spin("rating")->setValue(2);
  click("cancel");
  require(record()["actions"][0]["rating"] == 4);

  click("dropItems/2");
  click("accept");
  require(record().at("dropItems").size() == 1);
  const Json drops = Json::array({
      {{"kind", 1}, {"dataId", 37}, {"denominator", 2000}, {"plugin", true}},
      {{"kind", 0}, {"dataId", 4}, {"denominator", 1800}},
      {{"kind", 0}, {"plugin", 42}},
      {{"kind", 3}, {"dataId", 2}, {"denominator", 42}},
  });
  require(pages.set("/1/dropItems", drops));
  view.refresh();
  click("dropItems/0");
  require(spin("denominator")->value() == 2000);
  combo("kind")->setCurrentIndex(2);
  combo("kind")->setCurrentIndex(1);
  click("accept");
  click("dropItems/1");
  require(!spin("denominator")->isEnabled());
  click("accept");
  require(record().at("dropItems") == drops);

  click("dropItems/2");
  combo("kind")->setCurrentIndex(2);
  require(button("dataId")->text().contains("Sword") && spin("denominator")->value() == 1);
  click("cancel");
  require(record().at("dropItems") == drops);
  click("dropItems/2");
  combo("kind")->setCurrentIndex(2);
  click("accept");
  auto enabledDrops = drops;
  enabledDrops.at(2).update(Json{{"kind", 2}, {"dataId", 1}, {"denominator", 1}});
  require(record().at("dropItems") == enabledDrops);
  require(pages.undo() && record().at("dropItems") == drops);
  view.refresh();

  click("dropItems/1");
  combo("kind")->setCurrentIndex(3);
  click("dataId");
  require(kind == "armors");
  view.setObject(1);
  click("accept");
  auto armorDrops = drops;
  armorDrops.at(1).update(Json{{"kind", 3}, {"dataId", 1}});
  require(record().at("dropItems") == armorDrops);
  require(pages.undo() && record().at("dropItems") == drops);
  view.refresh();

  auto partial = drops;
  partial.at(0).erase("dataId");
  partial.at(1).erase("denominator");
  require(pages.set("/1/dropItems", partial));
  view.refresh();
  click("dropItems/0");
  spin("denominator")->setValue(5);
  click("accept");
  partial.at(0).emplace("dataId", 1);
  partial.at(0).at("denominator") = 5;
  require(record().at("dropItems") == partial);
  click("dropItems/1");
  combo("kind")->setCurrentIndex(2);
  click("accept");
  partial.at(1).update(Json{{"kind", 2}, {"dataId", 1}, {"denominator", 1}});
  require(record().at("dropItems") == partial);
  require(pages.undo() && pages.undo() && pages.undo() && record().at("dropItems") == drops);
  view.refresh();

  const auto editRating = [&](int type, double first, double second) {
    const Json original = {{"conditionType", type}, {"conditionParam1", first}, {"conditionParam2", second}, {"rating", 12}, {"skillId", 1}, {"extra", 42}};
    require(pages.set("/1/actions/0", original));
    view.refresh();
    click("edit");
    require(spin("rating")->value() == 12);
    if (type == 5) {
      require(spin("level")->value() == 120);
    }

    spin("rating")->setValue(7);
    click("accept");
    auto expected = original;
    expected.at("rating") = 7;
    require(record().at("actions").front() == expected);
    require(pages.undo() && record().at("actions").front() == original);
  };

  editRating(0, 8, 10);
  editRating(2, 0.333333333, 0.999992);
  editRating(5, 120, 9);
  editRating(4, 7, 12);
  editRating(3, 0.75, 0.25);
  const auto checkThreshold = [&](double first, double second, const char* field, double low, double high) {
    auto original = record().at("actions").front();
    original.at("conditionType") = magic_enum::enum_integer(ActionCondition::HP);
    original.at("conditionParam1") = first;
    original.at("conditionParam2") = second;
    require(pages.set("/1/actions/0", original));
    view.refresh();
    click("edit");
    slider(std::format("{}Slider", field))->setValue(33);
    click("accept");
    const auto& saved = record().at("actions").front();
    require(saved.at("conditionParam1") == low && saved.at("conditionParam2") == high);
    require(pages.undo() && record().at("actions").front() == original);
    require(pages.undo());
    view.refresh();
  };

  checkThreshold(.333333333, .85, "hpEnd", .33, .33);
  checkThreshold(.15, .329, "hpStart", .33, .33);
  checkThreshold(.329, .85, "hpEnd", .329, .33);
  checkThreshold(.15, .333333333, "hpStart", .33, .333333333);
  const auto actions = record().at("actions");
  open(8);
  require(!spin("minTurns")->isEnabled() && !spin("stepsToRemove")->isEnabled());
  combo("autoRemovalTiming")->setCurrentIndex(1);
  require(spin("maxTurns")->isEnabled());
  spin("minTurns")->setValue(6);
  require(record()["minTurns"] == 6 && record()["maxTurns"] == 6);
  const auto linked = snapshot();
  spin("maxTurns")->setValue(3);
  require(spin("minTurns")->value() == 3 && record().at("minTurns") == 3 && record().at("maxTurns") == 3);
  require(pages.undo() && record() == linked);
  view.refresh();
  auto imported = record();
  imported.update(Json{{"minTurns", 10011}, {"maxTurns", 12000}, {"stepsToRemove", 20000}, {"chanceByDamage", 120}, {"priority", 156}, {"plugin", {{"custom", 77}}}});
  require(pages.set("/1", imported));
  view.refresh();
  require(spin("minTurns")->value() == 10011 && spin("maxTurns")->value() == 12000);
  require(spin("priority")->value() == 156 && spin("stepsToRemove")->value() == 20000 && spin("chanceByDamage")->value() == 120);
  require(!spin("chanceByDamage")->isEnabled() && !spin("stepsToRemove")->isEnabled());
  spin("maxTurns")->setValue(11000);
  auto shortened = imported;
  shortened.at("maxTurns") = 11000;
  require(record() == shortened && pages.undo() && record() == imported);
  view.refresh();
  combo("autoRemovalTiming")->setCurrentIndex(0);
  require(!spin("minTurns")->isEnabled() && !spin("maxTurns")->isEnabled());
  require(record().at("minTurns") == 10011 && record().at("maxTurns") == 12000);
  click("removeByDamage");
  require(spin("chanceByDamage")->isEnabled() && spin("chanceByDamage")->value() == 120);
  click("removeByWalking");
  require(spin("stepsToRemove")->isEnabled() && record()["releaseByDamage"] == true && record()["motion"] == 28);
  for (const auto* field : {"removeAtBattleEnd", "removeByRestriction"}) {
    const auto before = snapshot();
    click(field);
    require(record().at(field) == true && find.operator()<glacier::CheckBox>(field)->isChecked());
    require(pages.undo() && record() == before);
    view.refresh();
    require(!find.operator()<glacier::CheckBox>(field)->isChecked());
    click(field);
  }

  require(record().at("removeByWalking") == true && record().at("removeByDamage") == true);
  click("removeByWalking");
  click("removeByDamage");
  require(!spin("stepsToRemove")->isEnabled() && !spin("chanceByDamage")->isEnabled());
  require(record().at("stepsToRemove") == 20000 && record().at("chanceByDamage") == 120);
  click("removeByWalking");
  click("removeByDamage");
  const auto savedState = snapshot();
  open(11);
  const auto* switchLabel = find.operator()<glacier::Label>("switchLabel");
  auto* trigger = combo("trigger");
  const auto* switchButton = button("switchId");
  const auto* preview = button("previewCommonEvent");
  const auto settings = snapshot();
  Json commandsToPreview;
  view.previewRequested.connect([&](const Json& list) {
    commandsToPreview = list;
  });
  click("previewCommonEvent");
  require(commandsToPreview == settings.at("list") && record() == settings);
  for (const float width : {455.F, 710.F, 1080.F}) {
    view.setGeometry({.x = 0, .y = 0, .width = width, .height = bounds.height});
    const auto name = find.operator()<glacier::LineEdit>("name")->geometry();
    const auto mode = trigger->geometry();
    const auto selection = switchButton->geometry();
    const auto contents = find.operator()<glacier::TableView>("list")->geometry();
    require(find.operator()<glacier::Label>("nameLabel")->geometry().bottom() <= name.y);
    require(find.operator()<glacier::Label>("triggerLabel")->geometry().bottom() <= mode.y);
    require(switchLabel->geometry().bottom() <= selection.y);
    require(name.width > mode.width && name.right() < mode.x && mode.right() < selection.x && selection.right() < preview->geometry().x);
    require(preview->geometry().right() <= width && preview->geometry().y == selection.y && preview->geometry().height >= 24);
    require(name.y == mode.y && mode.y == selection.y && mode.height >= 24 && selection.width >= 86);
    require(contents.y > selection.bottom() && contents.height > bounds.height * .7F);
  }

  view.setGeometry(bounds);
  require(!switchLabel->isEnabled() && !switchButton->isEnabled() && switchButton->text().empty() && record() == settings);
  trigger->setCurrentIndex(1);
  require(switchLabel->isEnabled() && switchButton->isEnabled() && record().at("switchId") == 1);
  require(switchButton->text() == "Open");
  click("switchId");
  view.setObject(9);
  require(record().at("switchId") == 9);
  trigger->setCurrentIndex(2);
  require(switchLabel->isEnabled() && switchButton->isEnabled());
  click("switchId");
  trigger->setCurrentIndex(0);
  view.setObject(4);
  require(!switchLabel->isEnabled() && !switchButton->isEnabled() && switchButton->text().empty() && record().at("switchId") == 9);
  trigger->setCurrentIndex(1);
  require(switchButton->isEnabled() && record().at("switchId") == 9);
  std::string command;
  view.commandRequested.connect([&](std::string path, int index, bool insert) {
    command = std::format("{}/{}{}", path, index, insert ? "/new" : "");
  });

  auto* list = find.operator()<glacier::TableView>("list");
  list->setFocused(true);
  list->setSelectedRow(-1);
  view.handle({.type = KeyEnter}, bounds);
  require(command.empty());
  list->setSelectedRow(0);
  view.handle({.type = KeyEnter}, bounds);
  require(command == "/1/list/0");
  require(view.handle({.type = KeyInput, .key = glacier::Key::Insert}, bounds));
  require(command == "/1/list/0/new");
  view.handle({.type = KeyDelete}, bounds);
  require(record()["list"].size() == 1 && record()["list"][0]["code"] == 0);
  view.handle({.type = KeyDelete}, bounds);
  require(record()["list"].size() == 1);
  require(pages.save());
  open(8);
  require(pages.reload() && record() == savedState);
  open(6);
  require(pages.reload() && record().at("dropItems") == drops && record().at("actions") == actions);
  open(2);
  require(pages.reload() && record()["message1"] == " %1 casts %2! " && record()["extension"] == 45);
  require(record().at("damage").at("critical") == true && record().at("damage").at("plugin") == 42);
  const auto mv = root / "other" / "data";
  require(fs::create_directories(mv, ec));
  std::ofstream(mv / "System.json") << "{}";
  std::ofstream(mv / "Skills.json") << R"([null,{"id":1,"name":"Fire","scope":1,"message1":" test","effects":[]}])";
  pages.setDirectory(mv);
  open(2);
  require(combo("scope")->items().size() == 12);
  require(pages.set("/1/scope", 14));
  view.refresh();
  require(combo("scope")->items().size() == 13 && combo("scope")->currentText() == "#14");
  combo("scope")->setCurrentIndex(11);
  require(record().at("scope") == 11 && pages.undo());
  view.refresh();
  require(combo("scope")->currentText() == "#14" && pages.undo());
  view.refresh();
  require(combo("scope")->items().size() == 12 && combo("scope")->currentIndex() == 1);

  combo("templates")->setCurrentIndex(1);
  require(record()["message1"] == " casts %1!");
  editor::DatabasePageEditor host;
  host.pages().setDirectory(data);
  host.setGeometry({0, 0, 960, 665});
  const auto checkType = [&host](std::string_view key, std::string_view expected) {
    const auto* field = dynamic_cast<glacier::ComboBox*>(host.findChild(key));
    require(field != nullptr && field->currentText() == expected);
    require(!host.pages().currentModified());
  };

  host.open(13);
  require(host.pages().set("/skillTypes/1", "Sorcery"));
  require(host.pages().set("/weaponTypes/2", "Mace"));
  require(host.pages().set("/armorTypes/1", "Cloth"));
  require(host.pages().set("/equipTypes/3", "Helmet"));
  host.open(2);
  checkType("stypeId", "Sorcery");
  const auto* weapons = dynamic_cast<glacier::ComboBox*>(host.findChild("requiredWtypeId1"));
  require(weapons != nullptr && weapons->items().at(2) == "Mace");
  host.open(4);
  checkType("wtypeId", "Mace");
  host.open(5);
  checkType("atypeId", "Cloth");
  checkType("etypeId", "Helmet");
  host.open(13);
  for (int edit = 0; edit < 4; ++edit) {
    require(host.pages().undo());
  }

  host.open(2);
  checkType("stypeId", "Magic");
  host.open(4);
  checkType("wtypeId", "Hammer");
  host.open(5);
  checkType("atypeId", "Light");
  checkType("etypeId", "Head");
  require(!host.pages().isModified());

  auto openPicker = [&](int page, std::string_view id) {
    host.open(page);
    require(!host.editingEffects());
    auto* pickerButton = dynamic_cast<glacier::PushButton*>(host.findChild(id));
    require(pickerButton && pickerButton->isEnabled());
    const auto center = glacier::util::rectCenter(pickerButton->geometry());
    for (auto type : {MouseMove, MouseDown, MouseUp}) {
      host.handle({.type = type, .x = center.x, .y = center.y, .button = 1}, center);
    }

    require(host.editingEffects());
  };

  const auto filterPicker = [&](int page, std::string_view id) {
    openPicker(page, id);
    host.filter("no-such-record", true);
    require(!host.editingEffects());
    host.filter("", false);
    require(!host.pages().isModified());
  };

  glacier::render::Renderer pickerRenderer({.backend = glacier::render::BackendType::Null, .initialWidth = 960, .initialHeight = 665});
  for (const int category : {2, 4}) {
    host.setGroupedObjects(false);
    openPicker(category, "animationId");
    const auto original = host.pages().document().at(1);
    require(host.handleEffects(pickerRenderer, {.type = KeyHome}, {}) && host.handleEffects(pickerRenderer, {.type = KeyEscape}, {}));
    require(!host.editingEffects() && !host.pages().isModified());

    const auto selectAnimation = [&](std::string_view query, int id, std::string_view expected) {
      openPicker(category, "animationId");
      require(host.handleEffects(pickerRenderer, {.type = TextInput, .text = std::string(query)}, {}));
      require(host.handleEffects(pickerRenderer, {.type = KeyEnter}, {}) && !host.editingEffects());
      const auto* selector = dynamic_cast<glacier::PushButton*>(host.findChild("animationId"));
      require(selector && selector->text() == expected);
      require(host.pages().document().at(1).at("animationId") == id);
      require(host.pages().undo() && host.pages().document().at(1) == original);
    };

    selectAnimation("Normal Attack", -1, "Normal Attack");
    selectAnimation("None", 0, "None");
    host.setGroupedObjects(true);
    selectAnimation("Arc", 4, "Arc");
    require(!host.pages().isModified());
  }

  host.setGroupedObjects(false);
  filterPicker(2, "iconIndex");
  filterPicker(4, "animationId");
  filterPicker(6, "battlerName");
  filterPicker(8, "iconIndex");
  filterPicker(11, "switchId");
  filterPicker(11, "previewCommonEvent");
  openPicker(4, "animationId");
  glacier::translations().changed.emit();
  require(!host.editingEffects());
  openPicker(11, "previewCommonEvent");
  require(host.pages().category() == 11 && !host.pages().isModified());
  host.setGroupedObjects(true);
  openPicker(11, "switchId");
  editor::DatabasePages::Names names;
  require(host.pages().readNames(false, names));
  auto changed = names;
  changed[1] = "Edited";
  require(host.pages().setNames(false, names, changed));
  host.open(11);
  require(host.pages().set("/1/switchId", 1));
  host.refresh();
  require(dynamic_cast<glacier::PushButton*>(host.findChild("switchId"))->text() == "Edited");
  require(host.pages().undo());
  require(host.pages().setNames(false, changed, names));
  host.open(11);
  auto* commands = dynamic_cast<editor::CommandView*>(host.findChild("list"));
  require(commands && !host.editingEffects());
  require(host.selectReference(3, 1));
  require(commands->selectedRow() == 0 && commands->isRowSelected(1) && !commands->isRowSelected(2));
  require(host.selectReference(3, 2) && commands->selectedRow() == 2);
  require(!host.selectReference(1, 99) && !host.selectReference(2, 0));
  require(commands->selectedRow() == 2 && commands->rowCount() == 4);
  auto* advanced = dynamic_cast<glacier::CheckBox*>(host.findChild("advanced"));
  require(advanced != nullptr);
  advanced->setChecked(true);
  require(!host.selectReference(1, 99) && advanced->isChecked());
  require(host.selectReference(3, 1) && !advanced->isChecked());
  require(commands->selectedRow() == 0 && commands->isRowSelected(1));
  {
    auto& clipboard = glacier::ClipboardManager::instance();
    auto& pages = host.pages();
    auto replacement = pages.document().at(3);
    replacement.at("name") = "Imported gate";
    commands->setFocused(true);
    require(clipboard.setText("Keep this"));
    require(pages.set("/3", replacement));
    for (const auto action : {KeyCopy, KeyCut, KeyDelete, KeyEnter}) {
      require(host.handle({.type = action}, {}));
      require(pages.document().at(3) == replacement && !host.editingEffects());
      require(clipboard.text() == "Keep this");
    }

    require(pages.undo() && !pages.isModified());
    host.refresh();
    require(host.selectReference(3, 1));
    const auto original = pages.document().at(1).at("list");
    const auto& source = pages.document().at(3).at("list");
    const auto group = Json::array({source.front(), source.at(1)});
    commands->setFocused(true);
    const auto full = Json::array({source.front(), source.at(1), source.at(2)});
    require(host.handle({.type = KeyInput, .key = glacier::Key::PageDown}, {}));
    require(commands->selectedRow() == 3);
    require(host.handle({.type = KeyInput, .key = glacier::Key::PageUp}, {}));
    require(commands->selectedRow() == 0 && commands->isRowSelected(1) && !commands->isRowSelected(2));
    require(host.handle({.type = KeyDown, .shift = true}, {}));
    require(commands->selectedRow() == 2 && commands->isRowSelected(0) && commands->isRowSelected(1));
    require(host.handle({.type = KeyHome}, {}) && !commands->isRowSelected(2));
    require(host.handle({.type = KeySelectAll, .control = true}, {}));
    require(commands->isRowSelected(2) && !commands->isRowSelected(3));
    require(host.handle({.type = KeyCut}, {}));
    require(clipboard.getJson({"application/rpgmv-EventCommand"}) == full);
    require(source.size() == 1 && source.front().at("code") == 0);
    require(host.handle({.type = KeyPaste}, {}) && source.size() == 4);
    host.undo(false);
    host.undo(false);
    require(!pages.isModified() && commands->isFocused());
    require(commands->isRowSelected(0) && commands->isRowSelected(1) && commands->isRowSelected(2) && !commands->isRowSelected(3));
    require(clipboard.setText("No commands"));
    require(host.handle({.type = KeyCopy}, {}));
    require(clipboard.getJson({"application/rpgmv-EventCommand"}) == full);
    host.undo(true);
    require(source.size() == 1 && commands->selectedRow() == 0);
    host.undo(true);
    require(source.size() == 4 && commands->isFocused());
    host.undo(false);
    host.undo(false);
    require(!pages.isModified() && host.selectReference(3, 1));
    commands->setFocused(true);
    require(host.handle({.type = KeyCopy}, {}));
    require(clipboard.getJson({"application/rpgmv-EventCommand"}) == group && clipboard.getJson({"application/rpgmz-EventCommand"}) == group);
    require(!pages.isModified() && host.selectReference(1, 0));
    commands->setFocused(true);
    require(host.handle({.type = KeyPaste}, {}));
    const auto& target = pages.document().at(1).at("list");
    require(original.size() == 1);
    const auto pasted = Json::array({group.front(), group.back(), original.back()});
    require(target == pasted && commands->isFocused() && commands->isRowSelected(0) && commands->isRowSelected(1));
    require(host.handle({.type = KeyCut}, {}) && target == original);
    require(pages.undo() && target == pasted && pages.undo(true) && target == original);
    require(pages.undo() && pages.undo() && !pages.isModified());

    host.refresh();
    require(host.selectReference(1, 0));
    commands->setFocused(true);
    require(clipboard.setText("Not a command"));
    require(host.handle({.type = KeyPaste}, {}) && !pages.isModified());
    require(clipboard.setJson({"application/rpgmz-EventCommand"}, Json::array({group.back()})));
    require(host.handle({.type = KeyPaste}, {}) && !pages.isModified());
    require(clipboard.setJson({"application/rpgmz-EventCommand"}, group));
    require(host.handle({.type = KeyCut}, {}) && !pages.isModified());
    require(clipboard.getJson({"application/rpgmz-EventCommand"}) == group);
    require(host.handle({.type = KeyPaste}, {}));
    require(target == pasted);
    require(pages.undo() && !pages.isModified());

    const auto loop = Json::parse(R"([{"code":112,"indent":0,"parameters":[]},{"code":0,"indent":1,"parameters":[]},
      {"code":413,"indent":0,"parameters":[]},{"code":0,"indent":0,"parameters":[]}])",
                                  nullptr, false);
    require(pages.set("/1/list", loop));
    host.refresh();
    require(host.selectReference(1, 1));
    commands->setFocused(true);
    require(host.handle({.type = KeyPaste}, {}));
    auto nested = group;
    for (auto& line : nested) {
      line.at("indent") = 1;
    }

    require(target == Json::array({loop.front(), nested.front(), nested.back(), loop.at(1), loop.at(2), loop.back()}));
    require(host.handle({.type = KeyCut}, {}) && target == loop);
    require(clipboard.getJson({"application/rpgmv-EventCommand"}) == nested);
    require(pages.undo() && pages.undo() && pages.undo() && !pages.isModified());
    host.refresh();

    const auto branch = Json::parse(R"([{"code":111,"indent":0,"parameters":[0,1,0]},
      {"code":230,"indent":1,"parameters":[15]},{"code":0,"indent":1,"parameters":[]},
      {"code":411,"indent":0,"parameters":[]},{"code":230,"indent":1,"parameters":[90]},
      {"code":0,"indent":1,"parameters":[]},{"code":412,"indent":0,"parameters":[]},{"code":0,"indent":0,"parameters":[]}])",
                                    nullptr, false);
    require(pages.set("/1/list", branch));
    host.refresh();
    require(host.selectReference(1, 1));
    const auto fold = glacier::util::rectCenter(commands->buttonRect(0));
    const auto sendFold = [&](glacier::render::InputEventType type, bool held) {
      host.handle({.type = type, .x = fold.x, .y = fold.y, .button = 1, .leftButtonHeld = held}, fold);
    };

    sendFold(MouseDown, true);
    sendFold(MouseMove, false);
    sendFold(MouseUp, false);
    require(commands->rowCount() == 8 && target == branch);

    sendFold(MouseDown, true);
    sendFold(MouseUp, false);
    require(commands->rowCount() == 6 && target == branch);
    require(host.selectReference(1, 1));
    require(commands->rowCount() == 8 && commands->selectedRow() == 1);

    const glacier::Vec2 guide{.x = fold.x, .y = glacier::util::rectCenter(commands->rowRect(1)).y};
    require(host.handle({.type = MouseDown, .x = guide.x, .y = guide.y, .button = 1, .clicks = 2}, guide));
    require(commands->rowCount() == 6 && target == branch);
    sendFold(MouseDown, true);
    sendFold(MouseUp, false);
    require(commands->rowCount() == 8 && target == branch);
    require(host.selectReference(1, 1));

    const auto clickRow = [&](int row, bool shift, bool control, bool alt) {
      const auto area = commands->rowRect(row);
      const glacier::Vec2 point{.x = area.x + 135, .y = area.y + 11};
      for (const auto type : {MouseMove, MouseDown, MouseUp}) {
        host.handle({.type = type, .x = point.x, .y = point.y, .button = 1, .clicks = 1, .shift = shift, .control = control, .alt = alt}, point);
      }
    };

    const auto checkRange = [&](int first, int last) {
      for (int row = 0; row < commands->rowCount(); ++row) {
        require(commands->isRowSelected(row) == (row >= first && row <= last));
      }
    };

    const auto rect = commands->rowRect(1);
    const glacier::Vec2 position{.x = rect.x + 135, .y = rect.y + 11};
    require(host.handle({.type = MouseDown, .x = position.x, .y = position.y, .button = 3}, position));
    require(host.editingEffects() && commands->selectedRow() == 1);
    require(host.handle({.type = KeyEscape}, {}) && !host.editingEffects());
    require(host.handle({.type = KeyMenu}, {}) && host.editingEffects());
    require(host.handle({.type = KeyEnter}, {}));
    auto* insert = host.commandEditor();
    require(insert != nullptr && insert->commandPicker().isOpen());
    auto* tabs = dynamic_cast<glacier::TabWidget*>(insert->commandPicker().findChild("commandTabs"));
    require(tabs != nullptr);
    tabs->setCurrentIndex(3);
    auto* message = dynamic_cast<glacier::PushButton*>(insert->commandPicker().findChild("command101"));
    require(message != nullptr && message->isVisible());
    message->click();
    auto* text = dynamic_cast<glacier::ScriptEditor*>(insert->findChild("dialogue"));
    auto* accept = dynamic_cast<glacier::PushButton*>(insert->findChild("ok"));
    require(text != nullptr && accept != nullptr && text->text().empty());
    text->setText("Before the wait");
    accept->click();
    require(!host.editingEffects() && target.size() == branch.size() + 2);
    require(target.at(1).at("code") == 101 && target.at(1).at("indent") == 1);
    require(target.at(2).at("code") == 401 && target.at(2).at("indent") == 1 && target.at(2).at("parameters").front() == "Before the wait");
    require(commands->isFocused() && commands->selectedRow() == 1);
    checkRange(1, 2);
    require(target.at(3) == branch.at(1) && pages.undo() && target == branch);
    host.refresh();
    require(host.selectReference(1, 1));

    clickRow(3, true, false, true);
    checkRange(0, 3);
    clickRow(3, true, false, true);
    checkRange(3, 6);
    clickRow(1, true, false, false);
    clickRow(2, true, false, false);
    checkRange(1, 1);
    clickRow(3, false, true, false);
    checkRange(0, 6);
    require(host.handle({.type = KeyCopy}, {}));
    auto block = branch;
    block.erase(block.end() - 1);
    require(clipboard.getJson({"application/rpgmz-EventCommand"}) == block);
    require(host.handle({.type = KeyHome}, {}) && host.handle({.type = KeyLeft}, {}));
    const int folded = commands->rowCount();
    require(folded < 8);
    require(host.handle({.type = KeyPaste}, {}) && commands->rowCount() == folded + 7);
    // Cut removes the entire conditional even when only its first arm is highlighted.
    checkRange(0, 2);
    require(host.handle({.type = KeyCut}, {}) && commands->rowCount() == folded && target == branch);
    host.undo(false);
    require(commands->rowCount() == folded + 7);
    checkRange(0, 2);
    host.undo(true);
    require(commands->rowCount() == folded && target == branch);
    require(host.handle({.type = KeyHome}, {}));
    require(host.handle({.type = KeySelectAll, .control = true}, {}));
    require(commands->rowCount() == folded);
    checkRange(0, folded - 2);
    require(host.handle({.type = KeyCopy}, {}));
    require(clipboard.getJson({"application/rpgmv-EventCommand"}) == block);
    require(host.handle({.type = KeyRight}, {}) && commands->rowCount() == 8);
    require(host.handle({.type = KeyEnd}, {}) && commands->selectedRow() == 7);
    require(host.handle({.type = KeySelectAll, .control = true}, {}));
    checkRange(0, 6);
    require(host.handle({.type = KeyCut}, {}) && target == original);
    require(host.handle({.type = KeySelectAll, .control = true}, {}));
    require(host.handle({.type = KeyCopy}, {}) && clipboard.getJson({"application/rpgmz-EventCommand"}) == block);
    require(host.handle({.type = KeyPaste}, {}) && target == branch);
    require(pages.undo() && pages.undo());
    require(pages.undo() && pages.undo());
    require(pages.undo() && !pages.isModified());
    host.refresh();
  }

  require(host.selectReference(1, -2) && commands->rowCount() == 1 && !host.pages().isModified());
  commands->setFocused(true);
  commands->setSelectedRow(0);
  host.handle({.type = KeyEnter}, {});
  require(host.editingEffects());
  host.open(5);
  require(!host.editingEffects() && !host.pages().isModified());

  const auto checkDialogue = [&](const char* field, const Json& original) {
    constexpr int commonEvents = 11;
    host.open(commonEvents);
    require(host.pages().set("/1/list", original));
    host.refresh();
    const auto edit = [&] {
      require(host.selectReference(1, 0));
      auto* table = dynamic_cast<glacier::TableView*>(host.findChild("list"));
      require(table != nullptr);
      table->setFocused(true);
      table->setSelectedRow(0);
      host.handle({.type = KeyEnter}, {});
      auto* dialog = host.commandEditor();
      require(dialog != nullptr && dialog->isOpen() && dialog->dialogue() == "First\nSecond");
      auto* input = dynamic_cast<glacier::ScriptEditor*>(dialog->findChild(field));
      require(input != nullptr && input->text() == "First\nSecond");
      input->setText("New\nBody");
      return dialog;
    };

    const auto current = [&] -> const Json& {
      return host.pages().document().at(1).at("list");
    };

    edit()->reject();
    require(current() == original);
    const auto* stale = edit();
    auto* apply = dynamic_cast<glacier::PushButton*>(stale->findChild("ok"));
    require(apply != nullptr && apply->isEnabled());
    auto imported = host.pages().document();
    imported.at(1).at("name") = "Imported common event";
    require(host.pages().set("", imported));
    apply->click();
    require(!stale->isOpen() && host.pages().document() == imported);
    require(host.pages().undo() && current() == original);
    host.refresh();

    const auto* dialog = edit();
    require(host.pages().set("/3/name", "Other event"));
    auto* ok = dynamic_cast<glacier::PushButton*>(dialog->findChild("ok"));
    require(ok != nullptr && ok->isEnabled());
    ok->click();
    auto expected = original;
    expected.at(1).at("parameters").front() = "New";
    expected.at(2).at("parameters").front() = "Body";
    require(!dialog->isOpen() && current() == expected);
    require(host.pages().undo() && current() == original);
    require(host.pages().undo(true) && current() == expected);
    require(host.pages().undo() && host.pages().undo() && current() == original);
    host.refresh();

    auto* conversion = edit();
    auto* change = dynamic_cast<glacier::PushButton*>(conversion->findChild("changeCommand"));
    require(change != nullptr && change->isEnabled());
    change->click();
    const bool scrolling = conversion->isMessage();
    auto* target = dynamic_cast<glacier::PushButton*>(conversion->commandPicker().findChild(scrolling ? "command105" : "command101"));
    require(target != nullptr && target->isVisible());
    target->click();
    require(conversion->isScrolling() == scrolling && conversion->dialogue() == "New\nBody");
    auto* confirm = dynamic_cast<glacier::PushButton*>(conversion->findChild("ok"));
    require(confirm != nullptr && confirm->isEnabled());
    confirm->click();
    const auto type = scrolling ? EventCode::Show_Scrolling_Text : EventCode::Show_Text;
    const auto line = scrolling ? EventCode::Next_Scrolling_Text : EventCode::Next_Text;
    require(current().size() == original.size() && current().front().at("code") == magic_enum::enum_integer(type));
    require(current().at(1).at("code") == magic_enum::enum_integer(line) && current().at(2).at("code") == magic_enum::enum_integer(line));
    require(current().at(1).at("extra") == 1 && current().at(1).at("parameters").front() == "New" && current().at(2).at("parameters").front() == "Body");
    const auto converted = current().dump();
    require(host.pages().undo() && current() == original);
    require(host.pages().undo(true) && current().dump() == converted);
    require(host.pages().undo() && host.pages().undo() && !host.pages().isModified());
  };

  checkDialogue("dialogue", Json::parse(R"([{"code":101,"indent":0,"parameters":["",0,0,2]},
      {"code":401,"indent":0,"parameters":["First"],"extra":1},{"code":401,"indent":0,"parameters":["Second"]},
      {"code":0,"indent":0,"parameters":[]}])",
                                        nullptr, false));
  checkDialogue("scrollText", Json::parse(R"([{"code":105,"indent":0,"parameters":[2,false]},
      {"code":405,"indent":0,"parameters":["First"],"extra":1},{"code":405,"indent":0,"parameters":["Second"]},
      {"code":0,"indent":0,"parameters":[]}])",
                                          nullptr, false));

  {
    auto& drafts = host.pages();
    const auto& list = drafts.document().at(1).at("list");
    const auto original = list;
    require(list.size() == 1 && list.front().at("code") == magic_enum::enum_integer(EventCode::Event_Dummy));
    for (const auto* path : {"/1/list/", "/1/list/99999999999999999999999", "/1/list/01", "/1/list/~2"}) {
      editor::DatabaseCommandController invalid(drafts, path, 0);
      require(!invalid.openRecord("/1") && !invalid.current());
      const editor::record::Selection selected{.pages = drafts, .category = drafts.category(), .path = path};
      require(selected.value().is_null());
    }

    require(editor::record::lookup(drafts.document().at(1), "list/0/code") == original.front().at("code"));
    require(editor::record::lookup(drafts.document().at(1), "list/").is_null());
    editor::DatabaseCommandController insert(drafts, "/1/list", 0);
    require(insert.openRecord("/1") && insert.command().empty());
    const Json condition = {{"code", magic_enum::enum_integer(EventCode::Conditional_Branch)}, {"indent", 0}, {"parameters", Json::array({0, 1, 0})}};
    require(!insert.openRecord("/3") && !insert.current() && !insert.apply(condition, {}) && !drafts.isModified());
    require(insert.openRecord("/1") && insert.apply(condition, {.withElse = true}));
    require(list.size() == 6 && list.at(2).at("code") == magic_enum::enum_integer(EventCode::Else) && list.at(4).at("code") == magic_enum::enum_integer(EventCode::End));
    require(list.at(1).at("indent") == 1 && list.at(3).at("indent") == 1 && list.back() == original.back());
    editor::DatabaseCommandController marker(drafts, "/1/list", 2);
    require(!marker.openRecord("/1"));
    editor::DatabaseCommandController change(drafts, "/1/list", 0);
    require(change.openRecord("/1") && change.hasElse());
    require(change.apply(condition, {}));
    require(list.size() == 4 && list.at(2).at("code") == magic_enum::enum_integer(EventCode::End));
    require(drafts.undo() && drafts.undo() && list == original && !drafts.isModified());
  }

  {
    constexpr int commonEvents = 11;
    host.open(commonEvents);
    const auto initial = Json::parse(R"([{"code":111,"indent":0,"parameters":[0,1,0]},{"code":0,"indent":1,"parameters":[]},
      {"code":411,"indent":0,"parameters":[]},{"code":230,"indent":1,"parameters":[30]},{"code":0,"indent":1,"parameters":[]},
      {"code":412,"indent":0,"parameters":[]},{"code":0,"indent":0,"parameters":[]}])",
                                     nullptr, false);
    require(host.pages().set("/1/list", initial));
    host.refresh();
    require(host.selectReference(1, 0));
    auto* table = dynamic_cast<glacier::TableView*>(host.findChild("list"));
    require(table != nullptr);
    table->setFocused(true);
    table->setSelectedRow(0);
    host.handle({.type = KeyEnter}, {});
    const auto* dialog = host.commandEditor();
    require(dialog != nullptr && dialog->isOpen());
    auto* branch = dynamic_cast<glacier::CheckBox*>(dialog->findChild("createElseBranch"));
    auto* confirm = dynamic_cast<glacier::PushButton*>(dialog->findChild("ok"));
    auto* state = dynamic_cast<glacier::ComboBox*>(dialog->findChild("switchState"));
    const auto* status = dynamic_cast<glacier::Label*>(dialog->findChild("status"));
    require(branch != nullptr && branch->isChecked() && confirm != nullptr && confirm->isEnabled());
    require(state != nullptr && state->currentIndex() == 0 && status != nullptr);
    state->setCurrentIndex(1);
    const auto* tabs = dynamic_cast<glacier::TabWidget*>(dialog->findChild("branchTabs"));
    require(tabs != nullptr && !tabs->scrollButtonsVisible());
    branch->click();
    confirm->click();
    require(dialog->isOpen() && !status->text().empty() && state->currentIndex() == 1 && !branch->isChecked());
    require(!host.selectReference(3, 0) && dialog->isOpen() && host.name().contains("Door"));
    const auto& list = host.pages().document().at(1).at("list");
    require(list == initial);
    branch->click();
    require(status->text().empty());
    confirm->click();
    auto expected = initial;
    expected.front().at("parameters").at(2) = 1;
    require(!dialog->isOpen() && list == expected);
    require(host.pages().undo() && list == initial);
    require(host.pages().undo(true) && list == expected);
    require(host.pages().undo() && host.pages().undo() && !host.pages().isModified());
  }

  const auto checkReferences = [&](int category, const char* field, const Json& entries) {
    host.open(category);
    auto records = host.pages().document();
    auto other = records.at(1);
    other.at("id") = 2;
    other.at("name") = "Other";
    other.at(field) = entries;
    records.push_back(other);
    require(host.pages().set("", records));
    host.refresh();
    require(host.selectReference(2, 1) && host.name().contains("Other"));
    require(!host.selectReference(1, 99) && host.name().contains("Other"));
    require(!host.selectReference(2, 2) && !host.selectReference(1, -1));
    advanced->setChecked(true);
    require(!host.selectReference(1, 99) && advanced->isChecked());
    require(host.selectReference(2, 0) && !advanced->isChecked());
    host.filter("Other", true);
    require(host.selectReference(2, 1) && !host.selectReference(1, 0));
    auto imported = records;
    imported.at(2).erase("id");
    require(host.pages().set("", std::move(imported)));
    host.refresh();
    require(host.selectReference(2, 1) && host.name().starts_with("0002"));
    require(host.pages().undo());
    host.filter("", true);
    require(host.pages().document() == records && host.pages().undo() && !host.pages().isModified());
  };

  checkReferences(2, "effects", Json::parse(R"([{"code":11,"dataId":0,"value1":0,"value2":5},{"code":12,"dataId":0,"value1":0,"value2":7}])", nullptr, false));
  checkReferences(4, "traits", Json::parse(R"([{"code":11,"dataId":1,"value":1},{"code":12,"dataId":2,"value":0.5}])", nullptr, false));

  if (argc > 1) {
    pages.setDirectory(argv[1]);
    require(pages.select(13));
    const auto& namesById = pages.document().at("elements");
    require(pages.select(2));
    const auto& skills = pages.document();
    require(skills.size() > 1);
    for (std::size_t index = 1; index < skills.size(); ++index) {
      const auto& skill = skills.at(index);
      if (skill.is_null()) {
        continue;
      }

      view.setRecord(std::format("/{}", index));
      const auto* element = combo("damage/elementId");
      const int id = skill.at("damage").at("elementId").get<int>();
      if (id == -1) {
        require(element->currentText() == "Normal Attack");
      } else if (id == 0) {
        require(element->currentText() == "None");
      } else if (id > 0 && static_cast<std::size_t>(id) < namesById.size() && !namesById.at(static_cast<std::size_t>(id)).empty()) {
        require(element->currentText() == namesById.at(static_cast<std::size_t>(id)).get_ref<const std::string&>());
      } else {
        require(element->currentText() == std::format("#{}", id));
      }
    }

    require(!pages.isModified());
  }

  fs::remove_all(root, ec);
}
