#include "Editor/Database/DatabasePageEditor.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <print>
#include <source_location>
#include <string>
#include <string_view>
#include <system_error>

namespace {
namespace fs = std::filesystem;
using Json = editor::DatabasePages::Json;

void require(bool passed, std::source_location loc = std::source_location::current()) {
  if (!passed) {
    std::println(stderr, "Mapping editor test failed at {}", loc.line());
    std::exit(EXIT_FAILURE); // NOLINT(concurrency-mt-unsafe) End this single-threaded test on failure.
  }
}
} // namespace

int main() {
  std::error_code ec;
  const auto root = fs::temp_directory_path(ec) / std::format("ore-mappings-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  const auto data = root / "data";
  require(!ec && fs::create_directories(data, ec));
  glacier::translations().setPseudoTranslationEnabled(true);
  editor::DatabasePageEditor host;
  auto& pages = host.pages();
  pages.setDirectory(data);
  const auto config = root / "oreconfig";
  const auto input = config / "LCFMapping.json";
  require(!pages.selectMapping(17) && fs::create_directory(config, ec));
  host.setGeometry({.width = 960, .height = 665});
  host.open(17);
  require(pages.file() == input && !pages.isModified() && !fs::exists(input));
  auto find = [&]<class T>(std::string_view id) {
    auto* control = dynamic_cast<T*>(host.findChild(id));
    require(control != nullptr);
    return control;
  };

  const auto* tabs = find.operator()<glacier::TabWidget>("mappingTabs");
  const auto* groups = find.operator()<glacier::TabWidget>("importTabs");
  auto* list = find.operator()<glacier::TableView>("mappingList");
  const auto spin = [&](const char* id) {
    return find.operator()<glacier::SpinBox>(id);
  };

  const auto name = [&](const char* id) {
    return find.operator()<glacier::LineEdit>(id);
  };

  using enum glacier::render::InputEventType;
  const auto pointer = [&](glacier::Rect rect) {
    const auto point = glacier::util::rectCenter(rect);
    require(host.geometry().contains(point));
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      host.handle({.type = type, .x = point.x, .y = point.y, .button = 1}, point);
    }
  };

  const auto click = [&](std::string_view id) {
    pointer(find.operator()<glacier::PushButton>(id)->geometry());
  };

  const auto selectTab = [&](const glacier::TabWidget& bar, int index) {
    for (int step = 0; step < bar.count(); ++step) {
      const auto tab = bar.tabRect(index);
      const auto center = glacier::util::rectCenter(tab);
      if (bar.tabAt(center) == index) {
        pointer(tab);
        return;
      }

      pointer(bar.scrollButtonRect(center.x > glacier::util::rectCenter(bar.geometry()).x));
    }

    require(false);
  };

  const auto focus = [&](auto* control) {
    pointer(control->geometry());
    require(control->isFocused());
  };

  const auto key = [&](glacier::render::InputEventType type) {
    require(host.handle({.type = type}, {}));
  };

  require(tabs->currentIndex() == 3 && list->rowCount() == 0);
  selectTab(*tabs, 2);
  require(tabs->currentIndex() == 3 && pages.file() == input);
  spin("sourceId")->setValue(11);
  spin("targetId")->setValue(930);
  click("applyMapping");
  require(list->rowCount() == 1 && pages.document().at("variable_mapping").at(0) == Json::array({11, 930}));
  click("newMapping");
  spin("sourceId")->setValue(11);
  click("applyMapping");
  require(list->rowCount() == 1 && pages.document().at("variable_mapping").at(0).at(1) == 930);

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
  selectTab(*groups, 1);
  selectTab(*groups, 0);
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
    selectTab(*groups, i);
    spin("sourceId")->setValue(71);
    click("applyMapping");
    require(list->rowCount() == 1);
  }

  for (int i = 5; i < 8; ++i) {
    selectTab(*groups, i);
    name("sourceName")->setText("folder/~asset");
    name("targetName")->setText("Jump1");
    click("applyMapping");
    require(list->rowCount() == 1);
  }

  require(pages.document().at("characterName_mapping").at("folder/~asset") == "Jump1");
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
  require(pages.document().at("extra") == Json::array({42}) && pages.document().at("characterName_mapping").at("folder/~asset") == "Jump1");
  click("deleteMapping");
  require(!pages.currentModified() && pages.document().at("characterName_mapping").contains("folder/~asset"));
  std::ofstream(config / "config.json") << R"({"objectLimits":{"variables":10001,"switches":5501}})";
  std::ofstream(data / "System.json") << R"({"variables":["","Counter"],"switches":["","Gate"],"extra":4})";
  std::ofstream(data / "CommonEvents.json") << R"([null,{"id":1,"name":"A"},null,{"id":3,"name":"B"}])";
  selectTab(*tabs, 0);
  require(pages.file() == data / "System.json" && list->rowCount() == 1);
  name("entryName")->setText("Count");
  constexpr std::array markers{"ඞ", "⇄", "⌘", "≈", "∞", "▼"};
  const auto* firstMarker = find.operator()<glacier::PushButton>("marker0");
  const auto* secondMarker = find.operator()<glacier::PushButton>("marker1");
  require(!firstMarker->toolTip().empty() && !find.operator()<glacier::Widget>("formatHelp")->toolTip().empty());
  const auto origin = glacier::util::rectCenter(firstMarker->geometry());
  const auto openMarkers = [&] {
    for (const auto type : {MouseDown, MouseUp}) {
      require(host.handle({.type = type, .x = origin.x, .y = origin.y, .button = 3}, origin));
    }
  };

  openMarkers();
  require(host.handle({.type = KeyEscape}, origin));
  require(firstMarker->text() == markers.front() && name("entryName")->text() == "Count");
  openMarkers();
  const glacier::Vec2 second{.x = origin.x + 16, .y = origin.y + 39};
  require(host.handle({.type = MouseDown, .x = second.x, .y = second.y, .button = 1}, second));
  host.handle({.type = MouseUp, .x = second.x, .y = second.y, .button = 1}, second);
  require(firstMarker->text() == markers.at(1) && secondMarker->text() == markers.front());
  require(pages.document().at("variables").at(1) == "Count");
  click("marker0");
  require(pages.document().at("variables").at(1) == "Count⇄" && pages.undo());
  host.refresh();
  openMarkers();
  const glacier::Vec2 first{.x = origin.x + 16, .y = origin.y + 12};
  require(host.handle({.type = MouseDown, .x = first.x, .y = first.y, .button = 1}, first));
  host.handle({.type = MouseUp, .x = first.x, .y = first.y, .button = 1}, first);

  std::string expected = "Count";
  for (std::size_t index = 0; index < markers.size(); ++index) {
    const auto id = std::format("marker{}", index);
    const auto* const symbol = markers.at(index);
    require(find.operator()<glacier::PushButton>(id)->text() == symbol);
    click(id);
    expected += symbol;
    require(pages.document().at("variables").at(1) == expected);
  }

  require(pages.save() && pages.reload());
  host.refresh();
  require(name("entryName")->text() == expected && expected == "Countඞ⇄⌘≈∞▼");
  require(spin("maximum")->maximum() == 10001);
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
  selectTab(*tabs, 1);
  require(name("entryName")->text() == "Gate" && spin("maximum")->maximum() == 5501);
  click("marker1");
  require(pages.document().at("switches").at(1) == "Gate⇄" && pages.undo());
  host.refresh();
  spin("maximum")->setValue(largeCount);
  click("resize");
  require(list->rowCount() == largeCount && pages.document().at("switches").at(1) == "Gate");
  require(pages.undo());
  selectTab(*tabs, 2);
  require(list->rowCount() == 2);
  list->setSelectedRow(1);
  host.filter("B", true);
  require(list->rowCount() == 1);
  host.filter("", false);
  require(list->selectedRow() == 1 && name("entryName")->text() == "B");
  click("marker2");
  require(pages.document().at(3).at("name") == "B⌘" && pages.undo());
  host.refresh();
  name("entryName")->setText("Other");
  require(pages.document().at(3).at("name") == "Other" && pages.document().at(2).is_null());
  selectTab(*tabs, 3);
  require(tabs->currentIndex() == 3 && pages.file() == input);
  require(pages.select(11) && pages.undo() && pages.document().at(3).at("name") == "B");
  require(pages.save());
  std::ofstream(input) << R"({"variable_mapping":[[1,3],[1,4]]})";
  pages.setDirectory(data);
  require(!pages.selectMapping(17) && !pages.isModified());
  fs::remove_all(root, ec);
}
