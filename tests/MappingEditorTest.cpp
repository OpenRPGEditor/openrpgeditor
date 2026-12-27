#include "Editor/Database/MappingEditor.hpp"
#include "Editor/Database/DatabasePageEditor.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <source_location>

namespace {
namespace fs = std::filesystem;
using Json = editor::DatabasePages::Json;

void require(bool passed, std::source_location loc = std::source_location::current()) {
  if (!passed) {
    std::fprintf(stderr, "Mapping editor test failed at %u\n", loc.line());
    std::exit(EXIT_FAILURE);
  }
}
} // namespace

int main() {
  std::error_code ec;
  const auto root = fs::temp_directory_path(ec) / std::format("ore-mappings-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  const auto data = root / "data";
  require(!ec && fs::create_directories(data, ec));
  editor::DatabasePageEditor host;
  auto& pages = host.pages();
  pages.setDirectory(data);
  auto config = root / "oreconfig";
  auto input = config / "LCFMapping.json";
  require(!pages.selectMapping(17) && fs::create_directory(config, ec));
  host.setGeometry({0, 0, 960, 665});
  host.open(17);
  require(pages.file() == input && !pages.isModified() && !fs::exists(input));
  auto find = [&]<class T>(std::string_view id) {
    auto* control = dynamic_cast<T*>(host.findChild(id));
    require(control != nullptr);
    return control;
  };

  auto* tabs = find.operator()<glacier::TabWidget>("mappingTabs");
  auto* groups = find.operator()<glacier::TabWidget>("importTabs");
  auto* list = find.operator()<glacier::TableView>("mappingList");
  auto spin = [&](const char* id) {
    return find.operator()<glacier::SpinBox>(id);
  };

  auto name = [&](const char* id) {
    return find.operator()<glacier::LineEdit>(id);
  };

  auto click = [&](const char* id) {
    find.operator()<glacier::PushButton>(id)->click();
  };

  using enum glacier::render::InputEventType;
  const auto focus = [&](auto* control) {
    const auto point = glacier::util::rectCenter(control->geometry());
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      host.handle({.type = type, .x = point.x, .y = point.y, .button = 1}, point);
    }

    require(control->isFocused());
  };

  const auto key = [&](glacier::render::InputEventType type) {
    require(host.handle({.type = type}, {}));
  };

  require(tabs->currentIndex() == 3 && list->rowCount() == 0);
  tabs->setCurrentIndex(2);
  require(tabs->currentIndex() == 3 && pages.file() == input);
  spin("sourceId")->setValue(11);
  spin("targetId")->setValue(930);
  click("applyMapping");
  require(list->rowCount() == 1 && pages.document()["variable_mapping"][0] == Json::array({11, 930}));
  click("newMapping");
  spin("sourceId")->setValue(11);
  click("applyMapping");
  require(list->rowCount() == 1 && pages.document()["variable_mapping"][0][1] == 930);

  list->setSelectedRow(0);
  focus(spin("targetId"));
  key(KeySelectAll);
  require(host.handle({.type = TextInput, .text = "931"}, {}));
  key(KeyEnter);
  require(pages.document().at("variable_mapping").at(0) == Json::array({11, 931}));
  require(pages.undo());
  host.refresh();
  require(spin("targetId")->value() == 930);

  // Another import can insert a row before the one that is still selected.
  constexpr std::string_view variables = "/variable_mapping";
  host.refresh();
  require(pages.set(variables, Json::array({Json::array({7, 8}), Json::array({11, 930})})));
  click("deleteMapping");
  require(pages.document().at("variable_mapping") == Json::array({Json::array({7, 8})}));
  require(pages.undo() && pages.undo());
  host.refresh();

  click("newMapping");
  spin("sourceId")->setValue(0);
  spin("targetId")->setValue(42);
  click("applyMapping");
  require(list->selectedRow() == 1);
  groups->setCurrentIndex(1);
  groups->setCurrentIndex(0);
  require(list->selectedRow() == 1 && spin("sourceId")->value() == 0);
  host.filter("42", false);
  require(list->rowCount() == 1);
  host.filter("", false);
  require(list->selectedRow() == 1 && spin("sourceId")->value() == 0);
  require(pages.undo());
  host.refresh();

  // An updated target must not be overwritten by the old form.
  require(pages.set("/variable_mapping/0/1", 54));
  spin("targetId")->setValue(55);
  click("applyMapping");
  require(spin("targetId")->value() == 54 && pages.document().at("variable_mapping").front().at(1) == 54);
  require(pages.undo());
  host.refresh();

  for (int i = 1; i < 5; ++i) {
    groups->setCurrentIndex(i);
    spin("sourceId")->setValue(71);
    click("applyMapping");
    require(list->rowCount() == 1);
  }

  for (int i = 5; i < 8; ++i) {
    groups->setCurrentIndex(i);
    name("sourceName")->setText("folder/~asset");
    name("targetName")->setText("Jump1");
    click("applyMapping");
    require(list->rowCount() == 1);
  }

  require(pages.document()["characterName_mapping"]["folder/~asset"] == "Jump1");
  click("newMapping");
  name("sourceName")->setText("Hero");
  name("targetName")->setText("Actor1");
  click("applyMapping");
  require(list->selectedRow() == 1 && name("sourceName")->text() == "Hero");
  host.filter("Hero", true);
  require(list->rowCount() == 1 && name("sourceName")->text() == "Hero");
  host.filter("", true);
  require(list->selectedRow() == 1 && name("sourceName")->text() == "Hero");
  // Add starts a new mapping without applying the pending target to Hero.
  focus(name("targetName"));
  name("targetName")->setText("Draft");
  key(KeyTab);
  require(find.operator()<glacier::PushButton>("newMapping")->isFocused());
  key(KeyEnter);
  require(list->selectedRow() == -1 && name("sourceName")->text().empty());
  require(pages.document().at("characterName_mapping").at("Hero") == "Actor1");
  name("sourceName")->setText("Guest");
  name("targetName")->setText("Actor2");
  key(KeyTab);
  require(find.operator()<glacier::PushButton>("applyMapping")->isFocused());
  key(KeyEnter);
  require(pages.document().at("characterName_mapping").at("Guest") == "Actor2");
  key(KeyTab);
  require(find.operator()<glacier::PushButton>("deleteMapping")->isFocused());
  key(KeyEnter);
  require(!pages.document().at("characterName_mapping").contains("Guest"));
  require(pages.undo() && pages.undo());
  host.refresh();
  list->setSelectedRow(1);
  require(name("sourceName")->text() == "Hero");
  click("deleteMapping");
  require(pages.document().at("characterName_mapping").contains("folder/~asset") && !pages.document().at("characterName_mapping").contains("Hero"));
  require(pages.undo());
  host.refresh();
  host.filter("folder", true);
  name("sourceName")->setText("Walker");
  click("applyMapping");
  require(list->rowCount() == 1 && name("sourceName")->text() == "Walker");
  require(pages.undo());
  host.filter("", false);
  list->setSelectedRow(0);
  name("sourceName")->setText("Hero");
  click("applyMapping");
  require(list->rowCount() == 2 && pages.document().at("characterName_mapping").at("Hero") == "Actor1");
  name("sourceName")->setText("NPC");
  click("applyMapping");
  require(name("sourceName")->text() == "NPC" && name("targetName")->text() == "Jump1");
  host.filter("NPC", true);
  require(list->rowCount() == 1 && name("sourceName")->text() == "NPC");
  require(pages.set("/characterName_mapping/NPC", "Newer"));
  click("deleteMapping");
  require(list->rowCount() == 1 && name("targetName")->text() == "Newer");
  click("deleteMapping");
  require(list->rowCount() == 0 && pages.document().at("characterName_mapping").at("Hero") == "Actor1");
  require(pages.undo() && pages.undo() && pages.undo() && pages.undo());
  host.filter("", false);
  require(list->rowCount() == 1 && name("sourceName")->text() == "folder/~asset");
  click("deleteMapping");
  require(list->rowCount() == 0 && pages.undo());
  host.refresh();
  require(list->rowCount() == 1);
  require(pages.set("/extra", Json::array({42})));
  require(fs::remove(config, ec) && !pages.set("/extra", false) && !pages.save() && !fs::exists(input));
  require(fs::create_directory(config, ec) && pages.save() && pages.reload());
  require(pages.document()["extra"] == Json::array({42}) && pages.document()["characterName_mapping"]["folder/~asset"] == "Jump1");
  click("deleteMapping");
  require(!pages.currentModified() && pages.document().at("characterName_mapping").contains("folder/~asset"));
  std::ofstream(data / "System.json") << R"({"variables":["","Counter"],"switches":["","Gate"],"extra":4})";
  std::ofstream(data / "CommonEvents.json") << R"([null,{"id":1,"name":"A"},null,{"id":3,"name":"B"}])";
  tabs->setCurrentIndex(0);
  require(pages.file() == data / "System.json" && list->rowCount() == 1);
  name("entryName")->setText("Count");
  click("marker5");
  require(pages.document()["variables"][1] == "Count▼");
  constexpr int largeCount = 5501;
  spin("maximum")->setValue(largeCount);
  click("resize");
  require(list->rowCount() == largeCount && spin("maximum")->value() == largeCount);
  require(find.operator()<glacier::PushButton>("resize")->isEnabled());
  require(pages.undo());
  host.refresh();
  require(list->rowCount() == 1);
  spin("maximum")->setValue(4);
  click("resize");
  require(list->rowCount() == 4);
  spin("maximum")->setValue(2);
  click("resize");
  require(list->rowCount() == 4);
  require(pages.set("/variables/4", "New variable"));
  click("resize");
  require(pages.document().at("variables").at(4) == "New variable");
  spin("maximum")->setValue(3);
  spin("maximum")->setValue(2);
  click("resize");
  require(list->rowCount() == 4);
  click("resize");
  require(list->rowCount() == 2);
  require(pages.undo() && pages.document().at("variables").at(4) == "New variable");
  require(pages.undo(true));
  tabs->setCurrentIndex(1);
  require(name("entryName")->text() == "Gate");
  spin("maximum")->setValue(largeCount);
  click("resize");
  require(list->rowCount() == largeCount && pages.document().at("switches").at(1) == "Gate");
  require(pages.undo());
  tabs->setCurrentIndex(2);
  require(list->rowCount() == 2);
  list->setSelectedRow(1);
  host.filter("B", true);
  require(list->rowCount() == 1);
  host.filter("", false);
  require(list->selectedRow() == 1 && name("entryName")->text() == "B");
  name("entryName")->setText("Other");
  require(pages.document()[3]["name"] == "Other" && pages.document()[2].is_null());
  require(pages.select(11) && pages.undo() && pages.document()[3]["name"] == "B");
  require(pages.save());
  std::ofstream(input) << R"({"variable_mapping":[[1,3],[1,4]]})";
  pages.setDirectory(data);
  require(!pages.selectMapping(17) && !pages.isModified());
  fs::remove_all(root, ec);
}
