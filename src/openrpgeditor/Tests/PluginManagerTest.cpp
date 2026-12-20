#include "Editor/Scripting/Plugins/PluginManager.hpp"
#include "Editor/Scripting/Plugins/PluginPaths.hpp"
#include <chrono>
#include <fstream>

int main() {
  using namespace glacier;
  namespace fs = std::filesystem;
  using Json = nlohmann::ordered_json;
  std::error_code ec;
  const auto temp = fs::temp_directory_path(ec) / std::format("ore-manager-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  const auto plugins = temp / "plugins";
  if (ec || !fs::create_directories(plugins, ec))
    return 1;
  const auto make = [&](std::string_view name, std::string_view meta) {
    const auto root = plugins / name;
    fs::create_directories(root / "src", ec);
    std::ofstream(root / "meta.json") << meta;
    std::ofstream(root / "src/main.as") << "void buildUi(){}";
  };
  make("forecast", R"({"name":"Forecast","identifier":"ore.forecast","version":"1.3","custom":12,"dependencies":["ore.effects ^1.0"]})");
  make("effects", R"({"name":"Effects","identifier":"ore.effects","version":"1.1.0","type":"library"})");
  make("broken", R"({"identifier":false})");
  editor::PluginManager manager(temp / "config");
  manager.setGeometry({0, 0, 1080, 720});
  auto* list = dynamic_cast<TableView*>(manager.findChild("plugins"));
  auto* details = dynamic_cast<TableView*>(manager.findChild("details"));
  auto* sections = dynamic_cast<TabWidget*>(manager.findChild("sections"));
  auto* name = dynamic_cast<LineEdit*>(manager.findChild("name"));
  auto* version = dynamic_cast<LineEdit*>(manager.findChild("version"));
  auto* enabled = dynamic_cast<CheckBox*>(manager.findChild("enabled"));
  auto* load = dynamic_cast<PushButton*>(manager.findChild("load"));
  if (!list || !details || !sections || !name || !version || !enabled || !load)
    return 2;
  int loads = 0;
  manager.setLoader([&](const fs::path& path, DiagnosticBag& diagnostics) {
    ++loads;
    diagnostics.info("Loading");
    return path == plugins / "forecast/meta.json";
  });
  manager.discover(plugins, plugins);
  if (list->rowCount() != 4 || loads)
    return 3;
  const auto click = [&](Rect bounds) {
    const auto center = util::rectCenter(bounds);
    using enum render::InputEventType;
    manager.handleEvent({.type = MouseMove, .x = center.x, .y = center.y});
    for (auto type : {MouseDown, MouseUp})
      manager.handleEvent({.type = type, .x = center.x, .y = center.y, .button = 1});
  };
  const auto select = [&](std::string_view title) {
    for (int row = 0; row < list->rowCount(); ++row)
      if (list->cellText(row, 0) == title) {
        click(list->rowRect(row));
        if (list->selectedRow() != row)
          return -1;
        return row;
      }
    return -1;
  };
  if (select("ORE Core") < 0 || enabled->isEnabled() || name->isEnabled())
    return 4;
  const auto library = select("Effects");
  if (library < 0 || select("Forecast") <= library || !enabled->isEnabled() || !load->isEnabled())
    return 5;
  click(sections->tabRect(1));
  if (details->rowCount() != 2 || details->cellText(1, 0) != "ore.effects")
    return 6;
  click(sections->tabRect(2));
  if (details->rowCount() != 2)
    return 7;
  click(load->geometry());
  if (loads != 1 || sections->currentIndex() != 3 || details->rowCount() != 2)
    return 8;
  name->setText("Wind");
  version->setText("broken");
  if (!manager.modified() || manager.save() || load->isEnabled())
    return 9;
  if (select("Effects") < 0)
    return 10;
  enabled->setChecked(false);
  if (manager.save())
    return 11;
  if (select("Forecast *") < 0 || name->text() != "Wind")
    return 12;
  version->setText("2.1");
  if (!manager.save() || manager.modified() || select("Wind") < 0 || load->isEnabled())
    return 13;
  const auto manifest = plugins / "forecast/meta.json";
  std::ifstream stream(manifest);
  const auto saved = Json::parse(stream, nullptr, false);
  stream.close();
  if (!saved.is_object() || saved["name"] != "Wind" || saved["version"] != "2.1.0" || saved["custom"] != 12 || !saved.contains("last-modified"))
    return 14;
  manager.discover(plugins, {});
  if (select("Effects") < 0 || enabled->isChecked())
    return 15;
  if (select("Wind") < 0)
    return 16;
  name->setText("Draft");
  std::ofstream(manifest) << R"({"name":"External","identifier":"ore.forecast"})";
  if (manager.save() || !manager.modified())
    return 17;
  manager.handleEvent({.type = render::InputEventType::KeyEscape});
  if (manager.modified() || select("External") < 0 || name->text() != "External")
    return 18;
  if (select("broken") < 0 || enabled->isEnabled())
    return 19;
  std::string error;
  if (PluginInfo::parse({{"identifier", "ok"}, {"dependencies", Json::array({{{"identifier", "x"}, {"optional", 0}}})}}, error) || error.empty())
    return 20;
#ifdef __linux__
  if (setenv("XDG_DATA_HOME", temp.c_str(), 1) != 0 || setenv("XDG_CONFIG_HOME", temp.c_str(), 1) != 0)
    return 25;
  const auto installed = ore::script::PluginPaths::user();
  make("linked", R"({"name":"Linked","identifier":"ore.linked","version":"1.0.0"})");
  fs::create_directories(installed, ec);
  fs::create_directory_symlink(plugins / "linked", installed / "example", ec);
  if (ec)
    return 26;
  fs::path loadedPath;
  manager.setLoader([&](const fs::path& path, DiagnosticBag&) {
    loadedPath = path;
    return true;
  });
  manager.discover({}, installed);
  if (select("Linked") < 0)
    return 27;
  click(load->geometry());
  if (loadedPath != installed / "example/meta.json")
    return 28;
  fs::remove_all(plugins / "linked", ec);
#endif
  for (int i = 0; i < 90; ++i) {
    const auto id = std::format("plugin{}", i);
    make(id, Json{{"name", id}, {"identifier", id}}.dump());
  }
  manager.discover(plugins, plugins);
  if (list->rowCount() != 94)
    return 22;
  auto center = util::rectCenter(list->geometry());
  manager.handleEvent({.type = render::InputEventType::MouseMove, .x = center.x, .y = center.y});
  manager.handleEvent({.type = render::InputEventType::MouseWheel, .y = 100});
  if (list->firstVisibleRow() != 0)
    return 24;
  const auto selected = list->selectedRow();
  const auto x = list->geometry().right() - 5;
  const auto top = list->rowRect(list->firstVisibleRow()).y + 5;
  const auto end = list->geometry().bottom() - 1;
  using enum render::InputEventType;
  manager.handleEvent({.type = MouseMove, .x = x, .y = top});
  manager.handleEvent({.type = MouseDown, .x = x, .y = top, .button = 1, .leftButtonHeld = true});
  manager.handleEvent({.type = MouseMove, .x = x, .y = end, .leftButtonHeld = true});
  manager.handleEvent({.type = MouseUp, .x = x, .y = end, .button = 1, .leftButtonHeld = false});
  if (list->firstVisibleRow() == 0 || list->selectedRow() != selected)
    return 23;
  fs::remove_all(temp, ec);
  return ec ? 21 : 0;
}
