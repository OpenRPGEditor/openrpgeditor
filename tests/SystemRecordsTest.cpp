#include "Editor/Database/SystemRecords.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "glacier/Glacier.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <source_location>

namespace {
using namespace glacier;
namespace fs = std::filesystem;
using Json = editor::DatabasePages::Json;

void require(bool passed, std::source_location location = std::source_location::current()) {
  if (!passed) {
    std::fprintf(stderr, "System records check failed at line %u\n", location.line());
    std::exit(EXIT_FAILURE);
  }
}

struct Fixture {
  fs::path path;
  ~Fixture() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};

void exercise(bool mz) {
  using enum render::InputEventType;
  std::error_code ec;
  const auto root = fs::temp_directory_path(ec) / std::format("ore-system-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  require(!ec && fs::create_directories(root / "data", ec));
  Fixture fixture{root};
  auto document = Json::parse(R"({
    "gameTitle":"Sample","currencyUnit":"G","partyMembers":[1,2],"optDisplayTp":true,"optSideView":false,"optDrawTitle":true,
    "battleback1Name":"Sea","battleback2Name":"Sky","title1Name":"Clouds","title2Name":"Castle","titleBgm":{"name":"Theme","pitch":100},
    "elements":["","Fire","Ice"],"armorTypes":["","Shield"],"skillTypes":["","Magic"],"weaponTypes":["","Sword"],"equipTypes":["","Weapon"],
    "terms":{"basic":["Level","Lv"],"params":["Max HP","Max MP"],"commands":["Fight",null],"messages":{"a/b~c":"Value %1"}},
    "extension":{"keep":23}
  })",
                              nullptr, false);
  if (mz) {
    document["advanced"] = {{"fontSize", 26}};
    document["optAutosave"] = true;
    document["itemCategories"] = {true, true, true, true};
  }
  const auto file = root / "data/System.json";
  std::ofstream(file) << document;
  editor::DatabasePages pages;
  pages.setDirectory(root / "data");
  editor::SystemRecords editor(pages);
  const Rect area{15, 24, 960, 625};
  editor.setGeometry(area);
  const auto open = [&](int page) {
    require(pages.select(page));
    editor.refresh();
  };
  const auto find = [&]<class T>(std::string_view name) {
    auto* widget = dynamic_cast<T*>(editor.findChild(name));
    require(widget != nullptr);
    return widget;
  };
  const auto click = [&](Rect rect) {
    const auto p = util::rectCenter(rect);
    require(area.contains(p));
    for (auto type : {MouseMove, MouseDown, MouseUp})
      editor.handle({.type = type, .x = p.x, .y = p.y, .button = 1}, area);
  };
  const auto type = [&](std::string_view name, std::string text) {
    click(find.operator()<LineEdit>(name)->geometry());
    require(editor.handle({.type = TextInput, .text = std::move(text)}, area));
  };
  open(12);
  require(!pages.isModified());
  type("gameTitle", "!");
  require(pages.document()["gameTitle"] == "Sample!");
  click(find.operator()<CheckBox>("optDisplayTp")->geometry());
  require(pages.document()["optDisplayTp"] == false);
  require(find.operator()<CheckBox>("optAutosave")->isVisible() == mz);
  if (mz) {
    click(find.operator()<CheckBox>("optAutosave")->geometry());
    require(pages.document()["optAutosave"] == false);
  }
  bool picked = false;
  editor.imagePairRequested.connect(
      [&](std::string left, std::string right, std::string first, std::string second) { picked = left == "titles1" && right == "titles2" && first == "Clouds" && second == "Castle"; });
  click(find.operator()<PushButton>("titleImages")->geometry());
  require(picked);
  editor.setImagePair("Sun", "Ocean");
  require(pages.document()["title1Name"] == "Sun" && pages.document()["title2Name"] == "Ocean");
  require(pages.undo() && pages.document()["title1Name"] == "Clouds" && pages.document()["title2Name"] == "Castle");
  editor.refresh();
  auto* music = find.operator()<TableView>("music");
  require(music->rowCount() == 1);
  click(music->rowRect(0));
  auto* pitch = find.operator()<SpinBox>("pitch");
  require(pitch->isEnabled() && pitch->value() == 100);
  pitch->setValue(112);
  find.operator()<LineEdit>("value")->setText("Theme 2");
  click(find.operator()<PushButton>("apply")->geometry());
  require(pages.document()["titleBgm"]["pitch"] == 112 && pages.document()["titleBgm"]["name"] == "Theme 2");
  require(pages.undo() && pages.document()["titleBgm"] == document["titleBgm"]);
  editor.refresh();
  click(find.operator()<TabWidget>("sections")->tabRect(1));
  require(find.operator()<Widget>("categories")->isVisible() == mz);
  if (mz) {
    auto* advanced = find.operator()<TableView>("advanced");
    int row = 0;
    while (row < advanced->rowCount() && advanced->cellText(row, 0) != "Font Size")
      ++row;
    require(row < advanced->rowCount());
    click(advanced->rowRect(row));
    auto* value = find.operator()<LineEdit>("value");
    value->setText("32");
    click(find.operator()<PushButton>("apply")->geometry());
    require(pages.document()["advanced"]["fontSize"] == 32);
  }
  open(13);
  auto* elements = find.operator()<TableView>("elements");
  require(elements->columnCount() == 1 && elements->rowCount() == 2 && elements->cellText(1, 0) == "02  Ice");
  click(elements->rowRect(1));
  type("elementsName", "!");
  require(pages.document()["elements"] == Json::array({"", "Fire", "Ice!"}));
  find.operator()<SpinBox>("elementsMax")->setValue(3);
  click(find.operator()<PushButton>("elementsResize")->geometry());
  require(pages.document()["elements"] == Json::array({"", "Fire", "Ice!", ""}));
  open(14);
  require(pages.undo());
  editor.refresh();
  require(pages.document()["elements"].size() == 3);
  type("terms/basic/1", ".");
  require(pages.document()["terms"]["basic"][1] == "Lv.");
  auto* tabs = find.operator()<TabWidget>("sections");
  click(tabs->tabRect(1));
  type("terms/params/0", "!");
  require(pages.document()["terms"]["params"][0] == "Max HP!");
  click(tabs->tabRect(2));
  require(!find.operator()<LineEdit>("terms/commands/1")->isEnabled());
  click(tabs->tabRect(3));
  type("messageText", "!");
  require(pages.document()["terms"]["messages"]["a/b~c"] == "Value %1!");
  require(pages.save() && !pages.isModified());
  const auto saved = Json::parse(std::ifstream(file), nullptr, false);
  require(saved["extension"] == document["extension"] && saved.contains("advanced") == mz && saved["gameTitle"] == "Sample!");
}
} // namespace
int main() {
  exercise(false);
  exercise(true);
}
