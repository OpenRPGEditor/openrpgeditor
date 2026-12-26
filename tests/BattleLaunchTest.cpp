#include "Database/DatabaseFiles.hpp"
#include "Editor/Database/BattleTest.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/TilesetEditor.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <source_location>

namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;

void require(bool ok, std::source_location line = std::source_location::current()) {
  if (!ok) {
    std::fprintf(stderr, "Battle test failed at line %u\n", line.line());
    std::exit(EXIT_FAILURE);
  }
}

Json read(const fs::path& path) {
  std::ifstream file(path);
  return Json::parse(file, nullptr, false);
}
} // namespace

int main() {
  using enum glacier::render::InputEventType;
  std::error_code ec;
  const auto root = fs::temp_directory_path(ec) / std::format("ore-battle-test-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  const auto data = root / "data";
  require(!ec && fs::create_directories(data, ec));
  rpgm::DatabaseDocuments documents(data);
  require(rpgm::files::mapName(1) == "Map001.json" && rpgm::files::mapName(1000) == "Map1000.json");
  require(root / rpgm::files::projectRelative(rpgm::files::SYSTEM) == data / "System.json");
  editor::BattleTest test;
  require(!test.prepare(documents, 1) && !test.error().empty() && test.directory().empty());
  require(fs::create_directory(root / "js", ec));
  std::ofstream(root / "index.html") << "<!doctype html>";
  for (auto name : {"Actors", "Classes", "Skills", "Items", "Weapons", "Armors", "Enemies", "States", "Animations", "CommonEvents", "MapInfos"}) {
    std::ofstream(data / std::format("{}.json", name)) << "[null]";
  }

  std::ofstream(data / "System.json") << R"({"testTroopId":7,"testBattlers":[{"actorId":1,"level":8,"equips":[]}],"advanced":{"screenScale":2},"custom":"preserved"})";
  std::ofstream(data / "Troops.json")
      << R"([null,{"id":1,"name":"Bats","members":[{"enemyId":1,"x":408,"y":312,"hidden":false}],"pages":[{"span":1,"conditions":{},"list":[{"code":0,"indent":0,"parameters":[]}]}]}])";
  std::ofstream(data / "Tilesets.json") << R"([null,{"id":1,"name":"Field","tilesetNames":["","","","","","","","",""],"flags":[]}])";
  std::ofstream(data / "Enemies.json") << R"([null,{"id":1,"name":"Bat"}])";
  std::ofstream(data / "Actors.json") << R"([null,{"id":1,"name":"Hero"}])";
  std::ofstream(data / "Test_System.json") << "{}";
  require(!test.prepare(documents, 8) && test.directory().empty());
  glacier::render::Renderer renderer({.backend = glacier::render::BackendType::Null});
  editor::TilesetEditor editor;
  const auto db = data / "Tilesets.json";
  require(editor.loadTilesets(db, {}, documents.find(db).get()));
  editor.setGroupedObjects(true);
  editor.bindDatabase(db, nullptr);
  editor.setGeometry({0, 0, 1280, 720});
  const auto* troops = dynamic_cast<glacier::PushButton*>(editor.findChild("categoryTroops"));
  require(troops != nullptr);
  const auto point = glacier::util::rectCenter(troops->geometry());
  for (const auto type : {MouseMove, MouseDown, MouseUp}) {
    editor.handle(renderer, {.type = type, .x = point.x, .y = point.y, .button = 1});
  }

  require(troops->isFocused() && troops->isChecked() && editor.currentCategory() == 7);
  editor.handle(renderer, {.type = KeyDown});
  require(!troops->isChecked() && editor.currentCategory() == 8);
  editor.handle(renderer, {.type = KeyEnd});
  require(editor.currentCategory() == editor::DatabasePages::standardCategories - 1);
  editor.handle(renderer, {.type = KeyHome});
  // The incomplete actor fixture disables Actors. Home skips it.
  require(!editor.categoryAvailable(0) && editor.currentCategory() == 1);
  ore::script::PluginUi weather;
  ore::script::PluginUi other;
  constexpr auto source = R"(
    void buildUi() {
      ui::registerDatabaseTab("weather", "Weather", "weather");
    }

    void weather() {
      ui::lineEdit("state", "Clear");
      ui::button("change", "Change");
    }

    void onUiEvent(const string &in id, const string &in action, const string &in value) {
      if (id == "change") {
        ui::setValue("state", "Rain");
      }
    }
  )";
  require(weather.loadScript(source) && other.loadScript(source));
  editor.updatePluginTabs(weather);
  const auto* tabButton = dynamic_cast<glacier::PushButton*>(editor.findChild("pluginCategory.weather"));
  require(tabButton != nullptr);
  const auto click = [&](const glacier::Widget& widget) {
    const auto center = glacier::util::rectCenter(widget.geometry());
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      editor.handle(renderer, {.type = type, .x = center.x, .y = center.y, .button = 1});
    }
  };

  float recordWidth{};
  for (const int category : {3, 5, 6, 7, 10}) {
    editor.showCategory(category);
    const char* id = "recordsMaximum";
    if (category == 3) {
      id = "itemsMaximum";
    } else if (category == 10) {
      id = "tilesetMaximum";
    }

    const auto* maximum = dynamic_cast<glacier::PushButton*>(editor.findChild(id));
    require(maximum != nullptr && maximum->isVisible() && maximum->isEnabled());
    const auto area = maximum->geometry();
    require(area.height > 0 && area.width > 0);
    if (recordWidth != 0) {
      require(std::abs(recordWidth - area.width) < .01F);
    }

    recordWidth = area.width;
    click(*maximum);
    require(editor.editingOverlay());
    editor.handle(renderer, {.type = TextInput, .text = category == 5 ? "10001" : "3"});
    editor.handle(renderer, {.type = KeyEnter});
    require(!editor.editingOverlay() && editor.isModified());
    editor.undo();
    require(!editor.isModified());
    click(*maximum);
    require(editor.editingOverlay());
    editor.handle(renderer, {.type = KeyEscape});
    require(!editor.editingOverlay() && !editor.isModified());
  }

  click(*tabButton);
  const auto* form = editor.activePluginTab();
  require(form != nullptr && editor.categoryTitle() == "Weather" && !editor.showingPage());
  const auto* change = form->view().widget("change");
  require(change != nullptr);
  click(*change);
  require(form->view().value("state") == "Rain" && !editor.isModified());
  editor.updatePluginTabs(other);
  require(editor.activePluginTab() == form);
  require(weather.loadScript(R"(void buildUi() { ui::registerDatabaseTab("weather", "Bad", "empty"); } void empty() {})"));
  editor.updatePluginTabs(weather);
  require(editor.activePluginTab() == form && form->view().value("state") == "Rain");
  require(weather.loadScript(source));
  editor.updatePluginTabs(weather);
  require(editor.activePluginTab() != nullptr && editor.activePluginTab()->view().value("state") == "Clear");
  editor.removePluginTabs(other);
  require(editor.activePluginTab() != nullptr && editor.categoryTitle() == "Weather");
  editor.removePluginTabs(weather);
  require(editor.activePluginTab() == nullptr && editor.currentCategory() == 10 && !editor.isModified());

  editor.showCategory(7);
  require(troops->isChecked() && !editor.isModified());
  editor::DatabasePageEditor* page{};
  for (auto& child : editor.children()) {
    if (auto* p = dynamic_cast<editor::DatabasePageEditor*>(child.get())) {
      page = p;
    }
  }

  require(page && page->groupedObjects());
  editor.setGroupedObjects(false);
  require(!page->groupedObjects());
  int requested{};
  editor.battleTestRequested.connect([&](int id) {
    requested = id;
  });

  auto* button = dynamic_cast<glacier::PushButton*>(editor.findChild("battleTest"));
  require(button);
  const auto pos = glacier::util::rectCenter(button->geometry());
  for (auto type : {MouseMove, MouseDown, MouseUp}) {
    editor.handle(renderer, {.type = type, .x = pos.x, .y = pos.y, .button = 1});
  }

  require(requested == 1);
  require(page->pages().set("/1/name", "Unsaved"));
  auto overlay = [&](std::string_view name, Json& value) {
    editor.overlayBattleData(name, value);
  };

  const auto loaded = documents.find(data / "Troops.json");
  require(loaded && test.prepare(documents, requested, overlay));
  require(documents.find(rpgm::files::dataFile(documents.directory(), rpgm::files::TROOPS)) == loaded);
  const auto session = test.directory();
  size_t count = 0;
  for (fs::directory_iterator entry(session / "data", ec), end; !ec && entry != end; entry.increment(ec)) {
    ++count;
  }

  require(!ec && count == 14);
  for (const auto* name : {"Actors", "Classes", "Skills", "Items", "Weapons", "Armors", "Enemies", "Troops", "States", "Animations", "Tilesets", "CommonEvents", "System", "MapInfos"}) {
    require(fs::is_regular_file(session / "data" / std::format("Test_{}.json", name), ec) && !ec);
  }

  const auto settings = read(session / "data/Test_System.json");
  require(settings["testTroopId"] == 1 && settings["advanced"]["windowOpacity"] == 192 && settings["advanced"]["screenScale"] == 2 && settings["custom"] == "preserved");
  require(read(session / "package.json")["main"] == "index.html?btest");
  require(read(session / "data/Test_Troops.json")[1]["name"] == "Unsaved" && page->pages().isModified());
  require(read(data / "System.json")["testTroopId"] == 7 && read(data / "Troops.json")[1]["name"] == "Bats" && read(data / "Test_System.json") == Json::object());
  require(!test.prepare(documents, 1, [](auto file, auto& value) {
    if (file == "System.json") {
      value["testBattlers"] = Json::array();
    }
  }));
  require(!fs::exists(session, ec) && test.directory().empty() && fs::exists(root / "js", ec));
  fs::remove_all(root, ec);
  require(!ec);
}
